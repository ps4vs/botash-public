# Low-Latency Trading Bot: Performance Optimization Guide

**Author**: Performance Analysis
**Date**: 2026-01-18
**Target**: Polymarket WebSocket Trading Bot

---

## Table of Contents

1. [Executive Summary](#executive-summary)
2. [Latency Sources Analysis](#latency-sources-analysis)
3. [Measurement Strategies](#measurement-strategies)
4. [Zero-Overhead Techniques](#zero-overhead-techniques)
5. [Optimization Opportunities](#optimization-opportunities)
6. [Implementation Roadmap](#implementation-roadmap)
7. [Advanced Topics](#advanced-topics)

---

## Executive Summary

**Current Architecture**: Async WebSocket client using Boost.Beast + Boost.Asio
**Target Latency**: Sub-millisecond message processing
**Critical Path**: WebSocket message → JSON parse → Strategy decision → Order placement

**Key Findings**:
- Current implementation has **good foundation** (async I/O, strand-based serialization)
- Major optimization opportunities in **logging** (100-1000µs overhead per message)
- **JSON parsing** is a bottleneck (~10-50µs depending on message size)
- **Memory allocations** in hot path can be eliminated

---

## Latency Sources Analysis

### 1. Network Latency (Unavoidable)
- **Internet round-trip**: 10-100ms (depends on geographic location)
- **DNS resolution**: 5-50ms (cached after first lookup)
- **TLS handshake**: 50-200ms (one-time per connection)
- **WebSocket overhead**: <1ms per message

**Your current implementation**: ✅ Good
- Uses persistent WebSocket (no reconnection overhead)
- TLS session reuse via SSL context
- Async I/O (no blocking waits)

### 2. Application-Level Latency (CRITICAL)

#### Current Hot Path Analysis:

```cpp
// websocket_client.cpp:237-254
do_read() callback:
  1. boost::beast::buffers_to_string()      // ~1-5µs (copy overhead)
  2. buffer_.consume()                       // ~0.1µs (pointer arithmetic)
  3. std::cout << "[ReadLoop] Received..."   // ⚠️ 100-1000µs (SLOW!)
  4. nlohmann::json::parse()                 // ~10-50µs (depends on size)
  5. json_msg.dump(2)                        // ~20-100µs (pretty printing)
  6. std::cout << json_msg.dump(2)           // ⚠️ 100-1000µs (SLOW!)
  7. message_handler_(msg)                   // User code (variable)
```

**Total overhead**: ~250-2200µs **BEFORE** your trading logic even runs!

#### Breakdown:
- **std::cout** alone: 200-2000µs per call (mutex locks, syscalls, formatting)
- **JSON pretty-printing**: 20-100µs (unnecessary string formatting)
- **JSON parsing**: 10-50µs (unavoidable, but can be optimized)
- **Buffer copy**: 1-5µs (can be eliminated)

---

## Measurement Strategies

### Strategy 1: Compile-Time Toggle (Zero Overhead)

**Best for**: Development vs. Production builds

```cpp
// websocket_client.hpp
#ifndef NDEBUG
    #define ENABLE_LATENCY_TRACKING 1
    #define ENABLE_VERBOSE_LOGGING 1
#else
    #define ENABLE_LATENCY_TRACKING 0
    #define ENABLE_VERBOSE_LOGGING 0
#endif
```

```cpp
// websocket_client.cpp
void do_read() {
    // ...
    #if ENABLE_LATENCY_TRACKING
        auto start = std::chrono::high_resolution_clock::now();
    #endif

    // Hot path code here

    #if ENABLE_LATENCY_TRACKING
        auto duration = std::chrono::high_resolution_clock::now() - start;
        latency_tracker_.record(duration);
    #endif
}
```

**Overhead**: 0 bytes, 0 CPU cycles in release build (code eliminated by preprocessor)

### Strategy 2: Constexpr If (C++17, Zero Overhead)

**Best for**: Header-only, template-friendly code

```cpp
// config.hpp
namespace Config {
    constexpr bool TRACK_LATENCY = false;  // Change to true for profiling
    constexpr bool VERBOSE_LOGS = false;
}

// websocket_client.cpp
if constexpr (Config::TRACK_LATENCY) {
    // This entire branch is optimized away when false
    auto start = std::chrono::high_resolution_clock::now();
    process_message(msg);
    auto end = std::chrono::high_resolution_clock::now();
    log_latency(end - start);
} else {
    process_message(msg);  // No latency tracking overhead
}
```

**Overhead**: 0 bytes, 0 CPU cycles (compiler removes dead code)

### Strategy 3: Sampling (Always On, Minimal Overhead)

**Best for**: Production monitoring without full overhead

```cpp
class WebSocketClient {
private:
    uint64_t message_count_ = 0;

    void do_read() {
        // Only track every 100th message
        const bool should_track = (++message_count_ % 100 == 0);

        auto start = should_track ?
            std::chrono::high_resolution_clock::now() :
            std::chrono::high_resolution_clock::time_point{};

        // Process message

        if (should_track) {
            auto duration = std::chrono::high_resolution_clock::now() - start;
            stats_.record(duration);
        }
    }
};
```

**Overhead**: ~2 CPU cycles per message (counter increment + modulo)

### Strategy 4: Aggregated Statistics (Production Grade)

**Best for**: Real-time monitoring without per-message overhead

```cpp
struct LatencyStats {
    std::atomic<uint64_t> count{0};
    std::atomic<uint64_t> sum_ns{0};
    std::atomic<uint64_t> max_ns{0};
    std::atomic<uint64_t> min_ns{UINT64_MAX};

    void record(std::chrono::nanoseconds duration) {
        uint64_t ns = duration.count();
        count.fetch_add(1, std::memory_order_relaxed);
        sum_ns.fetch_add(ns, std::memory_order_relaxed);

        // Update max (lock-free compare-exchange)
        uint64_t current_max = max_ns.load(std::memory_order_relaxed);
        while (ns > current_max &&
               !max_ns.compare_exchange_weak(current_max, ns)) {}

        // Update min
        uint64_t current_min = min_ns.load(std::memory_order_relaxed);
        while (ns < current_min &&
               !min_ns.compare_exchange_weak(current_min, ns)) {}
    }

    void print_and_reset() {
        uint64_t cnt = count.exchange(0);
        uint64_t sum = sum_ns.exchange(0);
        uint64_t max = max_ns.exchange(0);
        uint64_t min = min_ns.exchange(UINT64_MAX);

        if (cnt > 0) {
            std::cout << "[STATS] Messages: " << cnt
                      << " | Avg: " << (sum / cnt) << "ns"
                      << " | Min: " << min << "ns"
                      << " | Max: " << max << "ns" << std::endl;
        }
    }
};
```

**Overhead**: ~10-20ns per message (atomic operations are fast on modern CPUs)

---

## Zero-Overhead Techniques

### Technique 1: Eliminate std::cout in Hot Path

**Problem**: Each `std::cout` call takes 100-1000µs

```cpp
// SLOW (current code)
std::cout << "[ReadLoop] Received " << bytes_transferred << " bytes" << std::endl;
std::cout << "[Message] " << json_msg.dump(2) << std::endl;
```

**Solution A**: Compile-time conditional

```cpp
#if ENABLE_VERBOSE_LOGGING
    std::cout << "[ReadLoop] Received " << bytes_transferred << " bytes" << std::endl;
#endif
```

**Solution B**: Async logging queue (advanced)

```cpp
// Push to lock-free queue, separate thread prints
log_queue_.push(LogEntry{LogLevel::DEBUG, "Message received", bytes_transferred});
```

**Savings**: ~200-2000µs per message

### Technique 2: Eliminate JSON Pretty-Printing

**Problem**: `json.dump(2)` reformats the entire JSON just for logging

```cpp
// SLOW (current code)
std::cout << "[Message] " << json_msg.dump(2) << std::endl;
```

**Solution**: Only dump when debugging

```cpp
#if ENABLE_VERBOSE_LOGGING
    std::cout << "[Message] " << json_msg.dump(2) << std::endl;
#else
    // In production, only log metadata
    std::cout << "[Message] type=" << json_msg["event_type"] << std::endl;
#endif
```

**Savings**: ~20-100µs per message

### Technique 3: Reuse JSON Parser (Memory Pool)

**Problem**: `nlohmann::json::parse()` allocates memory on every message

```cpp
// Current: Allocates new JSON object each time
auto json_msg = nlohmann::json::parse(msg);
```

**Solution**: Pre-allocate parser workspace

```cpp
class WebSocketClient {
private:
    // Reusable JSON parser (no per-message allocation)
    nlohmann::json workspace_;

    void do_read() {
        workspace_ = nlohmann::json::parse(msg);  // Reuses internal buffers
        // ...
    }
};
```

**Savings**: ~5-10µs per message (reduced allocator overhead)

### Technique 4: String View (Avoid Copy)

**Problem**: `buffers_to_string()` copies data

```cpp
// Current: Copies buffer contents
std::string msg = boost::beast::buffers_to_string(buffer_.data());
```

**Solution**: Use string_view for read-only access

```cpp
// Zero-copy access
auto msg_view = boost::beast::buffers_to_string_view(buffer_.data());
// Only copy if needed for async processing
```

**Savings**: ~1-5µs per message

### Technique 5: Stack Allocation for Timestamps

**Problem**: Heap allocation in timing code

```cpp
// Potential allocation
auto start = std::make_unique<std::chrono::time_point>(...);
```

**Solution**: Stack-allocate everything

```cpp
// No heap allocation
auto start = std::chrono::high_resolution_clock::now();
```

**Savings**: ~50-100ns per measurement

---

## Optimization Opportunities

### Priority 1: Remove Hot Path Logging (Immediate Win)

**Impact**: 200-2000µs savings per message
**Effort**: Low (add compile flags)
**Risk**: None

```cpp
// websocket_client.cpp - do_read()

#if ENABLE_VERBOSE_LOGGING
    std::cout << "[ReadLoop] Received " << bytes_transferred << " bytes" << std::endl;

    try {
        auto json_msg = nlohmann::json::parse(msg);
        std::cout << "[Message] " << json_msg.dump(2) << std::endl;
    } catch (const nlohmann::json::parse_error&) {
        std::cout << "[Message] " << msg << std::endl;
    }
#endif

// Always call handler
if (message_handler_) {
    message_handler_(msg);
}
```

### Priority 2: Add Ping/Pong Latency Tracking (High Value)

**Impact**: Measures network RTT (critical for trading)
**Effort**: Low
**Risk**: None

```cpp
class WebSocketClient {
private:
    std::chrono::steady_clock::time_point ping_sent_time_;
    LatencyStats ping_stats_;

    void schedule_ping() {
        // Record when ping was sent
        ping_sent_time_ = std::chrono::steady_clock::now();

        ws_.async_ping({},
            boost::asio::bind_executor(strand_,
                [this](boost::system::error_code ec) {
                    if (!ec) {
                        // Measure RTT
                        auto rtt = std::chrono::steady_clock::now() - ping_sent_time_;
                        ping_stats_.record(rtt);

                        #if ENABLE_VERBOSE_LOGGING
                            std::cout << "[PING] RTT: "
                                      << std::chrono::duration_cast<std::chrono::microseconds>(rtt).count()
                                      << "µs" << std::endl;
                        #endif
                    }
                    schedule_ping();
                }
            )
        );
    }
};
```

### Priority 3: Add Message Processing Latency (Development)

**Impact**: Identifies handler bottlenecks
**Effort**: Medium
**Risk**: Low (only enabled in debug builds)

```cpp
void do_read() {
    // ...

    #if ENABLE_LATENCY_TRACKING
        auto handler_start = std::chrono::high_resolution_clock::now();
    #endif

    if (message_handler_) {
        message_handler_(msg);
    }

    #if ENABLE_LATENCY_TRACKING
        auto handler_duration = std::chrono::high_resolution_clock::now() - handler_start;
        handler_latency_stats_.record(handler_duration);
    #endif
}
```

### Priority 4: Optimize JSON Parsing (Advanced)

**Impact**: 5-20µs savings
**Effort**: High
**Risk**: Medium (requires careful testing)

**Option A**: Use simdjson (5-10x faster)
```cpp
// Replace nlohmann::json with simdjson for hot path
#include <simdjson.h>

simdjson::dom::parser parser;
auto json = parser.parse(msg);
```

**Option B**: Custom parser for known message formats
```cpp
// If you only need specific fields, parse manually
struct OrderBookUpdate {
    std::string asset_id;
    size_t bid_count;

    static OrderBookUpdate parse_fast(std::string_view msg) {
        // Custom parsing (10x faster than generic JSON)
        // ...
    }
};
```

### Priority 5: CPU Affinity & Thread Pinning (Production)

**Impact**: Reduces context switching, improves cache locality
**Effort**: High
**Risk**: Medium (OS-specific)

```cpp
// Pin event loop thread to specific CPU core
#include <pthread.h>

void pin_to_core(int core_id) {
    cpu_set_t cpuset;
    CPU_ZERO(&cpuset);
    CPU_SET(core_id, &cpuset);
    pthread_setaffinity_np(pthread_self(), sizeof(cpu_set_t), &cpuset);
}

// In main.cpp
int main() {
    pin_to_core(2);  // Use dedicated core for trading
    // ...
}
```

---

## Implementation Roadmap

### Phase 1: Measurement (Week 1)
**Goal**: Understand current performance baseline

1. Add compile-time flags (`ENABLE_LATENCY_TRACKING`, `ENABLE_VERBOSE_LOGGING`)
2. Implement ping/pong RTT measurement
3. Add message processing latency tracking
4. Collect 24 hours of statistics

**Expected metrics**:
- Ping RTT: 10-100ms (network dependent)
- Message processing: Current = 250-2200µs, Target = <50µs
- Handler latency: (depends on your trading logic)

### Phase 2: Low-Hanging Fruit (Week 2)
**Goal**: Remove obvious bottlenecks

1. Disable verbose logging in release builds
2. Remove JSON pretty-printing from hot path
3. Add aggregated statistics reporting (every 60s)

**Expected improvement**: 10-20x faster (200µs → 10-20µs)

### Phase 3: Advanced Optimizations (Week 3-4)
**Goal**: Squeeze every microsecond

1. Evaluate simdjson vs nlohmann/json
2. Implement custom parsers for critical messages
3. Profile with perf/VTune to find remaining bottlenecks

**Expected improvement**: 2-5x faster (10-20µs → 2-5µs)

### Phase 4: Production Hardening (Ongoing)
**Goal**: Maintain performance in production

1. Continuous monitoring via aggregated stats
2. Alerting on latency regressions (p99 > threshold)
3. A/B testing for optimization validation

---

## Advanced Topics

### 1. Lock-Free Data Structures

For inter-thread communication (e.g., async logging):

```cpp
#include <boost/lockfree/spsc_queue.hpp>

// Single-producer, single-consumer queue (zero locks)
boost::lockfree::spsc_queue<LogEntry, boost::lockfree::capacity<1024>> log_queue_;

// Producer (hot path)
log_queue_.push(LogEntry{...});  // <10ns

// Consumer (separate thread)
LogEntry entry;
while (log_queue_.pop(entry)) {
    std::cout << entry << std::endl;
}
```

### 2. Memory Pools for JSON Objects

Avoid allocator overhead:

```cpp
#include <boost/pool/object_pool.hpp>

boost::object_pool<nlohmann::json> json_pool_;

// Allocate from pool (faster than malloc)
auto* json = json_pool_.construct();
*json = nlohmann::json::parse(msg);
// ... use json ...
json_pool_.destroy(json);
```

### 3. SIMD JSON Parsing

Use CPU SIMD instructions for faster parsing:

```cpp
// simdjson uses AVX2/SSE4.2 for 5-10x speedup
#include <simdjson.h>

simdjson::dom::parser parser;
simdjson::dom::element json = parser.parse(msg);

// Access fields (zero-copy)
std::string_view asset_id = json["asset_id"];
uint64_t bid_count = json["bids"].get_array().size();
```

### 4. Kernel Bypass Networking (Extreme)

For sub-100µs latency requirements:

- **DPDK**: User-space network driver (bypasses kernel)
- **Solarflare Onload**: Kernel bypass for TCP/UDP
- **Mellanox VMA**: RDMA over Ethernet

**Tradeoff**: Massive complexity, hardware-specific

### 5. Time-Stamping Strategies

Measure different stages:

```cpp
struct MessageTimeline {
    std::chrono::nanoseconds network_receive;   // Kernel timestamp
    std::chrono::nanoseconds app_receive;       // When app received
    std::chrono::nanoseconds parse_complete;    // JSON parsed
    std::chrono::nanoseconds handler_complete;  // Trading logic done
    std::chrono::nanoseconds order_sent;        // Order submitted

    void print() {
        std::cout << "Network→App: " << (app_receive - network_receive).count() << "ns\n"
                  << "Parse: " << (parse_complete - app_receive).count() << "ns\n"
                  << "Handler: " << (handler_complete - parse_complete).count() << "ns\n"
                  << "Order: " << (order_sent - handler_complete).count() << "ns\n";
    }
};
```

---

## Benchmarking Tips

### Use Google Benchmark

```cpp
#include <benchmark/benchmark.h>

static void BM_JSONParse(benchmark::State& state) {
    std::string json_str = R"({"asset_id":"123","bids":[...]})";

    for (auto _ : state) {
        auto json = nlohmann::json::parse(json_str);
        benchmark::DoNotOptimize(json);  // Prevent optimization
    }
}
BENCHMARK(BM_JSONParse);

BENCHMARK_MAIN();
```

### Compiler Optimization Flags

```makefile
# Makefile
CXXFLAGS_RELEASE = -O3 -march=native -DNDEBUG -flto
# -O3: Maximum optimization
# -march=native: Use CPU-specific instructions (AVX2, etc.)
# -DNDEBUG: Disable assertions
# -flto: Link-time optimization
```

### Profiling Tools

1. **perf** (Linux): `perf record -g ./polybot && perf report`
2. **Instruments** (macOS): Time Profiler
3. **VTune** (Intel CPUs): Microarchitecture analysis
4. **Flame Graphs**: Visualize call stacks

---

## Key Takeaways

1. **Measure first**: Don't optimize blindly
2. **Remove I/O from hot path**: std::cout is 100-1000x slower than computation
3. **Use compile-time flags**: Zero overhead in production
4. **Aggregate stats**: Don't log per-message in production
5. **Profile regularly**: Performance regressions creep in
6. **Know your target**: Sub-millisecond? Sub-microsecond? Design accordingly

---

## Recommended Reading

- **"Systems Performance"** by Brendan Gregg (profiling techniques)
- **"Optimized C++"** by Kurt Guntheroth (low-latency patterns)
- **"Every Programmer Should Know About Memory"** by Ulrich Drepper
- **Blog**: [Mechanical Sympathy](https://mechanical-sympathy.blogspot.com/) by Martin Thompson

---

## Next Steps

1. Read this document thoroughly
2. Decide on measurement strategy (Phase 1)
3. Implement baseline latency tracking
4. Collect 24h of data
5. Review data and prioritize optimizations

**Questions?** Re-read the relevant section or profile your specific use case.

---

**Document Version**: 1.0
**Last Updated**: 2026-01-18
**Status**: Ready for Implementation
