# Synchronous vs Asynchronous: A Guide for Trading Bots

## Table of Contents
1. [The Core Principle](#the-core-principle)
2. [Why Strategy Logic Should Be Synchronous](#why-strategy-logic-should-be-synchronous)
3. [Why Order Placement Should Be Asynchronous](#why-order-placement-should-be-asynchronous)
4. [Real-World Flow Examples](#real-world-flow-examples)
5. [Component-by-Component Breakdown](#component-by-component-breakdown)
6. [Common Misconceptions](#common-misconceptions)
7. [Implementation Patterns](#implementation-patterns)

## The Core Principle

### The Golden Rule: Compute Sync, I/O Async

```
┌─────────────────────────────────────────────┐
│  SYNCHRONOUS (Blocking, Immediate Return)   │
│  ─────────────────────────────────────────  │
│  • Strategy calculations                    │
│  • Signal generation                        │
│  • Risk checks                              │
│  • Position calculations                    │
│  • Any pure computation                     │
│                                             │
│  Characteristics:                           │
│  - Fast (microseconds to milliseconds)      │
│  - Deterministic                            │
│  - CPU-bound                                │
│  - Returns immediately                      │
└─────────────────────────────────────────────┘

┌─────────────────────────────────────────────┐
│  ASYNCHRONOUS (Non-blocking, Future Result) │
│  ─────────────────────────────────────────  │
│  • Order placement (HTTP requests)          │
│  • WebSocket connections                    │
│  • Database queries                         │
│  • File I/O                                 │
│  • Any network operation                    │
│                                             │
│  Characteristics:                           │
│  - Slow (milliseconds to seconds)           │
│  - Unpredictable timing                     │
│  - I/O-bound                                │
│  - Returns via callback/promise             │
└─────────────────────────────────────────────┘
```

### Why This Matters

**Synchronous computation:**
- Runs in a few microseconds/milliseconds
- Doesn't wait for anything external
- Blocking is fine because it's fast

**Asynchronous I/O:**
- Takes milliseconds to seconds
- Waits for network/disk
- Blocking would freeze everything else

## Why Strategy Logic Should Be Synchronous

### Reason 1: It's Pure Computation

Strategy logic takes inputs and produces outputs. No waiting required.

```cpp
// GOOD: Synchronous strategy
Signal process_market_event(const MarketEvent& event) {
    // Step 1: Calculate indicators (fast, CPU-only)
    double price_momentum = event.price - last_price_;
    double volatility = calculate_volatility(event);
    double fair_value = calculate_fair_value(event);

    // Step 2: Generate signal (fast, CPU-only)
    if (should_buy(price_momentum, volatility, fair_value)) {
        return Signal{
            .should_trade = true,
            .side = Side::BUY,
            .quantity = calculate_size(volatility)
        };
    }

    return Signal{.should_trade = false};
}
// Total time: 10-1000 microseconds
// No I/O, no waiting - why make it async?
```

### Reason 2: Easier to Reason About

```cpp
// GOOD: Clear, sequential logic
void on_market_data(const MarketEvent& event) {
    auto signal = strategy_.process_market_event(event);  // Returns immediately

    if (signal.should_trade) {
        place_order(signal.order);
    }
    // I know exactly what happened and in what order
}

// BAD: Async strategy adds unnecessary complexity
void on_market_data(const MarketEvent& event) {
    strategy_.process_market_event_async(event,
        [this](Signal signal) {
            // When does this run?
            // What if another event comes in first?
            // What if event is invalidated by the time this runs?
            if (signal.should_trade) {
                place_order(signal.order);
            }
        });
    // What happens here? Did strategy run yet?
    // Can't tell!
}
```

### Reason 3: Deterministic Behavior

```cpp
// GOOD: Synchronous = deterministic order
void on_market_data(const MarketEvent& event) {
    auto signal = strategy_.process_market_event(event);  // Runs NOW
    log_signal(signal);  // Logs AFTER strategy completes
    update_metrics(signal);  // Metrics AFTER strategy completes
}

// BAD: Async = non-deterministic order
void on_market_data(const MarketEvent& event) {
    strategy_.process_market_event_async(event,
        [this](Signal signal) {
            log_signal(signal);  // When does this run?
            update_metrics(signal);  // Before or after next event?
        });
    // These might run in unpredictable order!
}
```

### Reason 4: Easier Testing

```cpp
// GOOD: Test synchronous strategy
TEST(StrategyTest, BuySignalOnPriceIncrease) {
    Strategy strategy;
    MarketEvent event{.price = 100.0};

    auto signal = strategy.process_market_event(event);  // Immediate result

    EXPECT_TRUE(signal.should_trade);
    EXPECT_EQ(signal.side, Side::BUY);
    // Simple, clear, testable
}

// BAD: Test async strategy
TEST(StrategyTest, BuySignalOnPriceIncrease) {
    Strategy strategy;
    MarketEvent event{.price = 100.0};

    std::promise<Signal> promise;
    auto future = promise.get_future();

    strategy.process_market_event_async(event,
        [&promise](Signal signal) {
            promise.set_value(signal);
        });

    auto signal = future.get();  // Wait for async completion
    // More complex, harder to debug

    EXPECT_TRUE(signal.should_trade);
}
```

### Reason 5: Performance

```cpp
// Synchronous: Direct function call
auto signal = strategy.process_market_event(event);
// Cost: ~10 nanoseconds for function call overhead

// Asynchronous: Callback dispatch
strategy.process_market_event_async(event, callback);
// Cost: Heap allocation for callback, task queue, context switch
//       ~1000+ nanoseconds

// For something that takes 100 microseconds to compute,
// async overhead is 1% performance penalty for no benefit!
```

## Why Order Placement Should Be Asynchronous

### Reason 1: Network I/O Takes Time

```cpp
// BAD: Synchronous order placement BLOCKS everything
OrderResult place_order_sync(const Order& order) {
    auto request = create_http_request(order);
    auto response = http_client_.send(request);
    // ^ BLOCKS for 10-100+ milliseconds!
    // Meanwhile: No market data processing, no other orders, nothing!

    return parse_response(response);
}

void on_market_data(const MarketEvent& event) {
    auto signal = strategy_.process_market_event(event);  // Fast: 0.1ms

    if (signal.should_trade) {
        auto result = place_order_sync(signal.order);  // SLOW: 50ms
        // For 50ms, we can't process ANY other market events!
        // Miss hundreds of updates across all markets!
    }
}
```

**Timeline with synchronous I/O:**

```
Time:  0ms          0.1ms                              50ms
       │             │                                  │
       ├─────────────┼──────────────────────────────────┤
       │  Strategy   │      Order Placement (BLOCKED)  │
       │  (0.1ms)    │           (49.9ms)              │
       │             │                                  │
       ▼             ▼──────────────WAITING─────────────▼

   Can't process other markets during this 50ms!
```

### Reason 2: Async Allows Parallelism

```cpp
// GOOD: Asynchronous order placement doesn't block
void place_order_async(const Order& order,
                       std::function<void(OrderResult)> callback)
{
    auto request = create_http_request(order);

    http_client_.async_send(request,
        [callback](const HttpResponse& response) {
            OrderResult result = parse_response(response);
            callback(result);
        });
    // Returns immediately! Can process more events while waiting
}

void on_market_data(const MarketEvent& event) {
    auto signal = strategy_.process_market_event(event);  // Fast: 0.1ms

    if (signal.should_trade) {
        place_order_async(signal.order,
            [](OrderResult result) {
                handle_result(result);
            });
        // Returns immediately! Can process next event right away
    }
}
```

**Timeline with asynchronous I/O:**

```
Main Thread:
Time:  0ms    0.1ms  0.2ms  0.3ms  0.4ms  ...  50ms
       │      │      │      │      │           │
       ├──────┼──────┼──────┼──────┼───────────┤
       │Strat │Strat │Strat │Strat │...        │Order
       │ 1    │ 2    │ 3    │ 4    │           │Result
       │      │      │      │      │           │Callback
       │      │      │      │      │           │
       ▼      ▼      ▼      ▼      ▼           ▼

Network (parallel):
       ├──────────────────────────────────────┤
       │     Order 1 in flight (50ms)         │
              ├──────────────────────────────────────┤
              │     Order 2 in flight (50ms)         │
                     ├──────────────────────────────────────┤
                     │     Order 3 in flight (50ms)         │

Processed 100+ market events while orders were in flight!
```

### Reason 3: Handle Multiple Markets

```cpp
// With async I/O, can manage multiple markets simultaneously

void on_market_data_A(const MarketEvent& event) {
    auto signal = strategy_A_.process_market_event(event);
    if (signal.should_trade) {
        place_order_async(signal.order, [](auto result) {
            // Runs when order completes (later)
        });
    }
    // Immediately available to process market B
}

void on_market_data_B(const MarketEvent& event) {
    auto signal = strategy_B_.process_market_event(event);
    if (signal.should_trade) {
        place_order_async(signal.order, [](auto result) {
            // Runs when order completes (later)
        });
    }
    // Immediately available to process market C
}

// Multiple markets, multiple orders in flight, all on one thread!
```

### Reason 4: Failures and Timeouts

```cpp
// GOOD: Async allows timeouts without blocking
void place_order_async(const Order& order,
                       std::function<void(OrderResult)> callback)
{
    auto request = create_http_request(order);

    // Set timeout (e.g., 5 seconds)
    auto timer = std::make_shared<boost::asio::steady_timer>(
        io_context_, std::chrono::seconds(5));

    timer->async_wait([](const boost::system::error_code& ec) {
        if (!ec) {
            // Timeout occurred
            callback(OrderResult{.success = false, .error = "Timeout"});
        }
    });

    http_client_.async_send(request,
        [callback, timer](const HttpResponse& response) {
            timer->cancel();  // Cancel timeout
            OrderResult result = parse_response(response);
            callback(result);
        });
}

// BAD: Sync blocks until timeout (or forever!)
OrderResult place_order_sync(const Order& order) {
    auto request = create_http_request(order);
    auto response = http_client_.send(request);
    // If network is down, could wait 30+ seconds!
    // Meanwhile, entire bot is frozen!

    return parse_response(response);
}
```

## Real-World Flow Examples

### Example 1: Simple Market Event Processing

```cpp
class TradingBot {
    Strategy strategy_;           // Sync
    OrderManager order_manager_;  // Async

public:
    void on_market_event(const MarketEvent& event) {
        // ─────────────────────────────────────────────
        // STEP 1: Synchronous Strategy (Fast, CPU-bound)
        // ─────────────────────────────────────────────
        auto signal = strategy_.process_market_event(event);
        // Takes ~100 microseconds
        // Returns immediately with decision

        if (!signal.should_trade) {
            return;  // No trade, done
        }

        // ─────────────────────────────────────────────
        // STEP 2: Async Order Placement (Slow, I/O-bound)
        // ─────────────────────────────────────────────
        order_manager_.place_order_async(
            signal.order,
            [this](const OrderResult& result) {
                // This callback runs 50-100ms later when HTTP completes
                handle_order_result(result);
            });
        // Returns immediately! Can process next event

        // ─────────────────────────────────────────────
        // STEP 3: Continue processing other events
        // ─────────────────────────────────────────────
        // Don't wait for order confirmation
        // Keep processing market data from all markets
    }
};
```

**Timeline:**

```
Thread Activity:
0μs:     Market event arrives
         │
         ├──▶ strategy_.process_market_event() [SYNC]
         │    (100μs of CPU computation)
100μs:   │    Returns with Signal
         │
         ├──▶ order_manager_.place_order_async() [ASYNC]
         │    (Initiates HTTP request, returns immediately)
110μs:   │
         │
         ├──▶ Ready for next market event!
         │    (Can process 100+ more events while waiting)
         │
         │    ... processing other markets ...
         │
50ms:    │
         └──▶ HTTP response arrives
              Callback executes: handle_order_result()
```

### Example 2: Multi-Market Processing

```cpp
class MultiMarketBot {
    std::map<std::string, Strategy> strategies_;
    OrderManager order_manager_;

public:
    void on_market_event(const std::string& market_id,
                         const MarketEvent& event)
    {
        // ─────────────────────────────────────────────
        // Process each market synchronously
        // ─────────────────────────────────────────────
        auto& strategy = strategies_[market_id];
        auto signal = strategy.process_market_event(event);  // SYNC

        if (signal.should_trade) {
            // ─────────────────────────────────────────
            // Place order asynchronously
            // ─────────────────────────────────────────
            order_manager_.place_order_async(
                signal.order,
                [this, market_id](const OrderResult& result) {
                    on_order_result(market_id, result);
                });  // ASYNC
        }
    }
};
```

**Timeline with 3 markets:**

```
Time:    0μs    100μs   200μs   300μs   ...   50ms    100ms   150ms
         │      │       │       │             │       │       │
Market A:│──S───┤       │       │             │       │       │
         └──▶O────────────────────────────────┴───R   │       │

Market B:       │───S───┤       │             │       │       │
                └───▶O────────────────────────────────┴───R   │

Market C:               │───S───┤             │       │       │
                        └───▶O────────────────────────────────┴──R

Legend:
S = Strategy (sync)     ~100μs each
O = Order sent (async)  initiates request
R = Result received     ~50-150ms later

All 3 strategies processed in 300μs!
Orders complete independently over next 150ms.
```

### Example 3: Risk Check Before Order

```cpp
class TradingBotWithRisk {
    Strategy strategy_;
    RiskManager risk_manager_;  // Also sync!
    OrderManager order_manager_;

public:
    void on_market_event(const MarketEvent& event) {
        // ─────────────────────────────────────────────
        // STEP 1: Strategy decision (SYNC)
        // ─────────────────────────────────────────────
        auto signal = strategy_.process_market_event(event);

        if (!signal.should_trade) {
            return;
        }

        // ─────────────────────────────────────────────
        // STEP 2: Risk check (SYNC)
        // ─────────────────────────────────────────────
        // Risk check is computation, not I/O - keep it sync!
        if (!risk_manager_.approve_order(signal.order)) {
            log_rejected_order(signal.order);
            return;
        }

        // ─────────────────────────────────────────────
        // STEP 3: Place order (ASYNC)
        // ─────────────────────────────────────────────
        order_manager_.place_order_async(
            signal.order,
            [this](const OrderResult& result) {
                // Update risk manager with result
                risk_manager_.on_order_result(result);  // SYNC
            });
    }
};
```

## Component-by-Component Breakdown

### Summary Table

| Component | Sync/Async | Why | Typical Duration |
|-----------|------------|-----|------------------|
| **Market Data Parsing** | Sync | Pure computation | 1-10 μs |
| **Strategy Calculation** | Sync | Pure computation | 10-1000 μs |
| **Signal Generation** | Sync | Pure computation | 1-10 μs |
| **Risk Checks** | Sync | Pure computation | 10-100 μs |
| **Position Calculation** | Sync | Pure computation | 1-10 μs |
| **Order Creation** | Sync | Pure computation | 1-10 μs |
| | | | |
| **Order Placement** | Async | Network I/O | 10-100 ms |
| **Market Data Reception** | Async | Network I/O | Continuous |
| **Database Queries** | Async | Disk/Network I/O | 1-100 ms |
| **File Logging** | Async | Disk I/O | 1-10 ms |
| **WebSocket Connection** | Async | Network I/O | Continuous |

### Detailed Breakdown

#### 1. Market Data Parsing

```cpp
// SYNCHRONOUS: Fast, deterministic parsing
MarketEvent parse_market_data(const std::string& json) {
    // Parse JSON (fast)
    auto doc = parse_json(json);

    // Extract fields (fast)
    return MarketEvent{
        .market_id = doc["market_id"],
        .price = doc["price"],
        .volume = doc["volume"],
        .timestamp = doc["timestamp"]
    };
}
// ~1-10 microseconds
```

#### 2. Strategy Calculation

```cpp
// SYNCHRONOUS: Pure computation
Signal calculate_signal(const MarketEvent& event) {
    // Calculate indicators
    double ema = calculate_ema(event.price);
    double momentum = calculate_momentum(event);
    double volatility = calculate_volatility(event);

    // Generate signal
    if (ema > event.price && momentum > threshold_) {
        return Signal{.should_trade = true, .side = Side::BUY};
    }

    return Signal{.should_trade = false};
}
// ~10-1000 microseconds
```

#### 3. Risk Checks

```cpp
// SYNCHRONOUS: Fast computation
class RiskManager {
public:
    bool approve_order(const Order& order) {
        // Check position limits
        if (current_position_ + order.quantity > max_position_) {
            return false;
        }

        // Check capital usage
        double capital_needed = order.quantity * order.price;
        if (capital_used_ + capital_needed > max_capital_) {
            return false;
        }

        // Check concentration
        if (order.quantity > max_order_size_) {
            return false;
        }

        return true;
    }
};
// ~10-100 microseconds
```

#### 4. Order Placement

```cpp
// ASYNCHRONOUS: Network I/O
class OrderManager {
public:
    void place_order_async(
        const Order& order,
        std::function<void(OrderResult)> callback)
    {
        // Create HTTP request
        auto request = create_request(order);

        // Send asynchronously
        http_client_.async_post(
            "/api/orders",
            request,
            [callback](const HttpResponse& response) {
                if (response.status == 200) {
                    callback(OrderResult{
                        .success = true,
                        .order_id = response.body["order_id"]
                    });
                } else {
                    callback(OrderResult{
                        .success = false,
                        .error = response.body["error"]
                    });
                }
            });
        // Returns immediately
    }
};
// Initiates request: ~10 microseconds
// Actual completion: 10-100 milliseconds
```

#### 5. Market Data Reception

```cpp
// ASYNCHRONOUS: Continuous network stream
class WebSocketManager {
    websocket::stream<tcp::socket> ws_;

public:
    void start_receiving() {
        do_read();  // Start async read loop
    }

private:
    void do_read() {
        ws_.async_read(
            buffer_,
            [this](boost::system::error_code ec, std::size_t bytes) {
                if (!ec) {
                    // Parse and process (sync)
                    auto event = parse_market_data(
                        beast::buffers_to_string(buffer_.data()));

                    on_market_event(event);

                    buffer_.consume(buffer_.size());
                    do_read();  // Continue reading
                }
            });
    }
};
```

#### 6. Database Logging

```cpp
// ASYNCHRONOUS: Disk I/O
class DatabaseLogger {
public:
    void log_trade_async(const Trade& trade) {
        // Post to I/O thread pool
        boost::asio::post(io_pool_, [this, trade]() {
            // Actual write (blocking, but on separate thread)
            db_.insert("trades", trade.to_json());
        });
        // Returns immediately
    }
};
// Initiates write: ~1 microsecond
// Actual completion: 1-10 milliseconds
```

## Common Misconceptions

### Misconception 1: "Everything should be async for performance"

**WRONG:**

```cpp
// Unnecessary async adds overhead
void calculate_indicators_async(
    const MarketEvent& event,
    std::function<void(Indicators)> callback)
{
    // Why async? This is pure computation!
    async_thread_pool_.post([event, callback]() {
        Indicators ind = calculate_indicators(event);  // Fast!
        callback(ind);
    });
}
```

**RIGHT:**

```cpp
// Keep fast computation synchronous
Indicators calculate_indicators(const MarketEvent& event) {
    // Direct calculation, no async overhead
    return Indicators{
        .ema = calculate_ema(event),
        .momentum = calculate_momentum(event)
    };
}
```

**Why:** Async overhead (heap allocation, task queue, context switch) is 1000+ nanoseconds. For computation that takes 100 microseconds, you're adding 1% overhead for no benefit.

### Misconception 2: "Sync means blocking the entire application"

**WRONG thinking:**
"If process_market_event is synchronous, it blocks everything!"

**RIGHT thinking:**
"If process_market_event is fast (< 1ms), blocking is fine! It returns before the next event arrives."

```cpp
// This is FINE
void on_market_event(const MarketEvent& event) {
    auto signal = strategy_.process_market_event(event);  // 100μs
    // "Blocked" for 100 microseconds - who cares?
    // Next event won't arrive for 10-100ms anyway!
}
```

### Misconception 3: "Async is always faster"

**NOT TRUE:**

```cpp
// SLOWER: Async overhead
auto future = std::async(std::launch::async,
    []() { return 2 + 2; });
auto result = future.get();
// Cost: Thread creation + synchronization = ~10,000+ nanoseconds

// FASTER: Direct computation
auto result = 2 + 2;
// Cost: ~1 nanosecond
```

**Rule:** Async is faster for I/O-bound operations, slower for CPU-bound operations.

### Misconception 4: "I need async for real-time trading"

**WRONG:**
"Real-time means everything must be async!"

**RIGHT:**
"Real-time means low latency. Sync is lower latency for computation!"

```cpp
// LOW LATENCY: Sync computation
void on_market_event(const MarketEvent& event) {
    auto signal = strategy_.process_market_event(event);  // 100μs
    place_order_async(signal.order);  // Initiate order
}
// Total latency: 100μs + network time

// HIGHER LATENCY: Async computation
void on_market_event(const MarketEvent& event) {
    strategy_.process_market_event_async(event,
        [this](Signal signal) {
            place_order_async(signal.order);
        });
}
// Total latency: 100μs + task queue + context switch + network time
// Extra ~1000+ nanoseconds overhead!
```

## Implementation Patterns

### Pattern 1: Sync Strategy, Async I/O (Recommended)

```cpp
class TradingBot {
    boost::asio::io_context io_context_;

    // Components
    WebSocketManager ws_manager_{io_context_};
    Strategy strategy_;  // Sync
    OrderManager order_manager_{io_context_};  // Async I/O

public:
    void run() {
        // Start async I/O operations
        ws_manager_.connect_async([this]() {
            ws_manager_.start_receiving();
        });

        // Run event loop
        io_context_.run();
    }

private:
    void on_market_event(const MarketEvent& event) {
        // ═══════════════════════════════════════════
        // SYNCHRONOUS: Strategy decision
        // ═══════════════════════════════════════════
        auto signal = strategy_.process_market_event(event);

        if (signal.should_trade) {
            // ═══════════════════════════════════════
            // ASYNCHRONOUS: Order placement
            // ═══════════════════════════════════════
            order_manager_.place_order_async(
                signal.order,
                [this](const OrderResult& result) {
                    handle_order_result(result);
                });
        }
    }
};
```

### Pattern 2: Async Wrapper for Sync Strategy (When Threading Needed)

```cpp
class TradingBotWithThreadPool {
    boost::asio::io_context io_context_;
    boost::asio::thread_pool thread_pool_{4};

    Strategy strategy_;  // Thread-safe
    OrderManager order_manager_{io_context_};

public:
    void on_market_event(const MarketEvent& event) {
        // Post strategy computation to thread pool
        boost::asio::post(thread_pool_, [this, event]() {
            // ═══════════════════════════════════════
            // SYNCHRONOUS: Strategy (on worker thread)
            // ═══════════════════════════════════════
            auto signal = strategy_.process_market_event(event);

            if (signal.should_trade) {
                // Post back to I/O thread for order placement
                boost::asio::post(io_context_, [this, signal]() {
                    // ═══════════════════════════════
                    // ASYNCHRONOUS: Order placement
                    // ═══════════════════════════════
                    order_manager_.place_order_async(
                        signal.order,
                        [](const OrderResult& r) {});
                });
            }
        });
    }
};
```

### Pattern 3: Composing Async Operations

```cpp
// When you need to chain multiple async operations
void place_order_with_confirmation(const Order& order) {
    // Step 1: Place order (async)
    order_manager_.place_order_async(order,
        [this](const OrderResult& result) {
            if (result.success) {
                // Step 2: Wait for exchange confirmation (async)
                wait_for_confirmation_async(result.order_id,
                    [this](const OrderStatus& status) {
                        if (status.filled) {
                            // Step 3: Log to database (async)
                            db_logger_.log_trade_async(status.trade);
                        }
                    });
            }
        });
}
```

### Pattern 4: Mixing Sync and Async with Strand

```cpp
// Use strand to serialize access without locks
class MarketHandler {
    boost::asio::io_context::strand strand_;
    Strategy strategy_;  // No mutex needed!
    OrderManager order_manager_;

public:
    MarketHandler(boost::asio::io_context& io)
        : strand_(boost::asio::make_strand(io))
        , order_manager_(io) {}

    void on_market_event(const MarketEvent& event) {
        // All handlers serialized on strand
        boost::asio::post(strand_, [this, event]() {
            // ═══════════════════════════════════════
            // SYNCHRONOUS: Safe to access strategy_
            // ═══════════════════════════════════════
            auto signal = strategy_.process_market_event(event);

            if (signal.should_trade) {
                // ═══════════════════════════════════
                // ASYNCHRONOUS: But callback on strand
                // ═══════════════════════════════════
                order_manager_.place_order_async(
                    signal.order,
                    boost::asio::bind_executor(
                        strand_,
                        [this](const OrderResult& result) {
                            // Also serialized on strand
                            strategy_.on_order_result(result);
                        }));
            }
        });
    }
};
```

## Quick Reference

### Decision Flowchart

```
Is this operation doing I/O (network, disk, etc.)?
│
├─ YES ──▶ Make it ASYNCHRONOUS
│          Examples:
│          • HTTP requests
│          • WebSocket messages
│          • Database queries
│          • File operations
│
└─ NO ───▶ Is it fast computation (< 1ms)?
           │
           ├─ YES ──▶ Make it SYNCHRONOUS
           │          Examples:
           │          • Strategy calculations
           │          • Signal generation
           │          • Risk checks
           │          • Data parsing
           │
           └─ NO ───▶ Is it CPU-heavy (> 5ms)?
                      │
                      ├─ YES ──▶ Keep function SYNCHRONOUS
                      │          but call it ASYNCHRONOUSLY
                      │          (post to thread pool)
                      │
                      └─ NO ───▶ Make it SYNCHRONOUS
                                 (optimize algorithm first!)
```

### The Bottom Line

```cpp
// ✓ GOOD: This is the pattern for 99% of trading bots
class TradingBot {
    void on_market_event(const MarketEvent& event) {
        // Sync: Fast computation
        auto signal = strategy_.process_market_event(event);

        if (signal.should_trade) {
            // Async: Network I/O
            order_manager_.place_order_async(signal.order,
                [](const OrderResult& result) {
                    // Handle result
                });
        }
    }
};

// ✗ BAD: Over-engineering
class TradingBot {
    void on_market_event(const MarketEvent& event) {
        // Why is strategy async? It's just computation!
        strategy_.process_market_event_async(event,
            [this](Signal signal) {
                if (signal.should_trade) {
                    order_manager_.place_order_async(signal.order,
                        [](const OrderResult& result) {
                            // Double async for no reason
                        });
                }
            });
    }
};
```

**Remember:**
- **Strategy = Sync** (it's computation)
- **I/O = Async** (it's waiting)
- **Don't guess, measure!** (profile before optimizing)