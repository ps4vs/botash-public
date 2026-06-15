/**
 * @file btc_price_tracker.hpp
 * @brief BTC price tracking with momentum-based direction calculation
 *
 * Connects to Binance WebSocket API for real-time BTC/USDT price updates.
 * Calculates price momentum to determine trading direction (UP/DOWN/NEUTRAL).
 */

#pragma once

#include <boost/beast/core.hpp>
#include <boost/beast/ssl.hpp>
#include <boost/beast/websocket.hpp>
#include <boost/beast/websocket/ssl.hpp>
#include <boost/asio/strand.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <nlohmann/json.hpp>
#include <atomic>
#include <chrono>
#include <deque>
#include <functional>
#include <memory>
#include <string>

/**
 * @enum BtcDirection
 * @brief BTC price direction based on 1-minute momentum
 */
enum class BtcDirection {
    UP,      // Price increasing (>+0.05% over 1 minute)
    DOWN,    // Price decreasing (<-0.05% over 1 minute)
    NEUTRAL  // No clear trend
};

/**
 * @struct BtcPriceData
 * @brief Snapshot of current BTC price data
 */
struct BtcPriceData {
    double current_price;
    double price_change_1m;   // % change over last 1 minute
    double price_change_24h;  // % change over last 24 hours
    BtcDirection direction;
    uint64_t timestamp_ms;

    BtcPriceData()
        : current_price(0.0)
        , price_change_1m(0.0)
        , price_change_24h(0.0)
        , direction(BtcDirection::NEUTRAL)
        , timestamp_ms(0) {}
};

/**
 * @class BtcPriceTracker
 * @brief Real-time BTC price tracking with direction calculation
 *
 * Design:
 * - WebSocket connection to Binance (wss://stream.binance.com:9443)
 * - Price history tracking (last 300 samples = ~5 minutes at 1 update/sec)
 * - 1-minute momentum calculation for direction
 * - Thread-safe atomic access for current price and direction
 * - Callback support for price updates
 *
 * Usage:
 *   BtcPriceTracker tracker(io_context);
 *   tracker.async_connect([](boost::system::error_code ec) {
 *       if (!ec) std::cout << "Connected!\n";
 *   });
 *   io_context.run();
 */
class BtcPriceTracker {
public:
    /**
     * @brief Construct BTC price tracker
     * @param ioc Reference to io_context for async operations
     */
    explicit BtcPriceTracker(boost::asio::io_context& ioc);

    /**
     * @brief Asynchronously connect to Binance WebSocket
     * @param handler Callback on connection complete: void(boost::system::error_code)
     */
    void async_connect(std::function<void(boost::system::error_code)> handler);

    /**
     * @brief Set callback for price updates
     * @param callback Function called on each price update: void(const BtcPriceData&)
     */
    void set_update_callback(std::function<void(const BtcPriceData&)> callback);

    /**
     * @brief Get current BTC direction (thread-safe)
     * @return Current direction (UP/DOWN/NEUTRAL)
     */
    BtcDirection get_current_direction() const;

    /**
     * @brief Get current BTC price (thread-safe)
     * @return Current price in USDT
     */
    double get_current_price() const;

    /**
     * @brief Get 1-minute price change percentage (thread-safe)
     * @return Price change % over last minute
     */
    double get_price_change_1m() const;

    /**
     * @brief Get full price data snapshot (thread-safe)
     * @return Current BTC price data
     */
    BtcPriceData get_price_data() const;

    /**
     * @brief Close WebSocket connection
     */
    void close();

private:
    // Configuration constants
    static constexpr size_t MAX_HISTORY_SIZE = 300;  // 5 minutes at 1/sec
    static constexpr double UP_THRESHOLD = 0.05;     // 0.05% increase = UP
    static constexpr double DOWN_THRESHOLD = -0.05;  // 0.05% decrease = DOWN
    static constexpr int DIRECTION_WINDOW_SECONDS = 60;  // 1 minute window

    // Boost.Asio/Beast components
    boost::asio::ssl::context ssl_ctx_;
    boost::asio::ip::tcp::resolver resolver_;
    boost::beast::websocket::stream<
        boost::beast::ssl_stream<boost::beast::tcp_stream>
    > ws_;
    boost::beast::flat_buffer buffer_;

    // Connection details
    std::string host_;
    std::function<void(boost::system::error_code)> connect_handler_;

    // Price tracking (not thread-safe - only accessed in async handlers)
    std::deque<std::pair<uint64_t, double>> price_history_;  // (timestamp_ms, price)
    double last_price_24h_change_ = 0.0;

    // Thread-safe atomic state
    std::atomic<double> current_price_{0.0};
    std::atomic<double> current_price_change_1m_{0.0};
    std::atomic<BtcDirection> current_direction_{BtcDirection::NEUTRAL};

    // Callback
    std::function<void(const BtcPriceData&)> update_callback_;

    // Connection state
    std::atomic<bool> is_connected_{false};
    std::atomic<uint64_t> message_count_{0};

    // === Async WebSocket Connection Flow ===

    void on_resolve(boost::beast::error_code ec,
                    boost::asio::ip::tcp::resolver::results_type results);

    void on_connect(boost::beast::error_code ec,
                    boost::asio::ip::tcp::resolver::results_type::endpoint_type ep);

    void on_ssl_handshake(boost::beast::error_code ec);

    void on_websocket_handshake(boost::beast::error_code ec);

    void do_read();

    void on_read(boost::beast::error_code ec, std::size_t bytes_transferred);

    // === Price Processing ===

    /**
     * @brief Process incoming Binance ticker message
     * @param msg JSON message from WebSocket
     */
    void process_price_update(const nlohmann::json& msg);

    /**
     * @brief Add price sample to history and trim old data
     * @param timestamp_ms Unix timestamp in milliseconds
     * @param price BTC price in USDT
     */
    void add_price_sample(uint64_t timestamp_ms, double price);

    /**
     * @brief Calculate price change over specified window
     * @param window_seconds Time window in seconds (e.g., 60 for 1 minute)
     * @return Price change percentage (positive = increase)
     */
    double calculate_price_change(int window_seconds) const;

    /**
     * @brief Update direction based on 1-minute momentum
     */
    void update_direction();

    /**
     * @brief Get current Unix timestamp in milliseconds
     * @return Timestamp in milliseconds since epoch
     */
    static uint64_t current_timestamp_ms();
};
