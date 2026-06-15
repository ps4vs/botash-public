# Threading Architecture for Trading Bots

## Table of Contents
1. [Introduction](#introduction)
2. [Architecture Patterns](#architecture-patterns)
3. [When to Use Each Pattern](#when-to-use-each-pattern)
4. [Threading Best Practices](#threading-best-practices)
5. [Performance Considerations](#performance-considerations)
6. [Critical Gotchas](#critical-gotchas)
7. [Recommendations for Polymarket Bot](#recommendations-for-polymarket-bot)

## Introduction

This guide covers threading architecture decisions for high-performance trading bots. The key principle: **start simple, add threads only when measurements prove you need them**.

### The Reality Check

Most trading bots are **I/O bound**, not CPU bound:
- Market data updates: 1-100 times per second per market
- Strategy computation: microseconds to milliseconds
- Network I/O: milliseconds to hundreds of milliseconds

A single-threaded async architecture can easily handle:
- 100+ markets simultaneously
- 10,000+ events per second
- Sub-millisecond strategy decisions

**Don't add threading complexity until you measure a real bottleneck.**

## Architecture Patterns

### Pattern 1: Single-Threaded with Async I/O (RECOMMENDED START)

```
┌─────────────────────────────────────────────────┐
│           Single Thread (io_context)            │
│                                                  │
│  ┌──────────┐    ┌──────────┐    ┌──────────┐  │
│  │ WebSocket│───▶│ Strategy │───▶│  Order   │  │
│  │  Handler │    │  Logic   │    │ Placement│  │
│  └──────────┘    └──────────┘    └──────────┘  │
│        │              │                │        │
│        └──────────────┴────────────────┘        │
│         All run on single io_context            │
└─────────────────────────────────────────────────┘
```

**Implementation:**

```cpp
class TradingBot {
    boost::asio::io_context io_context_;
    std::vector<std::unique_ptr<MarketConnection>> markets_;
    Strategy strategy_;
    OrderManager order_manager_;

public:
    void run() {
        // All async operations share single thread
        io_context_.run();
    }

    void on_market_data(const MarketEvent& event) {
        // Runs on io_context thread
        // Strategy logic is SYNCHRONOUS (returns immediately)
        auto signal = strategy_.process_market_event(event);

        if (signal.should_trade) {
            // Order placement is ASYNC (returns immediately, completes later)
            order_manager_.place_order_async(signal.order,
                [](const OrderResult& result) {
                    // Completion handler
                });
        }
    }
};
```

**Pros:**
- No data races or synchronization needed
- Simple debugging and reasoning
- Excellent performance for most use cases
- Easy to test and maintain

**Cons:**
- CPU-heavy strategy blocks all markets
- Single point of failure

**Best for:**
- Most trading bots (10-100 markets)
- Fast strategy calculations (< 1ms)
- Prototyping and initial development

### Pattern 2: Thread Pool for Strategy Computation

```
┌─────────────────────────────────────────────────┐
│            Main Thread (I/O)                     │
│  ┌──────────┐                    ┌──────────┐   │
│  │WebSocket │                    │  Order   │   │
│  │ Handler  │                    │ Placement│   │
│  └────┬─────┘                    └────▲─────┘   │
│       │                               │         │
└───────┼───────────────────────────────┼─────────┘
        │                               │
        │ Post Work                     │ Post Result
        ▼                               │
┌─────────────────────────────────────────────────┐
│         Thread Pool (Strategy Workers)           │
│  ┌──────────┐  ┌──────────┐  ┌──────────┐      │
│  │Strategy  │  │Strategy  │  │Strategy  │      │
│  │Thread 1  │  │Thread 2  │  │Thread 3  │      │
│  └──────────┘  └──────────┘  └──────────┘      │
└─────────────────────────────────────────────────┘
```

**Implementation:**

```cpp
class TradingBotWithThreadPool {
    boost::asio::io_context io_context_;        // Main I/O
    boost::asio::io_context compute_context_;   // Strategy computation
    boost::asio::thread_pool thread_pool_{4};   // Worker threads

    std::vector<std::unique_ptr<MarketConnection>> markets_;
    Strategy strategy_;  // Must be thread-safe!
    OrderManager order_manager_;

public:
    void run() {
        // Run I/O in main thread
        io_context_.run();
    }

    void on_market_data(const MarketEvent& event) {
        // Runs on I/O thread - post to thread pool
        boost::asio::post(thread_pool_, [this, event]() {
            // Runs on worker thread
            auto signal = strategy_.process_market_event(event);

            if (signal.should_trade) {
                // Post back to I/O thread for order placement
                boost::asio::post(io_context_, [this, signal]() {
                    order_manager_.place_order_async(signal.order,
                        [](const OrderResult& result) {
                            // Handle result
                        });
                });
            }
        });
    }
};
```

**Synchronization Required:**

```cpp
class ThreadSafeStrategy {
    mutable std::shared_mutex mutex_;
    StrategyState state_;

public:
    Signal process_market_event(const MarketEvent& event) {
        // Read lock for multiple concurrent readers
        std::shared_lock lock(mutex_);
        return compute_signal(event, state_);
    }

    void update_parameters(const Parameters& params) {
        // Write lock for exclusive access
        std::unique_lock lock(mutex_);
        state_.update(params);
    }
};
```

**Pros:**
- CPU-heavy strategies don't block I/O
- Parallel processing of multiple markets
- Good for compute-intensive ML models

**Cons:**
- Added complexity and synchronization
- Potential data races if not careful
- Harder to debug
- Context switching overhead

**Best for:**
- CPU-heavy strategy logic (> 5ms per event)
- Machine learning inference
- Complex mathematical models
- High-frequency with many markets (100+)

### Pattern 3: Per-Market Threads

```
┌──────────────┐  ┌──────────────┐  ┌──────────────┐
│  Market A    │  │  Market B    │  │  Market C    │
│  Thread      │  │  Thread      │  │  Thread      │
│              │  │              │  │              │
│ ┌──────────┐ │  │ ┌──────────┐ │  │ ┌──────────┐ │
│ │WebSocket │ │  │ │WebSocket │ │  │ │WebSocket │ │
│ └────┬─────┘ │  │ └────┬─────┘ │  │ └────┬─────┘ │
│      ▼       │  │      ▼       │  │      ▼       │
│ ┌──────────┐ │  │ ┌──────────┐ │  │ ┌──────────┐ │
│ │Strategy  │ │  │ │Strategy  │ │  │ │Strategy  │ │
│ └────┬─────┘ │  │ └────┬─────┘ │  │ └────┬─────┘ │
│      ▼       │  │      ▼       │  │      ▼       │
│ ┌──────────┐ │  │ ┌──────────┐ │  │ ┌──────────┐ │
│ │  Orders  │ │  │ │  Orders  │ │  │ │  Orders  │ │
│ └──────────┘ │  │ └──────────┘ │  │ └──────────┘ │
└──────────────┘  └──────────────┘  └──────────────┘
```

**Implementation:**

```cpp
class MarketThread {
    boost::asio::io_context io_context_;
    std::thread thread_;
    WebSocketConnection ws_;
    Strategy strategy_;  // Independent copy per market
    OrderManager orders_;

public:
    MarketThread(const std::string& market_id)
        : ws_(io_context_)
        , strategy_()
        , orders_(io_context_)
    {
        ws_.on_message([this](const MarketEvent& event) {
            auto signal = strategy_.process_market_event(event);
            if (signal.should_trade) {
                orders_.place_order_async(signal.order,
                    [](const OrderResult& r) {});
            }
        });

        thread_ = std::thread([this]() {
            io_context_.run();
        });
    }

    ~MarketThread() {
        io_context_.stop();
        if (thread_.joinable()) {
            thread_.join();
        }
    }
};

class TradingBotPerMarket {
    std::vector<std::unique_ptr<MarketThread>> market_threads_;

public:
    void add_market(const std::string& market_id) {
        market_threads_.push_back(
            std::make_unique<MarketThread>(market_id)
        );
    }
};
```

**Pros:**
- Complete isolation between markets
- One market crash doesn't affect others
- No shared state or synchronization needed
- Simple per-market logic

**Cons:**
- High resource usage (thread per market)
- Difficult to share data across markets (e.g., portfolio risk)
- OS thread limits (typically ~1000-4000 threads)
- Context switching overhead with many markets

**Best for:**
- Very few markets (< 10)
- Markets with completely independent strategies
- High-reliability requirements (isolation)
- Markets with different update frequencies

## When to Use Each Pattern

### Decision Tree

```
Start Here
    │
    ├─ Do you have < 50 markets?
    │   ├─ Yes ─▶ Is strategy computation < 1ms?
    │   │           ├─ Yes ─▶ Pattern 1: Single-threaded ✓
    │   │           └─ No ──▶ Profile first, then Pattern 2
    │   │
    │   └─ No ──▶ Are markets completely independent?
    │               ├─ Yes ─▶ Pattern 3: Per-market (if < 10 markets)
    │               └─ No ──▶ Pattern 2: Thread pool
    │
    └─ ALWAYS START WITH PATTERN 1
       Add threads only after measuring real bottlenecks!
```

### Measurement-Driven Decisions

**Before adding threads, measure:**

```cpp
#include <chrono>

void on_market_data(const MarketEvent& event) {
    auto start = std::chrono::high_resolution_clock::now();

    auto signal = strategy_.process_market_event(event);

    auto end = std::chrono::high_resolution_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::microseconds>(
        end - start).count();

    if (duration > 1000) {  // > 1ms
        LOG_WARN("Slow strategy: {}μs for market {}",
                 duration, event.market_id);
    }
}
```

**Red flags that suggest you need threads:**
- Strategy computation consistently > 5ms
- Event queue is backing up (check io_context queue depth)
- Order placement delayed due to strategy blocking
- CPU at 100% on single core while others idle

**Green flags that suggest you DON'T need threads:**
- Strategy computation < 1ms per event
- I/O wait time dominates (CPU < 50%)
- Fewer than 100 markets
- Events arriving < 1000/sec across all markets

## Threading Best Practices

### 1. Keep Strategy Logic Synchronous

```cpp
// GOOD: Synchronous strategy, returns immediately
Signal Strategy::process_market_event(const MarketEvent& event) {
    // Fast, deterministic computation
    double price_change = event.price - last_price_;
    double momentum = calculate_momentum(event);

    if (should_enter(momentum, price_change)) {
        return Signal{.should_trade = true, .order = create_order(event)};
    }
    return Signal{.should_trade = false};
}

// BAD: Async strategy, introduces unnecessary complexity
void Strategy::process_market_event_async(
    const MarketEvent& event,
    std::function<void(Signal)> callback)
{
    // Why is this async? Strategy should be compute-only!
    // This just adds complexity with no benefit
}
```

### 2. Make I/O Operations Asynchronous

```cpp
// GOOD: Async order placement
void OrderManager::place_order_async(
    const Order& order,
    std::function<void(const OrderResult&)> callback)
{
    auto request = create_http_request(order);

    http_client_.async_send(request,
        [this, order, callback](const HttpResponse& response) {
            OrderResult result = parse_response(response);
            callback(result);
        });
}

// BAD: Blocking I/O
OrderResult OrderManager::place_order_sync(const Order& order) {
    auto request = create_http_request(order);
    auto response = http_client_.send(request);  // BLOCKS!
    return parse_response(response);
}
```

### 3. Minimize Shared State

```cpp
// GOOD: Immutable shared state
class Strategy {
    const Parameters params_;  // Const, thread-safe by default

public:
    Signal process_market_event(const MarketEvent& event) const {
        // Can run on any thread safely
        return compute(event, params_);
    }
};

// ACCEPTABLE: Carefully synchronized mutable state
class Strategy {
    mutable std::shared_mutex mutex_;
    StrategyState state_;

public:
    Signal process_market_event(const MarketEvent& event) const {
        std::shared_lock lock(mutex_);  // Multiple readers OK
        return compute(event, state_);
    }

    void update_state(const StateUpdate& update) {
        std::unique_lock lock(mutex_);  // Exclusive write access
        state_.apply(update);
    }
};

// BAD: Unprotected shared state
class Strategy {
    StrategyState state_;  // DANGER: Data race!

public:
    Signal process_market_event(const MarketEvent& event) {
        // If called from multiple threads: UNDEFINED BEHAVIOR!
        return compute(event, state_);
    }
};
```

### 4. Use Lock-Free Structures Where Appropriate

```cpp
// For high-frequency event passing
#include <boost/lockfree/spsc_queue.hpp>

class EventQueue {
    boost::lockfree::spsc_queue<MarketEvent,
        boost::lockfree::capacity<10000>> queue_;

public:
    // Called from I/O thread
    bool push(const MarketEvent& event) {
        return queue_.push(event);
    }

    // Called from strategy thread
    bool pop(MarketEvent& event) {
        return queue_.pop(event);
    }
};
```

### 5. Proper Thread Lifecycle Management

```cpp
class TradingBot {
    boost::asio::io_context io_context_;
    std::vector<std::thread> threads_;
    std::atomic<bool> running_{false};

public:
    void start(size_t num_threads = 1) {
        running_ = true;

        for (size_t i = 0; i < num_threads; ++i) {
            threads_.emplace_back([this]() {
                io_context_.run();
            });
        }
    }

    void stop() {
        running_ = false;
        io_context_.stop();

        for (auto& thread : threads_) {
            if (thread.joinable()) {
                thread.join();
            }
        }
        threads_.clear();
    }

    ~TradingBot() {
        stop();
    }
};
```

## Performance Considerations

### Single-Threaded Async Performance

**Reality check for single thread:**

```
Market updates:       100 markets × 10 events/sec = 1,000 events/sec
Strategy time:        1,000 events × 0.1ms = 100ms/sec = 10% CPU
Order placement:      100 orders/sec × 0.01ms = 1ms/sec = 0.1% CPU
Network I/O:          Async, doesn't block
Total CPU usage:      ~10-15%
```

**Conclusion:** Single thread can handle this easily!

### When Multi-Threading Helps

**Example: CPU-heavy ML strategy**

```
Market updates:       100 markets × 10 events/sec = 1,000 events/sec
Strategy time:        1,000 events × 10ms = 10,000ms/sec = 1000% CPU
```

**Problem:** Need 10 CPU cores worth of computation!

**Solution:** Thread pool with 8-12 worker threads

### Benchmarking

```cpp
class PerformanceMonitor {
    struct Metrics {
        size_t events_processed{0};
        std::chrono::microseconds total_strategy_time{0};
        std::chrono::microseconds max_strategy_time{0};
        std::chrono::microseconds total_queue_time{0};
    };

    mutable std::mutex mutex_;
    Metrics metrics_;

public:
    void record_event(
        std::chrono::microseconds strategy_time,
        std::chrono::microseconds queue_time)
    {
        std::lock_guard lock(mutex_);
        metrics_.events_processed++;
        metrics_.total_strategy_time += strategy_time;
        metrics_.max_strategy_time = std::max(
            metrics_.max_strategy_time, strategy_time);
        metrics_.total_queue_time += queue_time;
    }

    void print_stats() const {
        std::lock_guard lock(mutex_);
        auto avg_strategy = metrics_.total_strategy_time /
            metrics_.events_processed;
        auto avg_queue = metrics_.total_queue_time /
            metrics_.events_processed;

        std::cout << "Events: " << metrics_.events_processed << "\n"
                  << "Avg strategy time: " << avg_strategy.count() << "μs\n"
                  << "Max strategy time: "
                  << metrics_.max_strategy_time.count() << "μs\n"
                  << "Avg queue time: " << avg_queue.count() << "μs\n";
    }
};
```

## Critical Gotchas

### 1. Data Races

```cpp
// WRONG: Classic data race
class Strategy {
    double position_{0.0};  // Shared state, no protection!

public:
    void process_event(const MarketEvent& event) {
        // If called from multiple threads: DATA RACE!
        position_ += calculate_position_change(event);
    }
};

// RIGHT: Protected with mutex
class Strategy {
    mutable std::mutex mutex_;
    double position_{0.0};

public:
    void process_event(const MarketEvent& event) {
        std::lock_guard lock(mutex_);
        position_ += calculate_position_change(event);
    }
};

// BETTER: Atomic for simple types
class Strategy {
    std::atomic<double> position_{0.0};

public:
    void process_event(const MarketEvent& event) {
        auto change = calculate_position_change(event);
        position_.fetch_add(change, std::memory_order_relaxed);
    }
};
```

### 2. Deadlocks

```cpp
// WRONG: Lock ordering can cause deadlock
class PortfolioManager {
    std::mutex mutex_a_;
    std::mutex mutex_b_;

public:
    void operation1() {
        std::lock_guard lock_a(mutex_a_);
        std::lock_guard lock_b(mutex_b_);  // A then B
        // ...
    }

    void operation2() {
        std::lock_guard lock_b(mutex_b_);
        std::lock_guard lock_a(mutex_a_);  // B then A - DEADLOCK!
        // ...
    }
};

// RIGHT: Consistent lock ordering
class PortfolioManager {
    std::mutex mutex_a_;
    std::mutex mutex_b_;

public:
    void operation1() {
        std::lock_guard lock_a(mutex_a_);
        std::lock_guard lock_b(mutex_b_);  // Always A then B
        // ...
    }

    void operation2() {
        std::lock_guard lock_a(mutex_a_);
        std::lock_guard lock_b(mutex_b_);  // Always A then B
        // ...
    }
};

// BETTER: Use std::scoped_lock for multiple locks
void operation() {
    std::scoped_lock lock(mutex_a_, mutex_b_);  // Deadlock-free!
    // ...
}
```

### 3. Thread Safety of Standard Library

```cpp
// WRONG: std::vector is NOT thread-safe
std::vector<Order> pending_orders_;

void thread1() {
    pending_orders_.push_back(order1);  // DATA RACE!
}

void thread2() {
    pending_orders_.push_back(order2);  // DATA RACE!
}

// RIGHT: Protect with mutex
std::mutex mutex_;
std::vector<Order> pending_orders_;

void thread1() {
    std::lock_guard lock(mutex_);
    pending_orders_.push_back(order1);
}

void thread2() {
    std::lock_guard lock(mutex_);
    pending_orders_.push_back(order2);
}

// BETTER: Use thread-safe container
boost::lockfree::queue<Order*> pending_orders_{100};

void thread1() {
    pending_orders_.push(&order1);  // Lock-free, thread-safe
}

void thread2() {
    pending_orders_.push(&order2);  // Lock-free, thread-safe
}
```

### 4. Callback Context

```cpp
// WRONG: Callback may run on different thread
void place_order_async(Order order) {
    http_client_.async_send(request,
        [this](const Response& resp) {
            // This runs on I/O thread!
            // Accessing strategy_ without lock: DATA RACE!
            strategy_.on_order_fill(resp);
        });
}

// RIGHT: Post callback to correct thread
void place_order_async(Order order) {
    http_client_.async_send(request,
        [this](const Response& resp) {
            // Post to strategy thread
            boost::asio::post(strategy_context_,
                [this, resp]() {
                    // Now safe to access strategy_
                    strategy_.on_order_fill(resp);
                });
        });
}
```

### 5. Strand for Serialization

```cpp
// Use strand to serialize access without explicit locks
class MarketHandler {
    boost::asio::io_context::strand strand_;
    StrategyState state_;  // No mutex needed!

public:
    MarketHandler(boost::asio::io_context& io)
        : strand_(boost::asio::make_strand(io)) {}

    void on_market_data(const MarketEvent& event) {
        // All handlers run serialized on strand
        boost::asio::post(strand_, [this, event]() {
            // Safe to access state_ - only one handler runs at a time
            state_.update(event);
        });
    }

    void on_order_result(const OrderResult& result) {
        // Also runs on same strand - serialized with on_market_data
        boost::asio::post(strand_, [this, result]() {
            state_.apply_result(result);
        });
    }
};
```

## Recommendations for Polymarket Bot

### Phase 1: Start Simple (Current Implementation)

**Use Pattern 1: Single-threaded async**

```cpp
class PolymarketBot {
    boost::asio::io_context io_context_;
    WebSocketManager ws_manager_;
    Strategy strategy_;
    OrderManager order_manager_;

public:
    void run() {
        // Single thread handles everything
        io_context_.run();
    }
};
```

**Reasoning:**
- You're monitoring 10-50 markets max
- Strategy logic is fast (< 1ms)
- I/O bound, not CPU bound
- Simple, debuggable, maintainable

### Phase 2: Measure and Profile

**Add monitoring:**

```cpp
void on_market_event(const MarketEvent& event) {
    auto start = std::chrono::high_resolution_clock::now();

    auto signal = strategy_.process_market_event(event);

    auto elapsed = std::chrono::high_resolution_clock::now() - start;
    monitor_.record_strategy_time(elapsed);

    // Alert if consistently slow
    if (elapsed > std::chrono::milliseconds(5)) {
        LOG_WARN("Slow strategy processing: {}ms",
                 elapsed.count() / 1e6);
    }
}
```

### Phase 3: Optimize Only If Needed

**If measurements show CPU bottleneck (unlikely):**

1. Profile to find hotspot
2. Optimize algorithm first (often 10-100x improvement)
3. Only then consider threading (Pattern 2: thread pool)

### Recommended Architecture

```cpp
// Keep it simple!
class PolymarketBot {
    boost::asio::io_context io_context_;

    // All components use same io_context
    WebSocketManager ws_manager_{io_context_};
    Strategy strategy_;  // Synchronous, fast
    OrderManager order_manager_{io_context_};  // Async I/O

    PerformanceMonitor monitor_;

public:
    void run() {
        // Start all async operations
        ws_manager_.start();

        // Run event loop on single thread
        io_context_.run();
    }

    void on_market_event(const MarketEvent& event) {
        // 1. Fast synchronous strategy decision
        auto signal = strategy_.process_market_event(event);

        // 2. Async order placement if needed
        if (signal.should_trade) {
            order_manager_.place_order_async(
                signal.order,
                [this](const OrderResult& result) {
                    handle_order_result(result);
                });
        }
    }
};
```

## Summary

### Key Takeaways

1. **Start with single-threaded async** - handles 99% of trading bot use cases
2. **Strategy = sync, I/O = async** - fundamental principle
3. **Measure before threading** - don't guess, profile!
4. **Threading adds complexity** - only add when measurements prove necessity
5. **Data races are silent killers** - use thread sanitizer, protect shared state
6. **Lock-free when possible** - but correct locking when needed

### The Golden Rules

```
1. Make it work (single-threaded)
2. Make it right (correct, tested)
3. Measure performance
4. Make it fast (optimize algorithms)
5. Still slow? Profile
6. CPU bound? Then consider threads
7. Add threads incrementally
8. Measure again
```

### Decision Checklist

Before adding threads, ask:

- [ ] Have I measured and profiled?
- [ ] Is CPU actually the bottleneck (not I/O)?
- [ ] Have I optimized the algorithm first?
- [ ] Do I need > 1 CPU core worth of computation?
- [ ] Am I prepared to handle synchronization?
- [ ] Do I have tests for race conditions?
- [ ] Is the added complexity worth it?

**If you can't answer yes to ALL of these, stay single-threaded!**