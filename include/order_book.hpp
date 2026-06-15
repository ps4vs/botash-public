/**
 * @file order_book.hpp
 * @brief Order book data structure for tracking real-time market prices
 *
 * Optimized for single-threaded, low-latency operation.
 * Handles Polymarket WebSocket market channel messages:
 * - "book" events (full snapshot)
 * - "price_change" events (delta updates)
 *
 * Performance targets:
 * - Snapshot: 30-50μs (rare, ~1x per subscription)
 * - Delta update: 2-5μs (common, ~10-100/sec)
 * - Query (best bid/ask): <0.1μs (O(1) map access)
 */

#pragma once

#include <map>
#include <string>
#include <deque>
#include <chrono>
#include <iostream>
#include <iomanip>
#include <nlohmann/json.hpp>

/**
 * @class OrderBook
 * @brief Single-asset order book with bid/ask levels
 *
 * Design:
 * - std::map for O(log n) updates, O(1) best price access
 * - Bids: Descending order (highest price first)
 * - Asks: Ascending order (lowest price first)
 * - No thread safety (single-threaded by design)
 */
class OrderBook {
public:
    /**
     * @brief Construct order book for a specific asset
     * @param asset_id Polymarket token ID (long hex string)
     */
    explicit OrderBook(const std::string& asset_id);

    // === Core Update Methods ===

    /**
     * @brief Apply full order book snapshot from "book" message
     *
     * Replaces entire order book state. Called on initial subscription
     * and periodically for synchronization.
     *
     * @param bids_json JSON array: [{"price": "0.52", "size": "100"}, ...]
     * @param asks_json JSON array: [{"price": "0.53", "size": "200"}, ...]
     * @param hash Integrity hash from Polymarket
     * @param timestamp Message timestamp (milliseconds since epoch)
     *
     * Performance: O(n log n) where n = number of levels (~20-50)
     */
    void apply_snapshot(
        const nlohmann::json& bids_json,
        const nlohmann::json& asks_json,
        const std::string& hash,
        uint64_t timestamp
    );

    /**
     * @brief Apply incremental price level update from "price_change" message
     *
     * CRITICAL: size parameter is the NEW TOTAL size at this price level,
     * NOT a delta! If size is 0.0, the price level is removed.
     *
     * @param price Price level to update
     * @param size New total size at this level (0.0 = delete)
     * @param side "BUY" or "SELL"
     * @param timestamp Update timestamp (milliseconds)
     *
     * Performance: O(log n) map insertion/deletion
     */
    void apply_delta(
        double price,
        double size,
        const std::string& side,
        uint64_t timestamp
    );

    // === Query Methods (const, no side effects) ===

    /**
     * @brief Get best bid price (highest buy order)
     * @return Best bid price, or 0.0 if order book empty
     * Performance: O(1)
     */
    inline double get_best_bid() const {
        return bids_.empty() ? 0.0 : bids_.begin()->first;
    }

    /**
     * @brief Get best ask price (lowest sell order)
     * @return Best ask price, or 0.0 if order book empty
     * Performance: O(1)
     */
    inline double get_best_ask() const {
        return asks_.empty() ? 0.0 : asks_.begin()->first;
    }

    /**
     * @brief Get mid-market price (average of best bid/ask)
     */
    inline double get_mid_price() const {
        if (!is_valid()) return 0.0;
        return (get_best_bid() + get_best_ask()) / 2.0;
    }

    /**
     * @brief Get bid-ask spread
     */
    inline double get_spread() const {
        if (!is_valid()) return 0.0;
        return get_best_ask() - get_best_bid();
    }

    /**
     * @brief Get spread in basis points (1 bp = 0.01%)
     */
    inline double get_spread_bps() const {
        double mid = get_mid_price();
        if (mid == 0.0) return 0.0;
        return (get_spread() / mid) * 10000.0;
    }

    /**
     * @brief Get total liquidity at best N price levels
     * @param num_levels Number of levels to aggregate (default 5)
     * @return {total_bid_liquidity, total_ask_liquidity}
     */
    std::pair<double, double> get_depth(int num_levels = 5) const;

    /**
     * @brief Check if order book is initialized and valid
     */
    inline bool is_valid() const {
        return !bids_.empty() && !asks_.empty();
    }

    /**
     * @brief Get number of price levels on each side
     * @return {num_bid_levels, num_ask_levels}
     */
    inline std::pair<size_t, size_t> get_level_count() const {
        return {bids_.size(), asks_.size()};
    }

    /**
     * @brief Get size at best bid
     */
    inline double get_best_bid_size() const {
        return bids_.empty() ? 0.0 : bids_.begin()->second;
    }

    /**
     * @brief Get size at best ask
     */
    inline double get_best_ask_size() const {
        return asks_.empty() ? 0.0 : asks_.begin()->second;
    }

    /**
     * @brief Get price momentum (% change over last N seconds)
     * @param window_seconds Lookback window (default 10)
     * @return Percentage change in best ask price
     */
    double get_price_momentum(int window_seconds = 10) const;

    /**
     * @brief Get price acceleration (change in momentum over time)
     * @param window_seconds Total lookback window (default 10)
     * @return Acceleration in %/s (positive = momentum building, negative = momentum fading)
     */
    double get_price_acceleration(int window_seconds = 10) const;

    /**
     * @brief Get simple moving average of best ask price
     * @param window_seconds Lookback window (default 10)
     * @return Average price over the window, or 0.0 if insufficient data
     */
    double get_moving_average(int window_seconds = 10) const;

    /**
     * @brief Get exponential moving average of best ask price
     * @param window_seconds Lookback window (default 10)
     * @return EMA value, or 0.0 if insufficient data
     */
    double get_ema(int window_seconds = 10) const;

    /**
     * @brief Get linear regression slope of price over time
     * @param window_seconds Lookback window (default 10)
     * @return Slope in price units per second (positive = uptrend)
     */
    double get_linear_regression_slope(int window_seconds = 10) const;

    /**
     * @brief Get price volatility (standard deviation) over window
     * @param window_seconds Lookback window (default 10)
     * @return Standard deviation of prices, or 0.0 if insufficient data
     */
    double get_price_std_dev(int window_seconds = 10) const;

    /**
     * @brief Get volume-weighted average price over window
     * @param window_seconds Lookback window (default 10)
     * @return VWAP, or 0.0 if insufficient data
     */
    double get_vwap(int window_seconds = 10) const;

    // === Metadata Accessors ===

    inline std::string get_asset_id() const { return asset_id_; }
    inline uint64_t get_last_update_time() const { return last_update_time_; }
    inline std::string get_hash() const { return hash_; }
    inline size_t get_update_count() const { return update_count_; }

    // === Debugging ===

    /**
     * @brief Print top N levels of the order book
     * @param n Number of levels to display per side
     */
    void print_top_n(int n = 5) const;

private:
    // === Data Structures ===

    /**
     * @brief Price and depth snapshot for VWAP calculation
     */
    struct PriceDepthSnapshot {
        uint64_t timestamp_ms;
        double best_ask;
        double best_ask_size;
    };
    // Metadata
    std::string asset_id_;       // Polymarket token ID
    std::string hash_;           // Integrity check hash
    uint64_t last_update_time_;  // Milliseconds since epoch
    size_t update_count_;        // Number of updates applied

    // Order book data
    // Bids: Descending order (std::greater) - best bid is begin()
    std::map<double, double, std::greater<double>> bids_;  // price -> size

    // Asks: Ascending order (std::less, default) - best ask is begin()
    std::map<double, double> asks_;  // price -> size

    // Price history for momentum calculation
    // Store (timestamp_ms, best_ask_price) pairs
    mutable std::deque<std::pair<uint64_t, double>> price_history_;

    // Price and depth history for VWAP calculation
    // Store (timestamp_ms, best_ask, best_ask_size) tuples
    mutable std::deque<PriceDepthSnapshot> price_depth_history_;

    static constexpr size_t MAX_PRICE_HISTORY = 120;  // 2 minutes of history

    // === Helper Methods ===

    /**
     * @brief Parse price string to double
     *
     * Polymarket sends prices as strings to preserve precision.
     * Uses std::strtod for fast conversion (no locale overhead).
     *
     * @param price_str String like "0.523456"
     * @return Parsed double value
     */
    static double parse_price(const std::string& price_str);
};