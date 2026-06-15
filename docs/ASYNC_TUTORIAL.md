# Async Programming Tutorial: From Blocking to Non-Blocking WebSocket

## Quick Start: Current State

✅ **Completed (Header Setup):**
- Async method declarations in `websocket_client.hpp`
- All member variables added (`ping_timer_`, `strand_`, state flags, callbacks)
- Helper method declarations (`do_read()`, `schedule_ping()`)

📋 **Next Steps (Implementation in .cpp):**

| Phase | Task | Status | File |
|-------|------|--------|------|
| 1 | Update constructor to initialize `ping_timer_` and `strand_` | 🔨 TODO | `websocket_client.cpp` |
| 1 | Implement `set_message_handler()` and `set_error_handler()` | 🔨 TODO | `websocket_client.cpp` |
| 2 | Implement `async_connect()` with 4-step chain | 🔨 TODO | `websocket_client.cpp` |
| 3 | Implement `run()` and `stop()` | 🔨 TODO | `websocket_client.cpp` |
| 4 | Implement `async_subscribe()` | 🔨 TODO | `websocket_client.cpp` |
| 5 | Implement `start_read_loop()` and `do_read()` | 🔨 TODO | `websocket_client.cpp` |
| 6 | Implement `start_ping_timer()` and `schedule_ping()` | 🔨 TODO | `websocket_client.cpp` |
| 7 | Refactor `main.cpp` to use async API | 🔨 TODO | `main.cpp` |
| 8 | Optional: Remove old sync methods | 🔨 TODO | Both files |

**Required includes (already in header):**
```cpp
#include <functional>        // For std::function
#include <atomic>            // For std::atomic<bool>
#include <boost/asio.hpp>    // For io_context, strand, steady_timer
```

---

## Table of Contents
1. [Why Async? Understanding the Problem](#why-async)
2. [Async Programming Fundamentals](#async-fundamentals)
3. [Boost.Asio Core Concepts](#boost-asio-core-concepts)
4. [Three Key Async Patterns](#three-key-async-patterns)
5. [Phase-by-Phase Implementation Guide](#implementation-guide)
6. [Common Pitfalls and How to Avoid Them](#common-pitfalls)
7. [Testing and Debugging Async Code](#testing-debugging)

---

## Why Async? Understanding the Problem

### Current Synchronous Code

```cpp
// main.cpp - Current blocking implementation
while(true) {
    // Check if it's time to ping (every 30 seconds)
    if (now() - last_ping >= 30s) {
        ws_client.ping();  // ❌ BLOCKS for ~20-50ms (round-trip time)
        last_ping = now();
    }

    std::string msg = ws_client.read_message();  // ❌ BLOCKS until message arrives
    process(msg);  // Process takes ~5ms
}
```

### The Problems

**Problem 1: Ping Timing is Imprecise**
```
Timeline:
00:00.000  Last ping sent
00:29.995  Time to ping! But...
00:30.000  Still blocked in read_message()
00:30.500  Message arrives, read completes
00:30.505  NOW we check time and send ping  ❌ 505ms late!
```

**Problem 2: Wasted Time**
```
CPU Timeline:
[Read blocking....................] [Process 5ms] [Read blocking............]
 ^^^^^^^^^^^^^ Wasting CPU cycles ^^^^^^^^^^^^^

During blocking reads, the CPU does NOTHING. It just waits!
```

**Problem 3: Can't Handle Multiple Operations**
```
What if we want to:
- Read messages from WebSocket
- Send periodic pings
- Handle HTTP requests
- Update UI
- Log metrics

With blocking code, we'd need ONE THREAD PER TASK!
4 tasks = 4 threads = 4MB+ of stack memory + context switching overhead
```

### Async Solution

```cpp
// Async approach
int main() {
    // Set up what to do when message arrives
    ws_client.set_message_handler([](const string& msg) {
        process(msg);  // Called automatically when message ready
    });

    // Start concurrent operations
    ws_client.async_connect([&](error_code ec) {
        ws_client.async_subscribe(token_ids, [&](error_code ec) {
            ws_client.start_read_loop();    // Keep reading forever
            ws_client.start_ping_timer();   // Ping every 30s exactly
        });
    });

    // Run event loop - manages ALL operations efficiently
    ws_client.run();  // Single thread handles everything!
}
```

**Benefits:**
```
Timeline with Async:
00:00.000  Connection established
00:00.001  Read initiated (non-blocking)
00:00.001  Ping timer started (30s)
          [CPU free to do other work]
00:00.100  Message arrives → handler called → process → read again
00:00.200  Message arrives → handler called → process → read again
00:30.000  Timer fires → send ping → reschedule timer  ✓ PRECISE!
```

---

## Async Programming Fundamentals

### Synchronous vs Asynchronous

#### Synchronous (Blocking)
```cpp
void cook_dinner() {
    boil_water();      // Wait 5 min standing at stove ❌
    chop_vegetables(); // Then chop (3 min)
    fry_food();        // Then fry (10 min)
    // Total: 18 minutes
}
```

#### Asynchronous (Non-blocking)
```cpp
void cook_dinner_async() {
    start_boiling_water([&]() {
        // Called when water boils
        add_pasta();
    });

    // Don't wait! Do other things
    chop_vegetables();  // While water boils!
    prepare_sauce();

    // When water boils, callback is invoked
    // Total: ~8 minutes (things happen in parallel)
}
```

### Key Concepts

#### 1. **Non-Blocking Calls**
```cpp
// Blocking (synchronous)
std::string msg = socket.read();  // Waits here until data arrives
process(msg);

// Non-blocking (asynchronous)
socket.async_read(buffer,
    [](error_code ec, size_t bytes) {  // Callback
        // Called later when data arrives
        process(buffer);
    }
);
// Continues immediately! Doesn't wait!
```

#### 2. **Callbacks (Completion Handlers)**
A callback is a function that gets called when an operation completes.

```cpp
// Callback signature for async_read:
void callback(boost::system::error_code ec, std::size_t bytes_transferred);

// Lambda callback (most common)
ws_.async_read(buffer,
    [this](error_code ec, size_t bytes) {
        if (ec) {
            std::cerr << "Error: " << ec.message() << std::endl;
            return;
        }

        std::cout << "Received " << bytes << " bytes!" << std::endl;
    }
);
```

#### 3. **Event Loop (io_context)**
Think of `io_context` as a "task manager" that:
- Keeps track of all pending async operations
- Calls callbacks when operations complete
- Runs in a loop until all work is done

```cpp
boost::asio::io_context ioc;

// Queue up some work
socket.async_read(buffer, handler1);
timer.async_wait(handler2);
socket.async_write(data, handler3);

// Start the event loop
ioc.run();  // Processes all operations, calls handlers
// Blocks here until all work complete or ioc.stop() called
```

**Event Loop Timeline:**
```
ioc.run() starts
  ↓
[Check for completed operations]
  ↓
Operation 1 done? → Call handler1
  ↓
Operation 2 done? → Call handler2
  ↓
Any more work? → Loop back
  ↓
No more work → ioc.run() returns
```

---

## Boost.Asio Core Concepts

### 1. io_context - The Event Loop

```cpp
boost::asio::io_context ioc;

// io_context manages:
// - Timers
// - Sockets
// - File I/O
// - Custom async operations

// Start processing events
ioc.run();  // Blocks, running callbacks

// Stop processing
ioc.stop();  // Makes run() return
```

**How it works:**
```cpp
boost::asio::io_context ioc;

// Start async read
socket.async_read(buffer, [](error_code ec, size_t bytes) {
    std::cout << "Read complete!" << std::endl;
});

std::cout << "Before run()" << std::endl;
ioc.run();  // Blocks here, waits for read to complete
std::cout << "After run()" << std::endl;

// Output:
// Before run()
// Read complete!       ← Called by io_context when read finishes
// After run()
```

### 2. steady_timer - Async Timer

```cpp
boost::asio::io_context ioc;
boost::asio::steady_timer timer(ioc);

// Set timer for 5 seconds from now
timer.expires_after(std::chrono::seconds(5));

// Start async wait
timer.async_wait([](error_code ec) {
    if (!ec) {
        std::cout << "Timer fired after 5 seconds!" << std::endl;
    }
});

// Timer is non-blocking! This runs immediately
std::cout << "Timer started, not waiting..." << std::endl;

ioc.run();  // Wait for timer
```

**Output:**
```
Timer started, not waiting...
[5 seconds pass]
Timer fired after 5 seconds!
```

### 3. strand - Thread Safety

When you run `io_context` on multiple threads, callbacks might run concurrently. A **strand** ensures callbacks execute one-at-a-time.

```cpp
boost::asio::io_context ioc;
boost::asio::strand<io_context::executor_type> strand(ioc.get_executor());

// Without strand (UNSAFE with multiple threads):
socket.async_read(buffer,
    [this](error_code ec, size_t bytes) {
        this->data = parse(buffer);  // ❌ Race condition!
    }
);

// With strand (SAFE):
socket.async_read(buffer,
    boost::asio::bind_executor(strand,
        [this](error_code ec, size_t bytes) {
            this->data = parse(buffer);  // ✓ Serialized access
        }
    )
);
```

**Why strand?**
```
Without strand (2 threads running ioc):
Thread 1: callback1() running  |
Thread 2: callback2() running  | ← Both access shared data = CRASH!

With strand:
Thread 1: callback1() running  | callback2() queued
Thread 2: [waiting]            |
Thread 1: [done]               |
Thread 2:                      | callback2() running ✓
```

---

## Three Key Async Patterns

### Pattern 1: Callback Chain (Sequential Operations)

Use when operations depend on each other (A must complete before B starts).

```cpp
// Goal: Connect → Handshake → Send Data

void start() {
    // Step 1: Connect
    socket.async_connect(endpoint,
        [this](error_code ec) {
            if (ec) {
                std::cerr << "Connect failed!" << std::endl;
                return;
            }

            // Step 2: Handshake (only after connect succeeds)
            socket.async_handshake(
                [this](error_code ec) {
                    if (ec) {
                        std::cerr << "Handshake failed!" << std::endl;
                        return;
                    }

                    // Step 3: Send data (only after handshake succeeds)
                    socket.async_write(data,
                        [this](error_code ec, size_t bytes) {
                            std::cout << "Sent " << bytes << " bytes!" << std::endl;
                        }
                    );
                }
            );
        }
    );
}
```

**Flow:**
```
async_connect() returns immediately
  ↓
[Network: establishing connection...]
  ↓
Connect completes → Callback 1 invoked
  ↓
async_handshake() called, returns immediately
  ↓
[Network: SSL handshake...]
  ↓
Handshake completes → Callback 2 invoked
  ↓
async_write() called
  ↓
Write completes → Callback 3 invoked
  ↓
Done!
```

### Pattern 2: Self-Perpetuating Loop (Continuous Operations)

Use for operations that should repeat indefinitely (like reading messages).

```cpp
void start_reading() {
    do_read();  // Kick off the loop
}

void do_read() {
    socket.async_read(buffer,
        [this](error_code ec, size_t bytes) {
            if (ec) {
                std::cerr << "Read error: " << ec.message() << std::endl;
                return;  // Stop loop on error
            }

            // Process message
            process_message(buffer);

            // CRITICAL: Call do_read() again to continue loop!
            do_read();  // ← This makes it loop forever
        }
    );
}
```

**Flow:**
```
do_read() called
  ↓
async_read() initiated
  ↓
[Waiting for message...]
  ↓
Message arrives → Callback invoked
  ↓
Process message
  ↓
do_read() called again → Loop continues!
  ↓
[Waiting for next message...]
  ↓
... (repeats forever until error)
```

**Why this works:**
- `async_read` returns immediately (non-blocking)
- Callback calls `do_read()` which calls `async_read()` again
- Creates infinite async loop without blocking!

### Pattern 3: Self-Rescheduling Timer (Periodic Operations)

Use for operations that should happen at regular intervals (like pings).

```cpp
boost::asio::steady_timer timer_;

void start_timer() {
    schedule_next();  // Kick off
}

void schedule_next() {
    // Set timer for 30 seconds from now
    timer_.expires_after(std::chrono::seconds(30));

    timer_.async_wait(
        [this](error_code ec) {
            if (ec == boost::asio::error::operation_aborted) {
                return;  // Timer was cancelled
            }

            if (ec) {
                std::cerr << "Timer error!" << std::endl;
                return;
            }

            // Do periodic work
            send_ping();

            // CRITICAL: Reschedule for next interval
            schedule_next();  // ← Keeps timer going!
        }
    );
}

void stop_timer() {
    timer_.cancel();  // Triggers callback with operation_aborted
}
```

**Timeline:**
```
T=0:    schedule_next() called → timer set for T=30
T=30:   Timer fires → Callback invoked
        send_ping() executed
        schedule_next() called → timer set for T=60
T=60:   Timer fires → Callback invoked
        send_ping() executed
        schedule_next() called → timer set for T=90
... (continues until stop_timer() called)
```

---

## Implementation Guide

### Current Status

✅ **COMPLETED:** Header file setup
- Async method declarations added to `include/websocket_client.hpp`
- Member variables added: `ping_timer_`, `strand_`, state flags, callbacks
- Helper method declarations: `do_read()`, `schedule_ping()`

📝 **TO DO:** Implement the methods in `src/websocket_client.cpp`

---

### Phase 1: Add Infrastructure

**Goal:** Initialize async components in the constructor.

#### Current Header State

**File:** `include/websocket_client.hpp` (Lines 145-210)

The header now has all async declarations:

```cpp
// ========== ASYNC API (New) ==========
void async_connect(std::function<void(boost::system::error_code)> handler);
void async_subscribe(const nlohmann::json& token_ids,
                     std::function<void(boost::system::error_code)> handler);
void set_message_handler(std::function<void(const std::string&)> handler);
void set_error_handler(std::function<void(const std::string&)> handler);
void start_read_loop();
void start_ping_timer();
void stop_ping_timer();
void run();
void stop();

private:
    void do_read();          // Internal read loop handler
    void schedule_ping();    // Internal ping scheduling
```

**Private Members (Lines 220-245):**

```cpp
// Boost.Asio components
boost::asio::io_context ioc_;
boost::asio::steady_timer ping_timer_;  // ← Already added!
boost::asio::strand<boost::asio::io_context::executor_type> strand_;  // ← Already added!
boost::asio::ssl::context ssl_ctx_;
boost::asio::ip::tcp::resolver resolver_;

// WebSocket stream
boost::beast::websocket::stream<
    boost::beast::ssl_stream<boost::asio::ip::tcp::socket>
> ws_;

// Buffer for reading messages
boost::beast::flat_buffer buffer_;

// State management for async operations
bool connected_ = false;                // ← Already added!
bool reading_ = false;                   // ← Already added!
std::atomic<bool> shutdown_{false};      // ← Already added!

// User callbacks
std::function<void(const std::string&)> message_handler_;  // ← Already added!
std::function<void(const std::string&)> error_handler_;    // ← Already added!
```

**Why each member?**

- `ping_timer_`: Provides precise 30-second intervals for pings (non-blocking!)
- `strand_`: Ensures callbacks don't run concurrently (thread-safe without mutexes)
- `connected_`: Tracks connection state (prevents operations when disconnected)
- `reading_`: Prevents starting multiple reads at once (would cause race condition)
- `shutdown_`: Signal to stop all async operations gracefully
- `message_handler_`: User's function to process messages (called on each message)
- `error_handler_`: User's function to handle errors (called on connection errors)

#### Step 1.1: Update Constructor

**File:** `src/websocket_client.cpp` (Lines 23-40)

**Current constructor:**
```cpp
WebSocketClient::WebSocketClient(const std::string& host,
                                 const std::string& port,
                                 const std::string& path)
    : host_(host)
    , port_(port)
    , path_(path)
    , ioc_()
    , ssl_ctx_(boost::asio::ssl::context::tlsv12_client)
    , resolver_(ioc_)
    , ws_(ioc_, ssl_ctx_)
{
    ssl_ctx_.set_default_verify_paths();
    ssl_ctx_.set_verify_mode(boost::asio::ssl::verify_peer);
}
```

**Update to:**
```cpp
WebSocketClient::WebSocketClient(const std::string& host,
                                 const std::string& port,
                                 const std::string& path)
    : host_(host)
    , port_(port)
    , path_(path)
    , ioc_()
    , ssl_ctx_(boost::asio::ssl::context::tlsv12_client)
    , resolver_(ioc_)
    , ws_(ioc_, ssl_ctx_)
    , ping_timer_(ioc_)  // NEW: Initialize timer with io_context
    , strand_(ioc_.get_executor())  // NEW: Initialize strand
{
    ssl_ctx_.set_default_verify_paths();
    ssl_ctx_.set_verify_mode(boost::asio::ssl::verify_peer);

    std::cout << "[WebSocketClient] Initialized with async support" << std::endl;

    // State flags already initialized via in-class initializers:
    // - connected_ = false
    // - reading_ = false
    // - shutdown_ = false
}
```

**Key points:**
- `ping_timer_(ioc_)`: Timer needs io_context to schedule callbacks
- `strand_(ioc_.get_executor())`: Strand needs executor from io_context
- State flags use in-class initializers (already set in header)

#### Step 1.2: Add Callback Setters

**File:** `src/websocket_client.cpp` (Add after `close()` method)

```cpp
/**
 * Set handler for incoming messages
 */
void WebSocketClient::set_message_handler(
    std::function<void(const std::string&)> handler
) {
    message_handler_ = std::move(handler);  // Move to avoid copy
    std::cout << "[WebSocketClient] Message handler registered" << std::endl;
}

/**
 * Set handler for errors
 */
void WebSocketClient::set_error_handler(
    std::function<void(const std::string&)> handler
) {
    error_handler_ = std::move(handler);  // Move to avoid copy
    std::cout << "[WebSocketClient] Error handler registered" << std::endl;
}
```

**Usage:**
```cpp
// In main.cpp
ws_client.set_message_handler([](const std::string& msg) {
    std::cout << "Got message: " << msg << std::endl;
});

ws_client.set_error_handler([](const std::string& error) {
    std::cerr << "Error: " << error << std::endl;
});
```

**Test Phase 1:**
```bash
make clean && make
# Should compile successfully with no errors
./build/polybot
# Should run with existing sync code still working
```

---

### Phase 2: Async Connect Chain

**Goal:** Convert blocking `connect()` to async with 4-step chain.

#### The Four Steps

1. **DNS Resolution**: `www.example.com` → `93.184.216.34`
2. **TCP Connect**: Establish TCP connection
3. **SSL Handshake**: Negotiate encryption
4. **WebSocket Handshake**: Upgrade to WebSocket protocol

#### Implementation

```cpp
void WebSocketClient::async_connect(
    std::function<void(boost::system::error_code)> handler
) {
    std::cout << "[AsyncConnect] Starting..." << std::endl;

    // Step 1: DNS Resolution
    resolver_.async_resolve(
        host_, port_,
        boost::asio::bind_executor(strand_,
            [this, handler](boost::system::error_code ec, auto results) {
                if (ec) {
                    std::cerr << "[AsyncConnect] DNS failed: " << ec.message() << std::endl;
                    return handler(ec);
                }

                std::cout << "[AsyncConnect] DNS resolved" << std::endl;

                // Step 2: TCP Connect
                boost::asio::async_connect(
                    ws_.next_layer().next_layer(),  // TCP socket layer
                    results,
                    boost::asio::bind_executor(strand_,
                        [this, handler](boost::system::error_code ec, auto endpoint) {
                            if (ec) {
                                std::cerr << "[AsyncConnect] TCP failed: " << ec.message() << std::endl;
                                return handler(ec);
                            }

                            std::cout << "[AsyncConnect] TCP connected" << std::endl;

                            // Set SNI hostname for SSL
                            if (!SSL_set_tlsext_host_name(
                                ws_.next_layer().native_handle(),
                                host_.c_str()
                            )) {
                                boost::system::error_code ssl_ec(
                                    static_cast<int>(::ERR_get_error()),
                                    boost::asio::error::get_ssl_category()
                                );
                                return handler(ssl_ec);
                            }

                            // Step 3: SSL Handshake
                            ws_.next_layer().async_handshake(
                                boost::asio::ssl::stream_base::client,
                                boost::asio::bind_executor(strand_,
                                    [this, handler](boost::system::error_code ec) {
                                        if (ec) {
                                            std::cerr << "[AsyncConnect] SSL failed: "
                                                      << ec.message() << std::endl;
                                            return handler(ec);
                                        }

                                        std::cout << "[AsyncConnect] SSL handshake complete" << std::endl;

                                        // Step 4: WebSocket Handshake
                                        ws_.async_handshake(
                                            host_, path_,
                                            boost::asio::bind_executor(strand_,
                                                [this, handler](boost::system::error_code ec) {
                                                    if (!ec) {
                                                        std::cout << "[AsyncConnect] ✅ Connected!" << std::endl;
                                                        connected_ = true;
                                                    } else {
                                                        std::cerr << "[AsyncConnect] WS failed: "
                                                                  << ec.message() << std::endl;
                                                    }
                                                    handler(ec);
                                                }
                                            )
                                        );
                                    }
                                )
                            );
                        }
                    )
                );
            }
        )
    );
}
```

**Execution Flow:**
```
async_connect(handler) called
  ↓
async_resolve() initiated → returns immediately
  ↓
[DNS lookup happening...]
  ↓
DNS complete → Lambda 1 called
  ↓
async_connect() (TCP) initiated → returns immediately
  ↓
[TCP connection...]
  ↓
TCP complete → Lambda 2 called
  ↓
async_handshake() (SSL) initiated → returns immediately
  ↓
[SSL negotiation...]
  ↓
SSL complete → Lambda 3 called
  ↓
async_handshake() (WS) initiated → returns immediately
  ↓
[WebSocket upgrade...]
  ↓
WS complete → Lambda 4 called → handler(ec) called
  ↓
Done! User's callback invoked
```

---

### Phase 3: Event Loop (run/stop)

**Goal:** Provide mechanism to run io_context and stop it gracefully.

```cpp
void WebSocketClient::run() {
    std::cout << "[EventLoop] Starting..." << std::endl;
    ioc_.run();  // Blocks here until stop() called or no more work
    std::cout << "[EventLoop] Stopped" << std::endl;
}

void WebSocketClient::stop() {
    std::cout << "[EventLoop] Stopping..." << std::endl;
    shutdown_ = true;  // Signal all operations to stop

    stop_ping_timer();  // Cancel timer

    if (connected_) {
        // Close WebSocket asynchronously
        ws_.async_close(
            boost::beast::websocket::close_code::normal,
            boost::asio::bind_executor(strand_,
                [](boost::system::error_code ec) {
                    if (ec) {
                        std::cerr << "[Close] Error: " << ec.message() << std::endl;
                    } else {
                        std::cout << "[Close] Connection closed" << std::endl;
                    }
                }
            )
        );
    }

    ioc_.stop();  // Stop event loop
}
```

**Usage:**
```cpp
int main() {
    WebSocketClient client(...);

    // Set up async operations...

    // Start event loop (blocks here)
    client.run();

    // When client.stop() is called, run() returns here
    std::cout << "Program exiting..." << std::endl;
}
```

---

### Phase 5: Async Read Loop (CRITICAL)

**Goal:** Continuous non-blocking message reading.

```cpp
void WebSocketClient::start_read_loop() {
    if (!connected_) {
        std::cerr << "[ReadLoop] Not connected!" << std::endl;
        return;
    }

    std::cout << "[ReadLoop] Starting..." << std::endl;
    do_read();  // Kick off the loop
}

void WebSocketClient::do_read() {
    // Safety checks
    if (!connected_ || shutdown_) {
        std::cout << "[ReadLoop] Stopping (shutdown or disconnected)" << std::endl;
        return;
    }

    if (reading_) {
        std::cerr << "[ReadLoop] ERROR: Already reading!" << std::endl;
        return;
    }

    reading_ = true;  // Mark as reading

    // Start async read
    ws_.async_read(
        buffer_,
        boost::asio::bind_executor(strand_,
            [this](boost::system::error_code ec, std::size_t bytes_transferred) {
                reading_ = false;  // Read complete

                // Handle errors
                if (ec) {
                    if (ec == boost::asio::error::operation_aborted) {
                        std::cout << "[ReadLoop] Operation cancelled (shutdown)" << std::endl;
                        return;  // Stop loop
                    }

                    if (ec == boost::beast::websocket::error::closed) {
                        std::cout << "[ReadLoop] Connection closed by server" << std::endl;
                    } else {
                        std::cerr << "[ReadLoop] Error: " << ec.message() << std::endl;
                    }

                    // Notify user
                    if (error_handler_) {
                        error_handler_("Read error: " + ec.message());
                    }

                    connected_ = false;
                    return;  // Stop loop
                }

                // Success! Process message
                std::string msg = boost::beast::buffers_to_string(buffer_.data());
                buffer_.consume(buffer_.size());  // Clear buffer

                std::cout << "[ReadLoop] Received " << bytes_transferred << " bytes" << std::endl;

                // Call user's message handler
                if (message_handler_) {
                    try {
                        message_handler_(msg);
                    } catch (const std::exception& e) {
                        std::cerr << "[ReadLoop] Handler threw exception: "
                                  << e.what() << std::endl;
                    }
                }

                // CRITICAL: Continue the loop!
                do_read();
            }
        )
    );
}
```

**Key Points:**

1. **Self-perpetuating**: Handler calls `do_read()` at the end
2. **Error handling**: Stops loop on error, notifies user
3. **Safety**: Uses `reading_` flag to prevent concurrent reads
4. **Graceful**: Checks `shutdown_` flag to stop cleanly

---

### Phase 6: Periodic Ping Timer

**Goal:** Send pings every 30 seconds, precisely.

```cpp
void WebSocketClient::start_ping_timer() {
    std::cout << "[PingTimer] Starting (30s intervals)" << std::endl;
    schedule_ping();
}

void WebSocketClient::schedule_ping() {
    if (!connected_ || shutdown_) {
        return;
    }

    // Set timer for 30 seconds from now
    ping_timer_.expires_after(std::chrono::seconds(30));

    // Wait for timer
    ping_timer_.async_wait(
        boost::asio::bind_executor(strand_,
            [this](boost::system::error_code ec) {
                if (ec == boost::asio::error::operation_aborted) {
                    std::cout << "[PingTimer] Cancelled" << std::endl;
                    return;  // Timer was stopped
                }

                if (ec) {
                    std::cerr << "[PingTimer] Error: " << ec.message() << std::endl;
                    return;
                }

                if (!connected_ || shutdown_) {
                    return;
                }

                // Send ping
                std::cout << "[PING] Sending..." << std::endl;

                ws_.async_ping(
                    {},  // Empty payload
                    boost::asio::bind_executor(strand_,
                        [this](boost::system::error_code ec) {
                            if (!ec) {
                                std::cout << "[PING] ✓ Acknowledged" << std::endl;
                            } else {
                                std::cerr << "[PING] ✗ Failed: " << ec.message() << std::endl;
                            }

                            // CRITICAL: Reschedule for next ping
                            schedule_ping();
                        }
                    )
                );
            }
        )
    );
}

void WebSocketClient::stop_ping_timer() {
    std::cout << "[PingTimer] Stopping..." << std::endl;
    ping_timer_.cancel();  // Triggers callback with operation_aborted
}
```

**Timeline:**
```
T=0.000s   start_ping_timer() → schedule_ping() → timer set for T=30
T=30.000s  Timer fires → async_ping() → schedule_ping() → timer set for T=60
T=60.000s  Timer fires → async_ping() → schedule_ping() → timer set for T=90
...
```

---

### Phase 7: Refactor main.cpp

**Before (Synchronous):**
```cpp
while(true) {
    if (time_for_ping) ws_client.ping();  // Blocks
    std::string msg = ws_client.read_message();  // Blocks
    process(msg);
}
```

**After (Asynchronous):**
```cpp
// Set up message handler
int message_count = 0;
ws_client.set_message_handler([&](const std::string& msg) {
    auto json = nlohmann::json::parse(msg);

    if (json.is_array()) {
        for (const auto& book : json) {
            std::cout << "[BOOK] Asset: " << book["asset_id"] << std::endl;
            std::cout << "Bids: " << book["bids"].size() << std::endl;
        }
    }

    if (++message_count >= 100) {
        std::cout << "Received 100 messages, stopping..." << std::endl;
        ws_client.stop();
    }
});

// Set up error handler
ws_client.set_error_handler([&](const std::string& error) {
    std::cerr << "[ERROR] " << error << std::endl;
    ws_client.stop();
});

// Connect (async chain)
ws_client.async_connect([&](boost::system::error_code ec) {
    if (ec) {
        std::cerr << "Connection failed: " << ec.message() << std::endl;
        return;
    }

    // Subscribe
    ws_client.async_subscribe(token_ids, [&](boost::system::error_code ec) {
        if (ec) {
            std::cerr << "Subscribe failed: " << ec.message() << std::endl;
            return;
        }

        // Start operations
        ws_client.start_read_loop();     // Read messages continuously
        ws_client.start_ping_timer();    // Ping every 30s
    });
});

// Run event loop (blocks here)
ws_client.run();

std::cout << "Program finished!" << std::endl;
```

---

## Common Pitfalls and How to Avoid Them

### Pitfall 1: Forgetting to Call `ioc.run()`

```cpp
❌ WRONG:
ws_client.async_connect([](ec) {
    std::cout << "Connected!" << std::endl;
});
// Program exits immediately! Handler never called!

✓ CORRECT:
ws_client.async_connect([](ec) {
    std::cout << "Connected!" << std::endl;
});
ws_client.run();  // Wait for async operations
```

### Pitfall 2: Not Continuing the Read Loop

```cpp
❌ WRONG:
void do_read() {
    ws_.async_read(buffer, [this](ec, bytes) {
        process_message();
        // Missing do_read()! Only reads ONE message!
    });
}

✓ CORRECT:
void do_read() {
    ws_.async_read(buffer, [this](ec, bytes) {
        process_message();
        do_read();  // Continue loop!
    });
}
```

### Pitfall 3: Capturing by Reference in Async Callbacks

```cpp
❌ DANGEROUS:
void send_data() {
    std::string msg = "Hello";
    ws_.async_write(boost::asio::buffer(msg),  // ← References local var
        [&msg](ec, bytes) {  // ← msg destroyed before callback runs!
            std::cout << msg << std::endl;  // CRASH!
        }
    );
}  // ← msg destroyed here

✓ SAFE:
void send_data() {
    auto msg = std::make_shared<std::string>("Hello");
    ws_.async_write(boost::asio::buffer(*msg),
        [msg](ec, bytes) {  // ← Captures shared_ptr, keeps msg alive
            std::cout << *msg << std::endl;  // Safe!
        }
    );
}
```

### Pitfall 4: Not Handling Errors

```cpp
❌ WRONG:
ws_.async_read(buffer, [this](ec, bytes) {
    // Ignoring ec! What if connection closed?
    process(buffer);
});

✓ CORRECT:
ws_.async_read(buffer, [this](ec, bytes) {
    if (ec) {
        std::cerr << "Error: " << ec.message() << std::endl;
        return;  // Stop on error
    }
    process(buffer);
});
```

---

## Testing and Debugging Async Code

### Debug Logging

Add timestamps to understand execution order:

```cpp
#define LOG(msg) \
    std::cout << "[" << std::chrono::system_clock::now() << "] " << msg << std::endl

LOG("Starting async_connect");
ws_.async_connect(endpoint, [](ec) {
    LOG("Connect callback invoked");
});
LOG("async_connect returned");

// Output:
// [T=0.000] Starting async_connect
// [T=0.001] async_connect returned     ← Returns immediately!
// [T=0.145] Connect callback invoked   ← Callback later
```

### Testing Async Operations

```cpp
// Test async connect
void test_connect() {
    boost::asio::io_context ioc;
    WebSocketClient client(ioc, ...);

    bool connect_called = false;

    client.async_connect([&](error_code ec) {
        ASSERT(!ec);  // No error
        connect_called = true;
        ioc.stop();  // Stop test
    });

    ioc.run();  // Run until callback stops it

    ASSERT(connect_called);  // Verify callback was invoked
}
```

### Common Error Codes

```cpp
boost::asio::error::operation_aborted  // Operation was cancelled
boost::asio::error::connection_refused  // Server rejected connection
boost::asio::error::eof                 // Connection closed normally
boost::beast::websocket::error::closed  // WebSocket close frame received
```

---

## Summary

### Key Takeaways

1. **Async = Non-blocking**: Operations return immediately, callbacks invoked later
2. **io_context is the heart**: Manages all async operations
3. **Three patterns**: Callback chains, self-perpetuating loops, self-rescheduling timers
4. **Callbacks are powerful**: Enable concurrent operations on single thread
5. **Error handling is critical**: Always check `error_code`

### Before vs After

**Synchronous (Before):**
- Simple, linear code flow
- One thread blocks waiting for I/O
- Ping timing imprecise (checked between reads)
- Can't do multiple things at once

**Asynchronous (After):**
- Callback-based code flow
- One thread handles many operations
- Ping timing precise (timer-driven)
- Read + Ping + Process all concurrent

### Next Steps

1. Implement Phase 1 (infrastructure)
2. Test compilation
3. Implement Phase 2 (async_connect)
4. Test connection
5. Continue through phases...

Good luck! Remember: async programming has a learning curve, but once you understand the patterns, it becomes second nature! 🚀
