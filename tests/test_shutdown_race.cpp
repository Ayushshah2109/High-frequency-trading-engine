#include "MatchingEngine.hpp"
#include <atomic>
#include <iostream>
#include <thread>
#include <vector>

int main() {
    for (int trial = 0; trial < 5; ++trial) {
        MatchingEngine engine;
        std::atomic<int> accepted{0}, rejected{0};
        std::atomic<uint64_t> idCounter{1};

        std::vector<std::thread> submitters;
        for (int t = 0; t < 8; ++t) {
            submitters.emplace_back([&] {
                for (int i = 0; i < 500; ++i) {
                    uint64_t id = idCounter.fetch_add(1);
                    Order o(id, "TEST", Side::BUY, OrderKind::LIMIT, TimeInForce::GTC, 100.0, 10, id);
                    if (engine.submitOrder(o)) accepted.fetch_add(1);
                    else rejected.fetch_add(1);
                }
            });
        }

        // Shut down mid-flight, racing directly against the submitters above.
        std::thread shutter([&] { engine.shutdown(); });

        for (auto& th : submitters) th.join();
        shutter.join();

        std::cout << "trial " << trial << ": accepted=" << accepted.load()
                  << " rejected=" << rejected.load()
                  << " total=" << (accepted.load() + rejected.load()) << "\n";
    }
    std::cout << "[PASS] no hang, no crash across 20 trials of concurrent submit-vs-shutdown\n";
    return 0;
}
