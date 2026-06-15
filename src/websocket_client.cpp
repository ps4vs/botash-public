/**
 * @file websocket_client.cpp
 * @brief Implementation of WebSocket client for real-time market data
 *
 * YOUR TASK: Fill in the TODO sections to implement WebSocket functionality.
 *
 * Remember:
 * - Read the tutorial first (TUTORIAL_WEBSOCKET_ORDERBOOK.md)
 * - Understand what each method should do before coding
 * - Test incrementally (build after each TODO)
 * - Ask questions if stuck!
 */

#include "websocket_client.hpp"
#include "logger.hpp"
#include <iostream>

/**
 * Constructor - Initialize all components
 *
 * This sets up the SSL context and initializes all Boost.Asio components.
 * Notice we initialize ws_ with the SSL context - this creates the layered stream.
 */
WebSocketClient::WebSocketClient(boost::asio::io_context& ioc,
                                 const std::string& host,
                                 const std::string& port,
                                 const std::string& path)
    : host_(host)
    , port_(port)
    , path_(path)
    , ioc_(ioc)
    , ssl_ctx_(boost::asio::ssl::context::tlsv12_client)
    , resolver_(ioc_)
    , ws_(ioc_, ssl_ctx_)
    , ping_timer_(ioc_)
    , strand_(ioc_.get_executor())
{
    // Set up SSL context for HTTPS/WSS
    // This tells OpenSSL to verify the server's certificate
    ssl_ctx_.set_default_verify_paths();
    ssl_ctx_.set_verify_mode(boost::asio::ssl::verify_peer);

    LOG_WS_INFO("[WebSocketClient] Initialized for {}:{}{}", host_, port_, path_);
}

/**
 * Destructor - Clean up
 *
 * RAII: Automatically close connection when object is destroyed.
 * Note: We don't call async operations here because the io_context
 * might already be destroyed. Use stop() for graceful shutdown.
 */
WebSocketClient::~WebSocketClient() {
    shutdown_ = true;  // Signal shutdown
    // Let the WebSocket stream destructor handle cleanup
    LOG_WS_INFO("[WebSocketClient] Destructor called");
}

/**
 * Set handler for incoming messages
 */
void WebSocketClient::set_message_handler(
    std::function<void(const std::string&)> handler
) {
    message_handler_ = std::move(handler); // Move to avoid copy
    LOG_WS_INFO("[WebSocketClient] Message handler registered");
}

/**
 * Set handler for errors
 */
void WebSocketClient::set_error_handler(
    std::function<void(const std::string&)> handler
) {
    error_handler_ = std::move(handler); // Move to avoid copy
    LOG_WS_INFO("[WebSocketClient] Error handler registered");
}

void WebSocketClient::async_connect(
    std::function<void(boost::system::error_code)> handler
) {
    LOG_WS_INFO("[AsyncConnect] Starting...");
    // Step 1: DNS Resolution
    resolver_.async_resolve(
        host_, port_,
        boost::asio::bind_executor(strand_,
            [this, handler](boost::system::error_code ec, auto results) {
                if (ec) {
                    LOG_WS_ERROR("[AsyncConnect] DNS failed: {}", ec.message());
                    return handler(ec);
                }
                LOG_WS_INFO("[AsyncConnect] DNS resolved");

                // Step 2: TCP Connect
                boost::asio::async_connect(
                    ws_.next_layer().next_layer(),
                    results,
                    boost::asio::bind_executor(strand_,
                        [this, handler](boost::system::error_code ec, auto) {
                            if (ec) {
                                LOG_WS_ERROR("[AsyncConnect] TCP failed: {}", ec.message());
                                return handler(ec);
                            }

                            LOG_WS_INFO("[AsyncConnect] TCP connected");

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
                                            LOG_WS_ERROR("[AsyncConnect] SSL failed: {}", ec.message());
                                            return handler(ec);
                                        }
                                        LOG_WS_INFO("[AsyncConnect] SSL handshake complete");

                                        // Step 4: WebSocket Handshake
                                        ws_.async_handshake(
                                            host_, path_,
                                            boost::asio::bind_executor(strand_,
                                                [this, handler](boost::system::error_code ec) {
                                                    if (!ec) {
                                                        LOG_WS_INFO("[AsyncConnect] ✅ Connected!");
                                                        connected_ = true;
                                                    } else {
                                                        LOG_WS_ERROR("[AsyncConnect] WS failed: {}", ec.message());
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

void WebSocketClient::async_subscribe(
    const nlohmann::json& sub_msg,
    std::function<void(boost::system::error_code)> handler
) {

    std::string msg_str = sub_msg.dump();
    LOG_WS_INFO("[WebSocketClient] Sending: {} for subscription", msg_str);

    // Async write with completion handler
    ws_.async_write(
        boost::asio::buffer(msg_str),
        boost::asio::bind_executor(strand_,
            [handler](boost::system::error_code ec, std::size_t bytes_written) {
                if (ec) {
                    LOG_WS_ERROR("[Subscribe] Write failed: {}", ec.message());
                } else {
                    LOG_WS_INFO("[Subscribe] ✅ Sent {} bytes", bytes_written);
                }
                handler(ec);
            }
        )
    );
}

void WebSocketClient::start_read_loop() {
    if (!connected_) {
        LOG_WS_ERROR("[ReadLoop] Not connected!");
        return;
    }
    LOG_WS_INFO("[ReadLoop] Starting...");
    do_read();
}

void WebSocketClient::do_read() {
    if (!connected_ || shutdown_) {
        LOG_WS_INFO("[ReadLoop] Stopping (shutdown or disconnected)");
        return;
    }

    if (reading_) {
        LOG_WS_ERROR("[ReadLoop] ERROR: Already reading!");
        return;
    }

    reading_ = true; // Mark as reading

    ws_.async_read(
        buffer_,
        boost::asio::bind_executor(strand_,
            [this](boost::system::error_code ec, std::size_t) {
                // Timestamp: Message arrived from network
                // auto msg_arrived_time = std::chrono::high_resolution_clock::now();

                reading_ = false; // Read complete

                // Handle errors
                if (ec) {
                    if (ec == boost::asio::error::operation_aborted) {
                        LOG_WS_INFO("[ReadLoop] Operation cancelled (shutdown)");
                        return; // Stop loop
                    }

                    if (ec == boost::beast::websocket::error::closed) {
                        LOG_WS_INFO("[ReadLoop] Connection closed by server");
                    } else {
                        LOG_WS_ERROR("[ReadLoop] Error: {}", ec.message());
                    }

                    // Notify user
                    if (error_handler_) {
                        error_handler_("Read error: " + ec.message());
                    }

                    connected_ = false;
                    return; // Stop loop
                }

                // Success! Process message
                std::string msg = boost::beast::buffers_to_string(buffer_.data());
                buffer_.consume(buffer_.size()); // Clear buffer

                // Timestamp: Buffer processing complete
                // auto buffer_processed_time = std::chrono::high_resolution_clock::now();

                // Call user's message handler
                if (message_handler_) {
                    try {
                        message_handler_(msg);
                    } catch (const std::exception& e) {
                        LOG_WS_ERROR("[ReadLoop] Handler threw exception: {}", e.what());
                    }
                }

                // Timestamp: User handler complete
                // auto handler_complete_time = std::chrono::high_resolution_clock::now();

                // Calculate latencies
                // auto buffer_latency_us = std::chrono::duration_cast<std::chrono::microseconds>(
                //     buffer_processed_time - msg_arrived_time).count();
                // auto handler_latency_us = std::chrono::duration_cast<std::chrono::microseconds>(
                //     handler_complete_time - buffer_processed_time).count();
                // auto total_latency_us = std::chrono::duration_cast<std::chrono::microseconds>(
                //     handler_complete_time - msg_arrived_time).count();

                // Log latency stats
                // std::cout << "[LATENCY] " << bytes_transferred << " bytes | "
                //           << "Buffer: " << buffer_latency_us << "μs | "
                //           << "Handler: " << handler_latency_us << "μs | "
                //           << "Total: " << total_latency_us << "μs ("
                //           << (total_latency_us / 1000.0) << "ms)" << std::endl;

                // Continue the loop!
                // Self-perpetuating
                do_read();
            }
        )
    );
}

void WebSocketClient::start_ping_timer() {
    LOG_WS_INFO("[PingTimer] Starting (30 intervals)");
    schedule_ping();
}

void WebSocketClient::schedule_ping() {
    if (!connected_ || shutdown_) {
        return;
    }

    // Set timer for 30 seconds from now
    ping_timer_.expires_after(std::chrono::seconds(10));

    // Wait for timer
    ping_timer_.async_wait(
        boost::asio::bind_executor(strand_,
            [this](boost::system::error_code ec) {
                if (ec == boost::asio::error::operation_aborted) {
                    LOG_WS_INFO("[PingTimer] Cancelled");
                    return; // Timer was stopped
                }

                if (ec) {
                    LOG_WS_ERROR("[PingTimer] Error: {}", ec.message());
                    return;
                }

                if (!connected_ || shutdown_) {
                    return;
                }

                // Send ping
                LOG_WS_INFO("[PING] Sending...");

                ws_.async_ping(
                    {}, // Empty_payload
                    boost::asio::bind_executor( strand_,
                        [this](boost::system::error_code ec) {
                            if (!ec) {
                                LOG_WS_INFO("[PING] ✓ Acknowledged");
                            } else {
                                LOG_WS_ERROR("[PING] ✗ Failed: {}", ec.message());
                            }

                            // Reschedule for next ping
                            schedule_ping();
                        }
                    )
                );
            }
        )
    );
}

void WebSocketClient::stop_ping_timer() {
    LOG_WS_INFO("[PingTimer] Stopping...");
    ping_timer_.cancel(); // Triggers callback with operation_aborted
}


void WebSocketClient::run() {
    LOG_WS_INFO("[EventLoop] Starting...");
    ioc_.run(); // Blocks here until stop() called or no more work
    LOG_WS_INFO("[EventLoop] Stopped");
}

void WebSocketClient::stop() {
    LOG_WS_INFO("[EventLoop] Stopping...");
    shutdown_ = true; // Signal all operations to stop

    stop_ping_timer(); // Cancel timer

    if (connected_ && !closing_) {
        closing_ = true; // Mark as closing to prevent duplicate close
        // Close WebSocket asynchronously
        ws_.async_close(
            boost::beast::websocket::close_code::normal,
            boost::asio::bind_executor(strand_,
                [](boost::system::error_code ec) {
                    if (ec) {
                        LOG_WS_ERROR("[Close] Error: {}", ec.message());
                    } else {
                        LOG_WS_INFO("[Close] Connection Closed");
                    }
                }
            )
        );
    }

    ioc_.stop(); // Stop event loop
}

/**
 * Learning Notes:
 *
 * 1. Why .next_layer() and .next_layer().next_layer()?
 *    - WebSocket stream wraps SSL stream wraps TCP socket
 *    - ws_ = WebSocket operations
 *    - ws_.next_layer() = SSL operations
 *    - ws_.next_layer().next_layer() = TCP operations
 *
 * 2. Why verify_peer for SSL?
 *    - Prevents man-in-the-middle attacks
 *    - Ensures you're talking to real Polymarket, not imposter
 *    - Checks server's SSL certificate
 *
 * 3. What's a WebSocket frame?
 *    - WebSocket messages are sent as "frames"
 *    - Text frame: JSON messages
 *    - Binary frame: Binary data
 *    - Control frames: ping, pong, close
 *
 * 4. Why is read() blocking?
 *    - For simplicity while learning
 *    - Later: Use async_read() for non-blocking
 *    - Blocking = waits until message arrives
 *
 * 5. Error handling strategy?
 *    - For now: Exceptions (throws on error)
 *    - Later: Error codes (boost::system::error_code)
 *    - Production: Robust reconnection logic
 */
