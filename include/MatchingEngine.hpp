#pragma once
#include "OrderBook.hpp"
#include <thread>
#include <mutex>
#include <shared_mutex>
#include <condition_variable>
#include <queue>
#include <unordered_map>
#include <memory>
#include <atomic>
#include <iostream>
#include <future>
#include <optional>
#include <algorithm>


struct EngineRequest {
    enum class Type { ADD, CANCEL, SNAPSHOT, STOP } type;
    Order order{0, "", Side::BUY, OrderKind::LIMIT, TimeInForce::GTC, 0.0, 0, 0};
    uint64_t cancelId = 0;
    std::shared_ptr<std::promise<std::optional<std::pair<double, double>>>> snapshotPromise;
    std::chrono::high_resolution_clock::time_point enqueuedAt;
};

class RequestQueue {
public:
    void push(EngineRequest req) {
        {
            std::lock_guard<std::mutex> lock(m_);
            q_.push(std::move(req));
        }
        cv_.notify_one();
    }

    // Blocks until an item is available.
    EngineRequest pop() {
        std::unique_lock<std::mutex> lock(m_);
        cv_.wait(lock, [&] { return !q_.empty(); });
        EngineRequest req = std::move(q_.front());
        q_.pop();
        return req;
    }

private:
    std::queue<EngineRequest> q_;
    std::mutex m_;
    std::condition_variable cv_;
};

// Owns exactly one OrderBook and processes requests for it on its own thread.
class SymbolWorker {
public:
    explicit SymbolWorker(std::string symbol)
        : book_(symbol), symbol_(std::move(symbol)) {
        thread_ = std::thread([this] { run(); });
    }

    ~SymbolWorker() {
        stopAndJoin();
    }

    void stopAndJoin() {
        if (joined_) return;
        EngineRequest stopReq;
        stopReq.type = EngineRequest::Type::STOP;
        queue_.push(std::move(stopReq));
        if (thread_.joinable()) thread_.join();
        joined_ = true;
    }

    void submit(EngineRequest req) { queue_.push(std::move(req)); }


    const std::vector<Trade>& trades() const { return book_.trades(); }
    const std::vector<uint64_t>& latenciesNs() const { return latenciesNs_; }

    bool snapshotSpread(double& bid, double& ask) {
        EngineRequest req;
        req.type = EngineRequest::Type::SNAPSHOT;
        req.snapshotPromise = std::make_shared<std::promise<std::optional<std::pair<double, double>>>>();
        auto future = req.snapshotPromise->get_future();
        queue_.push(std::move(req));


        // blocks until the worker thread processes it
        auto result = future.get(); 
        if (!result) return false;
        bid = result->first;
        ask = result->second;
        return true;
    }

private:
    RequestQueue queue_;
    OrderBook book_;
    std::string symbol_;
    std::thread thread_;

    // written only by this worker's own thread
    std::vector<uint64_t> latenciesNs_; 
    bool joined_ = false;

    void run() {
        while (true) {
            EngineRequest req = queue_.pop();
            if (req.type == EngineRequest::Type::STOP) break;

            if (req.type == EngineRequest::Type::ADD) {
                book_.addOrder(req.order);
            } else if (req.type == EngineRequest::Type::CANCEL) {
                book_.cancelOrder(req.cancelId);
            } else if (req.type == EngineRequest::Type::SNAPSHOT) {
                double bid, ask;
                if (book_.snapshotSpread(bid, ask)) {
                    req.snapshotPromise->set_value(std::make_pair(bid, ask));
                } else {
                    req.snapshotPromise->set_value(std::nullopt);
                }
                continue;
            }

            auto done = std::chrono::high_resolution_clock::now();
            uint64_t latencyNs = std::chrono::duration_cast<std::chrono::nanoseconds>(
                done - req.enqueuedAt).count();
            latenciesNs_.push_back(latencyNs);
        }
    }
};

class MatchingEngine {
public:

    bool submitOrder(Order order) {
        if (!accepting_.load(std::memory_order_acquire)) return false;

        EngineRequest req;
        req.type = EngineRequest::Type::ADD;
        req.order = order;
        req.enqueuedAt = std::chrono::high_resolution_clock::now();

        SymbolWorker& worker = workerFor(order.symbol);

        
        std::shared_lock<std::shared_mutex> lock(mapMutex_);
        if (!accepting_.load(std::memory_order_acquire)) return false;
        worker.submit(std::move(req));
        return true;
    }

   
    bool cancelOrder(const std::string& symbol, uint64_t orderId) {
        if (!accepting_.load(std::memory_order_acquire)) return false;

        SymbolWorker* worker = nullptr;
        {
            std::shared_lock<std::shared_mutex> lookupLock(mapMutex_);
            auto it = workers_.find(symbol);
            if (it == workers_.end()) return false;
            worker = it->second.get();
        }

        EngineRequest req;
        req.type = EngineRequest::Type::CANCEL;
        req.cancelId = orderId;
        req.enqueuedAt = std::chrono::high_resolution_clock::now();

        std::shared_lock<std::shared_mutex> lock(mapMutex_);
        if (!accepting_.load(std::memory_order_acquire)) return false;
        worker->submit(std::move(req));
        return true;
    }

   
    void shutdown() {
        accepting_.store(false, std::memory_order_release);
        std::unique_lock<std::shared_mutex> lock(mapMutex_);
        for (auto& [symbol, worker] : workers_) {
            worker->stopAndJoin();
        }
    }

    bool snapshotSpread(const std::string& symbol, double& bid, double& ask) {
        SymbolWorker* worker = nullptr;
        {
            std::shared_lock<std::shared_mutex> lock(mapMutex_);
            auto it = workers_.find(symbol);
            if (it == workers_.end()) return false;
            worker = it->second.get();
        }
       
        return worker->snapshotSpread(bid, ask);
    }

    // Aggregate stats across all symbols. Call only after shutdown().
    void printStats() const {
        std::shared_lock<std::shared_mutex> lock(mapMutex_);
        size_t totalTrades = 0;
        long long totalVolume = 0;
        std::vector<uint64_t> allLatencies;

        for (auto& [symbol, worker] : workers_) {
            totalTrades += worker->trades().size();
            for (auto& t : worker->trades()) totalVolume += t.quantity;
            const auto& lat = worker->latenciesNs();
            allLatencies.insert(allLatencies.end(), lat.begin(), lat.end());
        }

        std::sort(allLatencies.begin(), allLatencies.end());
        auto pct = [&](double p) -> uint64_t {
            if (allLatencies.empty()) return 0;
            size_t idx = static_cast<size_t>(p * (allLatencies.size() - 1));
            return allLatencies[idx];
        };

        std::cout << "Symbols traded:       " << workers_.size() << "\n";
        std::cout << "Total trades:         " << totalTrades << "\n";
        std::cout << "Total executed qty:   " << totalVolume << "\n";
        std::cout << "Orders processed:     " << allLatencies.size() << "\n";
        if (!allLatencies.empty()) {
            std::cout << "Latency p50:          " << pct(0.50) << " ns\n";
            std::cout << "Latency p95:          " << pct(0.95) << " ns\n";
            std::cout << "Latency p99:          " << pct(0.99) << " ns\n";
        }
    }

private:
    std::unordered_map<std::string, std::unique_ptr<SymbolWorker>> workers_;
   
    mutable std::shared_mutex mapMutex_;
    
    std::atomic<bool> accepting_{true};

    SymbolWorker& workerFor(const std::string& symbol) {
        {
            std::shared_lock<std::shared_mutex> readLock(mapMutex_);
            auto it = workers_.find(symbol);
            if (it != workers_.end()) return *it->second;
        }
        // Not found under a read lock; upgrade to a write lock and re-check,
        // since another thread may have inserted it while we didn't hold the lock.
        std::unique_lock<std::shared_mutex> writeLock(mapMutex_);
        auto it = workers_.find(symbol);
        if (it == workers_.end()) {
            auto [inserted, ok] = workers_.emplace(symbol, std::make_unique<SymbolWorker>(symbol));
            return *inserted->second;
        }
        return *it->second;
    }
};
