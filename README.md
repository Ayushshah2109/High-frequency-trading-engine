# High-Frequency Trading Matching Engine

A high-performance, multithreaded limit order book and matching engine written in C++17. Designed to handle concurrent order processing with deterministic latency, lock-free internal data structures, and optimized memory management.

## Architecture Overview

This matching engine is built to mimic the architecture of real-world exchanges, prioritizing thread safety, zero-contention matching, and exact integer arithmetic.

* **Multithreaded Sharding:** The engine routes incoming orders to dedicated `SymbolWorker` threads based on the ticker symbol. This isolates lock contention entirely to a single `RequestQueue` per symbol.
* **Lock-Free Matching:** Once an order reaches a worker thread, the actual `OrderBook` operates single-threaded. This eliminates the need for expensive mutex locks during the matching process, allowing for maximum throughput.
* **O(1) Cancellation:** The order book utilizes `std::list` to manage price levels, storing direct iterators inside an `unordered_map`. This allows order cancellations to execute in $\mathcal{O}(1)$ constant time, bypassing the $\mathcal{O}(N)$ lookup penalties associated with standard queues.
* **Deterministic Pricing:** Floating-point math is avoided for price levels. Prices are quantized into fixed integer ticks to prevent float-drift and precision fragmentation.

## Features

* **Price-Time Priority (FIFO):** Standard exchange matching logic.
* **Order Types:** Supports Good-Till-Cancel (GTC) and Immediate-Or-Cancel (IOC) orders.
* **Concurrency Safety:** Built with `std::mutex`, `std::condition_variable`, and `std::atomic` to ensure the system is entirely race-free (verified via ThreadSanitizer).
* **Safe Shutdown Protocol:** Engine includes atomic flags to reject incoming traffic during teardown, preventing silent drops and deadlocks during system exit.

## Project Structure

* `/include` - Header files defining the core data structures (`Order`, `OrderBook`, `MatchingEngine`).
* `/src` - The main application entry point and demo runner.
* `/tests` - Concurrency stress tests focusing on shutdown races and order rejection logic.

## Building and Running

This project uses standard C++17 and requires a compiler that supports POSIX threads.

### Compile the Main Demo
```bash
g++ -std=c++17 -O3 src/main.cpp -o demo -pthread