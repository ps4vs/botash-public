#pragma once

#include "order_manager.hpp"
#include "order_book.hpp"
#include <map>
#include <functional>
#include <mutex>

namespace backtest {

/**
 * MockOrderManager - Simulates order execution for backtesting and paper trading
 *
 * Implements the same interface as OrderManager but simulates fills based on
 * order book state instead of placing real orders.
 */
class MockOrderManager {
public:
    struct Config {
        bool use_realistic_fills = true;    // Walk the book for market orders
        double slippage_bps = 0.0;          // Additional slippage (basis points)
        uint64_t fill_delay_ms = 50;        // Simulated network latency
        bool allow_partial_fills = true;    // Allow fills when insufficient liquidity
    };

    explicit MockOrderManager(const Config& config);

    /**
     * Place a limit order (same interface as OrderManager)
     */
    void place_limit_order_async(
        const std::string& token_id,
        OrderSide side,
        double price,
        double size,
        const std::string& order_type,
        std::function<void(const Order&)> on_submit,
        std::function<void(const std::string&)> on_error);

    /**
     * Place a market order (same interface as OrderManager)
     */
    void place_market_order_async(
        const std::string& token_id,
        OrderSide side,
        double size,
        const OrderBook& order_book,
        std::function<void(const Order&)> on_submit,
        std::function<void(const std::string&)> on_error);

    /**
     * Set callbacks for fills and errors
     */
    void set_fill_callback(std::function<void(const Order&)> cb);
    void set_error_callback(std::function<void(const Order&, const std::string&)> cb);

    /**
     * Update order book state (call before processing orders)
     */
    void update_order_books(const OrderBook& yes_book, const OrderBook& no_book);

    /**
     * Process pending orders (simulate fills based on current time)
     * @param current_time_ms Current simulation time
     */
    void process_pending_orders(uint64_t current_time_ms);

    /**
     * Get statistics
     */
    size_t get_total_orders() const { return order_counter_; }
    size_t get_filled_orders() const { return filled_counter_; }
    size_t get_partial_fills() const { return partial_fills_counter_; }

private:
    Config config_;
    OrderBook yes_book_;
    OrderBook no_book_;

    std::map<std::string, Order> pending_orders_;
    std::mutex mutex_;

    std::function<void(const Order&)> fill_callback_;
    std::function<void(const Order&, const std::string&)> error_callback_;

    size_t order_counter_;
    size_t filled_counter_;
    size_t partial_fills_counter_;

    std::string generate_order_id();

    // Fill simulation
    bool simulate_market_fill(Order& order, const OrderBook& book);
    bool simulate_limit_fill(Order& order, const OrderBook& book);
    double calculate_average_fill_price(double size, const OrderBook& book, OrderSide side);
    double apply_slippage(double price, OrderSide side);
};

} // namespace backtest
