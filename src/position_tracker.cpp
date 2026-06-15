/**
 * @file position_tracker.cpp
 * @brief Implementation of position tracker
 */

#include "position_tracker.hpp"
#include "logger.hpp"
#include <iostream>
#include <iomanip>
#include <chrono>

PositionTracker::PositionTracker(OrderManager& order_manager, TradingStrategy* strategy)
    : order_manager_(order_manager)
    , strategy_(strategy)
    , awaiting_second_leg_placement_(false)
{
}

void PositionTracker::start_new_arbitrage(
    const ArbitrageOpportunity& opp,
    const OrderBook& yes_book,
    const OrderBook& no_book
) {
    if (!can_start_new_arbitrage()) {
        LOG_POSITION_ERROR("[POSITION] Cannot start arbitrage: position not IDLE");
        return;
    }

    LOG_POSITION_INFO("\n[POSITION] ========== STARTING ARBITRAGE ==========");
    LOG_POSITION_INFO("[POSITION] {}", opp.decision_reason);
    LOG_POSITION_INFO("[POSITION] Expected profit: ${:.4f}", opp.profit_per_share);

    // Initialize position
    current_position_.state = PositionState::FIRST_ORDER_PENDING;
    current_position_.start_time_ms = current_timestamp_ms();
    current_position_.btc_direction_at_entry = opp.decision_reason;
    current_position_.first_token_id = opp.first_token_id;
    current_position_.second_token_id = opp.second_token_id;
    current_position_.first_target_price = opp.first_price;
    current_position_.second_target_price = opp.second_price;
    current_position_.ticks_below_ask_target = opp.ticks_below_ask;
    current_position_.btc_momentum_at_entry = opp.stronger_momentum;

    // Get the order book for the first token (expensive side)
    const OrderBook& first_book = (opp.first_order_outcome == OutcomeType::YES)
        ? yes_book
        : no_book;

    // Submit first order as FOK market order
    LOG_POSITION_INFO("[POSITION] Submitting first order (FOK MARKET): {}",
                      (opp.first_order_outcome == OutcomeType::YES ? "YES" : "NO"));

    // Use strategy config for position size
    const auto& config = strategy_->get_config();

    order_manager_.place_market_order_async(
        opp.first_token_id,
        OrderSide::BUY,  // Always BUY (strategy never sells)
        config.position_size,  // Use config instead of hardcoded 5.0
        first_book,  // Pass order book for safe pricing
        [this](const Order& order) {
            // First order submitted successfully
            current_position_.first_order = order;
            LOG_POSITION_INFO("[POSITION] ✅ First order (FOK MARKET) submitted: {}...",
                              order.order_id.substr(0, 16));
        },
        [this](const std::string& error) {
            // Submission failed
            LOG_POSITION_ERROR("[POSITION] ❌ First order (MARKET) failed: {}", error);
            current_position_.state = PositionState::ERROR;
            reset();
        }
    );
}

void PositionTracker::on_first_order_filled(const Order& order) {
    if (current_position_.state != PositionState::FIRST_ORDER_PENDING) {
        LOG_POSITION_ERROR("[POSITION] Unexpected first fill in state: {}",
                           static_cast<int>(current_position_.state));
        return;
    }

    LOG_POSITION_INFO("\n[POSITION] ✅ First order FILLED!");
    LOG_POSITION_INFO("[POSITION] Entry Price: ${:.4f}", order.price);

    // Update state
    current_position_.state = PositionState::FIRST_ORDER_FILLED;
    current_position_.first_order = order;
    current_position_.total_cost = order.price * order.size;

    // Set entry price and exit levels
    current_position_.entry_price = order.price;
    current_position_.position_entry_time_ms = current_timestamp_ms();

    // Calculate exit prices from strategy config
    if (strategy_->should_monitor_exit()) {
        const auto& config = strategy_->get_config();
        current_position_.take_profit_price = order.price + (config.take_profit_ticks * 0.01);
        current_position_.stop_loss_price = order.price - (config.stop_loss_ticks * 0.01);

        LOG_POSITION_INFO("[POSITION] 📊 MONITORING MODE:");
        LOG_POSITION_INFO("[POSITION]    Entry:       ${:.4f}", current_position_.entry_price);
        LOG_POSITION_INFO("[POSITION]    Take Profit: ${:.4f} (+{} ticks)",
                          current_position_.take_profit_price, config.take_profit_ticks);
        LOG_POSITION_INFO("[POSITION]    Stop Loss:   ${:.4f} (-{} ticks, {}ms delay)",
                          current_position_.stop_loss_price, config.stop_loss_ticks, config.stop_loss_delay_ms);
        LOG_POSITION_INFO("[POSITION] Waiting for price movement...");
    } else {
        LOG_POSITION_INFO("[POSITION] No exit monitoring (strategy auto-completes)");

        // Check if we need to place second leg (two-leg strategies)
        if (!current_position_.second_token_id.empty()) {
            LOG_POSITION_INFO("[POSITION] 🔄 Need to place second leg order...");
            LOG_POSITION_INFO("[POSITION] Will retry continuously until profitable price available");

            // Set awaiting flag for retry loop (no timeout - must complete!)
            awaiting_second_leg_placement_ = true;

            // Note: try_place_second_leg will be called from market thread with fresh books
        }
    }
}

void PositionTracker::on_second_order_filled(const Order& order) {
    if (current_position_.state != PositionState::FIRST_ORDER_FILLED) {
        LOG_POSITION_ERROR("[POSITION] Unexpected sell order fill in state: {}",
                           static_cast<int>(current_position_.state));
        return;
    }

    LOG_POSITION_INFO("\n[POSITION] ✅ EXIT ORDER FILLED!");
    LOG_POSITION_INFO("[POSITION] Sell Price: ${:.4f}", order.price);

    // Update state
    current_position_.state = PositionState::BOTH_FILLED;
    current_position_.second_order = order;

    // Calculate profit/loss (revenue - cost)
    double entry_cost = current_position_.entry_price * order.size;
    double exit_revenue = order.price * order.size;
    current_position_.realized_profit = exit_revenue - entry_cost;
    current_position_.completion_time_ms = current_timestamp_ms();

    // Print summary
    LOG_POSITION_INFO("\n========== TRADE COMPLETED ==========");
    LOG_POSITION_INFO("Entry:        ${:.4f} (bought {} shares)", current_position_.entry_price, order.size);
    LOG_POSITION_INFO("Exit:         ${:.4f} (sold {} shares)", order.price, order.size);
    LOG_POSITION_INFO("Profit/Loss:  ${:.4f} ({:.2f}%)",
                      current_position_.realized_profit,
                      (current_position_.realized_profit / entry_cost) * 100);

    if (order.price >= current_position_.take_profit_price) {
        LOG_POSITION_INFO("Exit Reason:  🎯 TAKE PROFIT (+9 ticks)");
    } else if (order.price <= current_position_.stop_loss_price) {
        LOG_POSITION_INFO("Exit Reason:  🛑 STOP LOSS (-5 ticks)");
    } else {
        LOG_POSITION_INFO("Exit Reason:  ✅ Manual/Other");
    }

    auto duration_ms = current_position_.completion_time_ms - current_position_.start_time_ms;
    LOG_POSITION_INFO("Duration:     {:.1f}s", duration_ms / 1000.0);
    LOG_POSITION_INFO("=========================================\n");

    // Reset to allow new trades
    reset();
}

void PositionTracker::on_order_failed(const Order& order, const std::string& reason) {
    LOG_POSITION_ERROR("\n[POSITION] ❌ Order FAILED: {}...", order.order_id.substr(0, 16));
    LOG_POSITION_ERROR("[POSITION] Reason: {}", reason);

    current_position_.state = PositionState::ERROR;
    reset();
}

bool PositionTracker::can_start_new_arbitrage() const {
    return current_position_.state == PositionState::IDLE;
}

PositionState PositionTracker::get_state() const {
    return current_position_.state;
}

std::string PositionTracker::get_first_order_id() const {
    if (current_position_.first_order.has_value()) {
        return current_position_.first_order->order_id;
    }
    return "";
}

void PositionTracker::reset() {
    LOG_POSITION_INFO("[POSITION] Resetting to IDLE");
    current_position_ = ArbitragePosition();
    awaiting_second_leg_placement_ = false;
}

void PositionTracker::print_position_summary() const {
    LOG_POSITION_INFO("\n========== ARBITRAGE COMPLETED ==========");
    LOG_POSITION_INFO("Decision:     {}", current_position_.btc_direction_at_entry);
    LOG_POSITION_INFO("First Order:  ${:.4f}",
                      (current_position_.first_order.has_value() ? current_position_.first_order->price : 0.0));
    LOG_POSITION_INFO("Second Order: ${:.4f}",
                      (current_position_.second_order.has_value() ? current_position_.second_order->price : 0.0));
    LOG_POSITION_INFO("Total Cost:   ${:.2f}", current_position_.total_cost);
    LOG_POSITION_INFO("Revenue:      ${:.2f}", current_position_.expected_revenue);
    LOG_POSITION_INFO("Profit:       ${:.4f}", current_position_.realized_profit);
    LOG_POSITION_INFO("Duration:     {}ms",
                      (current_position_.completion_time_ms - current_position_.start_time_ms));
    LOG_POSITION_INFO("=========================================\n");
}

void PositionTracker::check_exit_conditions(const OrderBook& yes_book, const OrderBook& no_book) {
    // Only check when holding a position
    if (current_position_.state != PositionState::FIRST_ORDER_FILLED) {
        return;
    }

    // Skip if strategy doesn't need exit monitoring
    if (!strategy_->should_monitor_exit()) {
        return;
    }

    // Guard: Don't place duplicate exit orders
    if (current_position_.exit_order_placed) {
        return;
    }

    // Determine which book to check (the one we bought)
    const OrderBook* position_book = nullptr;
    if (current_position_.first_token_id == yes_book.get_asset_id()) {
        position_book = &yes_book;
    } else if (current_position_.first_token_id == no_book.get_asset_id()) {
        position_book = &no_book;
    } else {
        return;  // Unknown token
    }

    // Delegate exit decision to strategy
    bool should_take_profit = false;
    bool should_stop_loss = false;

    bool should_exit = strategy_->check_exit_conditions(
        *position_book,
        current_position_.entry_price,
        current_position_.position_entry_time_ms,
        should_take_profit,
        should_stop_loss
    );

    if (should_exit) {
        std::string reason = should_take_profit ? "TAKE PROFIT" : "STOP LOSS";

        if (should_take_profit) {
            double current_bid = position_book->get_best_bid();
            LOG_POSITION_INFO("\n[POSITION] 🎯 TAKE PROFIT TRIGGERED!");
            LOG_POSITION_INFO("[POSITION] Current bid: ${:.4f} >= Take profit: ${:.4f}",
                             current_bid, current_position_.take_profit_price);
        } else if (should_stop_loss) {
            double current_bid = position_book->get_best_bid();
            uint64_t elapsed_ms = current_timestamp_ms() - current_position_.position_entry_time_ms;
            LOG_POSITION_INFO("\n[POSITION] 🛑 STOP LOSS TRIGGERED!");
            LOG_POSITION_INFO("[POSITION] Current bid: ${:.4f} <= Stop loss: ${:.4f}",
                             current_bid, current_position_.stop_loss_price);
            LOG_POSITION_INFO("[POSITION] Elapsed: {:.1f}s", elapsed_ms / 1000.0);
        }

        place_exit_order(*position_book, reason);
    }
}

void PositionTracker::place_exit_order(const OrderBook& book, const std::string& reason) {
    LOG_POSITION_INFO("[POSITION] Placing SELL order ({})", reason);

    // Set flag to prevent duplicate exit orders
    current_position_.exit_order_placed = true;

    // Place market sell order (FOK)
    order_manager_.place_market_order_async(
        current_position_.first_token_id,
        OrderSide::SELL,
        current_position_.first_order->size,
        book,
        [reason](const Order& order) {
            LOG_POSITION_INFO("[POSITION] {} exit order submitted: {}...", reason, order.order_id.substr(0, 16));
            // Will be handled by on_second_order_filled callback
        },
        [this, reason](const std::string& error) {
            LOG_POSITION_ERROR("[POSITION] ❌ {} exit order failed: {}", reason, error);
            current_position_.state = PositionState::ERROR;
            reset();
        }
    );
}

uint64_t PositionTracker::current_timestamp_ms() {
    auto now = std::chrono::system_clock::now();
    auto duration = now.time_since_epoch();
    return std::chrono::duration_cast<std::chrono::milliseconds>(duration).count();
}

void PositionTracker::try_place_second_leg(const OrderBook& yes_book, const OrderBook& no_book) {
    // Only proceed if we're actually waiting for second leg placement
    if (!awaiting_second_leg_placement_) {
        return;
    }

    // No timeout - we MUST complete the second leg to hedge our position
    // We're holding real money and cannot abandon it!

    // Determine which book to use for second order
    const OrderBook* second_book = nullptr;
    if (current_position_.second_token_id == yes_book.get_asset_id()) {
        second_book = &yes_book;
    } else if (current_position_.second_token_id == no_book.get_asset_id()) {
        second_book = &no_book;
    } else {
        LOG_POSITION_ERROR("[POSITION] ❌ Second token ID doesn't match any book");
        awaiting_second_leg_placement_ = false;
        current_position_.state = PositionState::ERROR;
        reset();
        return;
    }

    // Check if book is valid
    if (!second_book->is_valid()) {
        // Not ready yet, will retry on next update
        LOG_POSITION_DEBUG("[POSITION] Second order book not ready yet, retrying...");
        return;
    }

    // Book is ready! Validate profitability
    double second_ask = second_book->get_best_ask();
    double combined_cost = current_position_.entry_price + second_ask;

    if (combined_cost >= 1.00) {
        // Not profitable yet - keep waiting for market to move
        LOG_POSITION_DEBUG("[POSITION] ⏳ Waiting for better price: combined=${:.4f} >= $1.00 (will retry until profitable)",
                          combined_cost);
        return;  // Will retry on next update
    }

    // Profitable! Log validation and place order
    LOG_POSITION_INFO("[POSITION] 📊 Second leg validation:");
    LOG_POSITION_INFO("[POSITION]   First leg:  ${:.4f}", current_position_.entry_price);
    LOG_POSITION_INFO("[POSITION]   Second ask: ${:.4f}", second_ask);
    LOG_POSITION_INFO("[POSITION]   Combined:   ${:.4f}", combined_cost);
    LOG_POSITION_INFO("[POSITION] ✅ Profitable! Placing second order...");

    // Clear awaiting flag before placing (prevent duplicate attempts)
    awaiting_second_leg_placement_ = false;

    // Place second order as market order (FOK)
    const auto& config = strategy_->get_config();
    order_manager_.place_market_order_async(
        current_position_.second_token_id,
        OrderSide::BUY,
        config.position_size,
        *second_book,
        [](const Order& second_order) {
            LOG_POSITION_INFO("[POSITION] ✅ Second order submitted: {}...",
                              second_order.order_id.substr(0, 16));
        },
        [this](const std::string& error) {
            LOG_POSITION_ERROR("[POSITION] ❌ Second order submission failed: {}", error);
            current_position_.state = PositionState::ERROR;
            reset();
        }
    );
}
