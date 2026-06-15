/**
 * @file websocket_client.hpp
 * @brief WebSocket client for real-time market data streaming
 *
 * This class handles WebSocket connections to Polymarket's real-time
 * order book feed. It uses Boost.Beast for WebSocket protocol and
 * Boost.Asio for async I/O (starting with synchronous for simplicity).
 *
 * Key concepts:
 * - WebSocket: Persistent two-way connection for real-time data
 * - SSL/TLS: Secure WebSocket (WSS) for encrypted communication
 * - Order Book: Real-time bid/ask updates from the exchange
 */
#pragma once
#include <string>
#include <functional>  // For std::function (callbacks)
#include <atomic>      // For std::atomic<bool> (shutdown flag)
#include <boost/asio.hpp>
#include <boost/beast/core.hpp>
#include <boost/beast/websocket.hpp>
#include <boost/beast/ssl.hpp>
#include <nlohmann/json.hpp>

/**
 * @class WebSocketClient
 * @brief Manages WebSocket connection to Polymarket for real-time data
 *
 * This class encapsulates all WebSocket functionality:
 * - Connecting to WSS endpoint
 * - Subscribing to market channels
 * - Reading real-time messages
 * - Clean shutdown
 *
 * Design Pattern: RAII (connection managed by constructor/destructor)
 */
class WebSocketClient {
public:
    /**
     * @brief Constructor - Initialize WebSocket client
     *
     * @param host Hostname (e.g., "ws-subscriptions-clob.polymarket.com")
     * @param port Port number (e.g., "443" for WSS)
     * @param path Endpoint path (e.g., "/ws/market")
     *
     * Note: Constructor doesn't connect! Call connect() explicitly.
     * Why? Allows you to construct object, then connect when ready.
     */
    WebSocketClient(boost::asio::io_context& ioc,
                    const std::string& host,
                    const std::string& port,
                    const std::string& path);

    /**
     * @brief Destructor - Clean up connection
     *
     * RAII principle: Automatically close connection when object destroyed.
     */
    ~WebSocketClient();

    // Prevent copying (WebSocket connections shouldn't be copied)
    WebSocketClient(const WebSocketClient&) = delete;
    WebSocketClient& operator=(const WebSocketClient&) = delete;

    /**
     * @brief Asynchronously connect to WebSocket server
     *
     * Performs 4-step connection sequence:
     * 1. DNS resolution
     * 2. TCP connect
     * 3. SSL handshake
     * 4. WebSocket handshake
     *
     * @param handler Callback invoked on completion: void(boost::system::error_code)
     */
    void async_connect(std::function<void(boost::system::error_code)> handler);

    /**
     * @brief Asynchronously subscribe to market feeds
     *
     * @param sub_msg JSON array message for subscription
     * @param handler Callback invoked on completion: void(boost::system::error_code)
     */
    void async_subscribe(
        const nlohmann::json& sub_msg,
        std::function<void(boost::system::error_code)> handler
    );

    /**
     * @brief Set callback for incoming messages
     *
     * @param handler Callback invoked for each message: void(const std::string& msg)
     */
    void set_message_handler(std::function<void(const std::string&)> handler);

    /**
     * @brief Set callback for errors
     *
     * @param handler Callback invoked on error: void(const std::string& error)
     */
    void set_error_handler(std::function<void(const std::string&)> handler);

    /**
     * @brief Start continuous async read loop
     *
     * Messages will be delivered via message_handler callback
     */
    void start_read_loop();

    /**
     * @brief Start periodic ping timer (30 second intervals)
     */
    void start_ping_timer();

    /**
     * @brief Stop periodic ping timer
     */
    void stop_ping_timer();

    /**
     * @brief Run the io_context event loop (blocks until stop() called)
     */
    void run();

    /**
     * @brief Stop the io_context event loop and close connection
     */
    void stop();

private:
    // Helper methods for async operations
    void do_read();          // Internal read loop handler
    void schedule_ping();    // Internal ping scheduling
    // Connection parameters
    std::string host_;    // Hostname (e.g., "ws-subscriptions-clob.polymarket.com")
    std::string port_;    // Port (e.g., "443")
    std::string path_;    // Path (e.g., "/ws/market")

    // Boost.Asio components
    boost::asio::io_context& ioc_;          // Event loop (for async I/O) - reference to shared io_context
    boost::asio::ssl::context ssl_ctx_;     // SSL context (for WSS)
    boost::asio::ip::tcp::resolver resolver_; // DNS resolver
    // WebSocket stream (layered: WebSocket -> SSL -> TCP)
    boost::beast::websocket::stream<
        boost::beast::ssl_stream<
            boost::asio::ip::tcp::socket
        >
    > ws_;
    boost::asio::steady_timer ping_timer_;  // Timer for periodic pings
    boost::asio::strand<boost::asio::io_context::executor_type> strand_; // Strand for thread-safe callbacks

    // Buffer for reading messages
    boost::beast::flat_buffer buffer_;

    // State management for async operations
    bool connected_ = false;                // Connection state
    bool reading_ = false;                   // Currently in async_read?
    std::atomic<bool> shutdown_{false};      // Shutdown requested?
    std::atomic<bool> closing_{false};       // Close in progress?

    // User callbacks
    std::function<void(const std::string&)> message_handler_;  // Message callback
    std::function<void(const std::string&)> error_handler_;    // Error callback

    /**
     * Why this architecture?
     *
     * WebSocket over SSL over TCP (layered protocol stack):
     *
     * [Application]  "Subscribe to market"
     *      ↓
     * [WebSocket]    Frames: text/binary/ping/pong/close
     *      ↓
     * [SSL/TLS]      Encryption: RSA/AES
     *      ↓
     * [TCP]          Reliable byte stream
     *      ↓
     * [IP]           Packets across internet
     *
     * Boost.Beast models this with nested streams:
     * - websocket::stream wraps ssl_stream
     * - ssl_stream wraps tcp::socket
     *
     * Access layers:
     * - ws_: WebSocket operations (read/write frames)
     * - ws_.next_layer(): SSL operations (handshake)
     * - ws_.next_layer().next_layer(): TCP operations (connect)
     */
};

/**
 * Design Notes for Your Learning:
 *
 * 1. Why separate connect() from constructor?
 *    - Constructor should be fast, not block on network I/O
 *    - Gives you control over when connection happens
 *    - Allows error handling at call site
 *
 * 2. Why delete copy constructor?
 *    - WebSocket connection is a unique resource
 *    - Can't have two objects managing same connection
 *    - Like std::unique_ptr (move-only semantics)
 *
 * 3. Why synchronous (blocking) I/O first?
 *    - Easier to understand (linear code flow)
 *    - Easier to debug (step through with debugger)
 *    - Later: Rewrite with async for performance
 *
 * 4. Why boost::beast::flat_buffer?
 *    - Optimized for network I/O (contiguous memory)
 *    - Automatically grows as needed
 *    - Must consume after reading (or it accumulates!)
 *
 * 5. SSL/TLS for WebSocket?
 *    - Polymarket requires WSS (secure WebSocket)
 *    - Prevents man-in-the-middle attacks
 *    - Same encryption as HTTPS
 */
