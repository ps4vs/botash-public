/**
 * @file position_tracker.hpp
 * @brief Position tracking state machine for arbitrage pairs
 *
 * Manages the lifecycle of buying YES and NO shares:
 * IDLE → FIRST_PENDING → FIRST_FILLED → SECOND_PENDING → BOTH_FILLED → IDLE
 */

#pragma once

#include "order_manager.hpp"
#include "arbitrage_strategy.hpp"
#include "trading_strategy.hpp"
#include "order_book.hpp"
#include <optional>
#include <string>

/**
 * @enum PositionState
 * @brief State machine states for arbitrage position
 */
enum class PositionState {
    IDLE,                 // No active arbitrage
    FIRST_ORDER_PENDING,  // First order submitted, awaiting fill
    FIRST_ORDER_FILLED,   // First order filled, second order pending
    BOTH_FILLED,          // Complete pair, ready for settlement
    ERROR                 // Something went wrong
};

/**
 * @struct ArbitragePosition
 * @brief Complete state of an arbitrage position
 */
struct ArbitragePosition {
    PositionState state;

    // Orders
    std::optional<Order> first_order;
    std::optional<Order> second_order;

    // Opportunity details
    std::string first_token_id;
    std::string second_token_id;
    double first_target_price;
    double second_target_price;

    // Economics
    double total_cost;
    double expected_revenue;   // Always $1.00 when both filled
    double realized_profit;

    // Timing
    uint64_t start_time_ms;
    uint64_t completion_time_ms;

    // Metadata
    std::string btc_direction_at_entry;

    // Strategy data for second order
    int ticks_below_ask_target;
    double btc_momentum_at_entry;

    // Momentum trading (sell instead of completing pair)
    double entry_price;           // Price we bought at
    double take_profit_price;     // Sell if bid >= this (entry + $0.04)
    double stop_loss_price;       // Sell if bid <= this (entry - $0.02)
    uint64_t position_entry_time_ms;  // When position was entered (for stop-loss delay)
    bool exit_order_placed;       // Guard flag to prevent duplicate exit orders

    ArbitragePosition()
        : state(PositionState::IDLE)
        , first_target_price(0.0)
        , second_target_price(0.0)
        , total_cost(0.0)
        , expected_revenue(1.00)
        , realized_profit(0.0)
        , start_time_ms(0)
        , completion_time_ms(0)
        , ticks_below_ask_target(0)
        , btc_momentum_at_entry(0.0)
        , entry_price(0.0)
        , take_profit_price(0.0)
        , stop_loss_price(0.0)
        , position_entry_time_ms(0)
        , exit_order_placed(false) {}
};

/**
 * @class PositionTracker
 * @brief Manages arbitrage position state machine
 *
 * Design:
 * - Tracks one arbitrage position at a time
 * - Validates market conditions before second order
 * - Calculates realized profit
 * - Auto-resets after completion
 *
 * Usage:
 *   PositionTracker tracker(order_manager);
 *   tracker.start_new_arbitrage(opportunity, yes_book, no_book);
 *   // Callbacks handle order fills and trigger second order
 */
class PositionTracker {
public:
    /**
     * @brief Construct position tracker
     * @param order_manager Reference to order manager
     * @param strategy Pointer to trading strategy
     */
    explicit PositionTracker(OrderManager& order_manager, TradingStrategy* strategy);

    /**
     * @brief Start new arbitrage position
     *
     * @param opp Detected arbitrage opportunity
     * @param yes_book Current YES order book (for validation)
     * @param no_book Current NO order book (for validation)
     */
    void start_new_arbitrage(
        const ArbitrageOpportunity& opp,
        const OrderBook& yes_book,
        const OrderBook& no_book
    );

    /**
     * @brief Handle first order fill notification
     * @param order Filled first order
     */
    void on_first_order_filled(const Order& order);

    /**
     * @brief Handle second order fill notification
     * @param order Filled second order
     */
    void on_second_order_filled(const Order& order);

    /**
     * @brief Handle order failure
     * @param order Failed order
     * @param reason Error reason
     */
    void on_order_failed(const Order& order, const std::string& reason);

    /**
     * @brief Check if new arbitrage can start
     * @return true if state is IDLE
     */
    bool can_start_new_arbitrage() const;

    /**
     * @brief Get current state
     * @return Current position state
     */
    PositionState get_state() const;

    /**
     * @brief Get first order ID (for duplicate detection)
     * @return First order ID or empty string if not set
     */
    std::string get_first_order_id() const;

    /**
     * @brief Reset position to IDLE
     */
    void reset();

    /**
     * @brief Print position summary
     */
    void print_position_summary() const;

    /**
     * @brief Check if exit conditions met (profit-taking or stop-loss)
     * Called on every order book update when holding position
     * @param yes_book Current YES order book
     * @param no_book Current NO order book
     */
    void check_exit_conditions(const OrderBook& yes_book, const OrderBook& no_book);

    /**
     * @brief Try to place second leg order (called periodically if needed)
     * Called from market thread with fresh order books
     * @param yes_book Current YES order book
     * @param no_book Current NO order book
     */
    void try_place_second_leg(const OrderBook& yes_book, const OrderBook& no_book);

private:
    OrderManager& order_manager_;         // Reference to order manager
    TradingStrategy* strategy_;           // Trading strategy reference
    ArbitragePosition current_position_;  // Current position state

    // Second leg retry state
    bool awaiting_second_leg_placement_;  // Flag: waiting to place second leg

    // Note: Risk management removed - now using momentum-based exit strategy

    /**
     * @brief Place exit order (sell position)
     * @param book Order book for the position
     * @param reason Exit reason (for logging)
     */
    void place_exit_order(const OrderBook& book, const std::string& reason);

    /**
     * @brief Get current Unix timestamp in milliseconds
     * @return Timestamp in milliseconds since epoch
     */
    static uint64_t current_timestamp_ms();
};
