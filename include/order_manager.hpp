/**
 * @file order_manager.hpp
 * @brief Order placement and lifecycle management for Polymarket
 *
 * Handles:
 * - Order signing via rs-clob-client (Rust FFI)
 * - HTTP submission to Polymarket CLOB API
 * - Order status tracking
 * - Fill notifications from user WebSocket
 */

#pragma once

#include "polymarket_ffi.h"
#include "http_client.hpp"
#include "config.hpp"
#include "clob_client.hpp"
#include <nlohmann/json.hpp>
#include <string>
#include <map>
#include <functional>
#include <boost/asio/steady_timer.hpp>
#include <chrono>
#include <memory>

/**
 * @struct SignedOrder
 * @brief Complete signed order ready for submission to Polymarket
 */
struct SignedOrder {
    std::string signature;        // EIP-712 signature (0x...)
    std::string order_hash;       // Order hash for tracking
    std::string salt;             // Random salt
    std::string maker;            // Maker address
    std::string signer;           // Signer address
    std::string taker;            // Taker address (usually 0x0...)
    std::string token_id;         // Token being traded
    std::string maker_amount;     // Amount maker provides
    std::string taker_amount;     // Amount taker provides
    std::string side;             // BUY or SELL
    std::string fee_rate_bps;     // Fee in basis points
    std::string nonce;            // Nonce for uniqueness
    std::string expiration;       // Expiration timestamp
    int signature_type;           // Signature type (0=EOA, 1=POLY_PROXY, 2=POLY_GNOSIS_SAFE)

    SignedOrder() : signature_type(0) {}
};

/**
 * @enum OrderSide
 * @brief Order side (buy or sell)
 */
enum class OrderSide {
    BUY,
    SELL
};

/**
 * @enum OrderStatus
 * @brief Order lifecycle status
 */
enum class OrderStatus {
    PENDING,     // Submitted to API, not yet confirmed
    LIVE,        // Active on order book
    MATCHED,     // Fully filled
    PARTIAL,     // Partially filled
    CANCELLED,   // Cancelled
    FAILED       // Rejected by exchange
};

/**
 * @struct Order
 * @brief Represents a trading order
 */
struct Order {
    std::string order_id;        // Generated order ID
    std::string token_id;        // Token being traded
    OrderSide side;              // BUY or SELL
    double price;                // Limit price
    double size;                 // Quantity (shares)
    OrderStatus status;          // Current status
    uint64_t submit_time_ms;     // Submission timestamp
    double filled_size;          // Amount filled

    SignedOrder signed_data;     // Full signed order data from Python

    // New fields for proper Polymarket event handling
    double original_size;              // Size from order event (validation)
    std::vector<std::string> trade_ids; // Associated trade IDs
    bool is_maker;                      // true if maker, false if taker
    std::string last_trade_status;      // "MATCHED", "MINED", "CONFIRMED", "FAILED"

    Order()
        : side(OrderSide::BUY)
        , price(0.0)
        , size(0.0)
        , status(OrderStatus::PENDING)
        , submit_time_ms(0)
        , filled_size(0.0)
        , original_size(0.0)
        , is_maker(false)
        , last_trade_status("") {}
};

/**
 * @class OrderManager
 * @brief Manages order lifecycle from creation to fills
 *
 * Design:
 * - Signs orders directly via rs-clob-client Rust FFI
 * - Submits orders via ClobClient (Rust FFI)
 * - Tracks pending orders
 * - Processes fill notifications from WebSocket
 *
 * Usage:
 *   OrderManager mgr(http_client, config);
 *   mgr.set_fill_callback([](const Order& order) {
 *       std::cout << "Filled: " << order.order_id << std::endl;
 *   });
 */
class OrderManager {
public:
    /**
     * @brief Construct order manager
     * @param ioc IO context for async operations and timers
     * @param http_client HTTP client for API requests
     * @param config Configuration with API keys
     */
    OrderManager(boost::asio::io_context& ioc, HttpClient& http_client, const Config& config);

    /**
     * @brief Place limit order asynchronously
     *
     * Process:
     * 1. Sign order via rs-clob-client (Rust FFI)
     * 2. Submit to Polymarket API via ClobClient
     * 3. Parse response and track order
     * 4. Invoke callbacks
     *
     * @param token_id Token to trade
     * @param side BUY or SELL
     * @param price Limit price
     * @param size Order size
     * @param order_type Order type: "GTC" (default), "FOK", "FAK", "GTD"
     * @param on_submit_success Callback on successful submission
     * @param on_submit_error Callback on submission failure
     */
    void place_limit_order_async(
        const std::string& token_id,
        OrderSide side,
        double price,
        double size,
        const std::string& order_type,
        std::function<void(const Order&)> on_submit_success,
        std::function<void(const std::string&)> on_submit_error
    );

    /**
     * @brief Place market order asynchronously (FOK at best_ask + $0.01)
     *
     * IMPORTANT: This strategy only BUYS (never sells).
     * Market orders use FOK (Fill-Or-Kill) at best_ask + $0.01 for safety.
     *
     * @param token_id Token to trade
     * @param side BUY only (SELL will error)
     * @param size Order size
     * @param order_book Current order book for safe pricing
     * @param on_submit_success Callback on successful submission
     * @param on_submit_error Callback on submission failure
     */
    void place_market_order_async(
        const std::string& token_id,
        OrderSide side,
        double size,
        const class OrderBook& order_book,
        std::function<void(const Order&)> on_submit_success,
        std::function<void(const std::string&)> on_submit_error
    );

    /**
     * @brief Cancel order asynchronously
     *
     * @param order_id Order ID to cancel
     * @param on_success Callback on successful cancellation
     * @param on_error Callback on cancellation failure
     */
    void cancel_order_async(
        const std::string& order_id,
        std::function<void()> on_success,
        std::function<void(const std::string&)> on_error
    );

    /**
     * @brief Process order update from user WebSocket
     *
     * Handles: order_placed, fill, order_status events
     *
     * @param user_message JSON message from user WebSocket channel
     */
    void on_order_update(const nlohmann::json& user_message);

    /**
     * @brief Set callback for order fills
     * @param callback Function called when order is filled
     */
    void set_fill_callback(std::function<void(const Order&)> callback);

    /**
     * @brief Set callback for order errors
     * @param callback Function called on order error
     */
    void set_error_callback(std::function<void(const Order&, std::string)> callback);

    /**
     * @brief Check if order exists
     * @param order_id Order ID to check
     * @return true if order is being tracked
     */
    bool has_pending_order(const std::string& order_id) const;

    /**
     * @brief Get order by ID
     * @param order_id Order ID
     * @return Order struct
     * @throws std::runtime_error if order not found
     */
    Order get_order(const std::string& order_id) const;

    /**
     * @brief Get io_context for timer usage
     * @return Reference to the io_context
     */
    boost::asio::io_context& get_io_context() { return ioc_; }

private:
    /**
     * @struct PendingOrderCallbacks
     * @brief Tracks callbacks waiting for PLACEMENT confirmation
     */
    struct PendingOrderCallbacks {
        std::function<void(const Order&)> on_success;
        std::function<void(const std::string&)> on_error;
        uint64_t submit_time_ms;
        bool http_completed;
        bool http_error;
        std::string http_error_msg;
    };

    [[maybe_unused]] boost::asio::io_context& ioc_;  // Reference to io_context for timers
    HttpClient& http_client_;       // Reference to HTTP client
    const Config& config_;           // Reference to config (for API authentication and signing)
    std::unique_ptr<ClobClient> clob_client_;  // CLOB client for order submission

    // Order tracking
    std::map<std::string, Order> pending_orders_;  // order_id -> Order
    std::map<std::string, PendingOrderCallbacks> pending_callbacks_;  // order_id -> callbacks

    // Timeout mechanism
    boost::asio::steady_timer placement_timeout_timer_;
    std::chrono::seconds placement_timeout_{90};  // 90 second timeout (allow for WebSocket delays)

    // Callbacks
    std::function<void(const Order&)> fill_callback_;
    std::function<void(const Order&, std::string)> error_callback_;

    /**
     * @brief Submit signed order to Polymarket API (async)
     * @param order Order to submit
     * @param order_type Order type: "GTC", "FOK", "FAK", or "GTD"
     * @param on_success Success callback (invoked when PLACEMENT arrives)
     * @param on_error Error callback
     */
    void submit_order_http_async(
        const Order& order,
        const std::string& order_type,
        std::function<void(const Order&)> on_success,
        std::function<void(const std::string&)> on_error
    );

    /**
     * @brief Handle HTTP response from async order submission
     * @param order_id Order ID
     * @param ec Error code from HTTP request
     * @param response Response body
     */
    void handle_http_response(
        const std::string& order_id,
        boost::system::error_code ec,
        const std::string& response
    );

    /**
     * @brief Mark order as failed and invoke error callback
     * @param order_id Order ID
     * @param error Error message
     */
    void mark_order_failed(
        const std::string& order_id,
        const std::string& error
    );

    /**
     * @brief Start timeout timer for PLACEMENT confirmation
     * @param order_id Order ID to track
     */
    void start_placement_timeout(const std::string& order_id);

    /**
     * @brief Handle PLACEMENT timeout (no confirmation received)
     * @param order_id Order ID that timed out
     */
    void handle_placement_timeout(const std::string& order_id);

    /**
     * @brief Generate Polymarket authentication headers (for cancel_order_async)
     * @param method HTTP method ("POST", "DELETE", etc.)
     * @param path Request path (e.g., "/order")
     * @param body Request body (JSON string)
     * @return Map of authentication headers
     */
    std::map<std::string, std::string> generate_auth_headers(
        const std::string& method,
        const std::string& path,
        const std::string& body
    );

    /**
     * @brief Handle trade event from user WebSocket
     * @param msg JSON trade message with event_type="trade"
     */
    void handle_trade_event(const nlohmann::json& msg);

    /**
     * @brief Handle order event from user WebSocket
     * @param msg JSON order message with event_type="order"
     */
    void handle_order_event(const nlohmann::json& msg);

    /**
     * @brief Get current Unix timestamp in milliseconds
     * @return Timestamp in milliseconds since epoch
     */
    static uint64_t current_timestamp_ms();
};
