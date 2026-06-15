/**
 * @file momentum_strategy.cpp
 * @brief Implementation of Polymarket momentum-based trading strategy
 */

#include "momentum_strategy.hpp"
#include <iostream>
#include <sstream>
#include <iomanip>
#include <cmath>

MomentumStrategy::MomentumStrategy(const StrategyConfig& config)
    : config_(config)
{
    config_.needs_exit_monitoring = true;
    config_.num_entry_orders = 1;
}

TradingOpportunity MomentumStrategy::evaluate_opportunity(
    const OrderBook& yes_book,
    const OrderBook& no_book,
    const std::string& yes_token_id,
    const std::string& no_token_id
) const {
    TradingOpportunity opp;

    // Step 1: Validate order books are ready
    if (!yes_book.is_valid() || !no_book.is_valid()) {
        return opp;  // Invalid opportunity (is_valid = false)
    }

    // Step 2: Get best ask prices (what we'd pay to buy)
    double yes_ask = yes_book.get_best_ask();
    double no_ask = no_book.get_best_ask();

    // Sanity check: prices should be between 0 and 1
    if (yes_ask <= 0.0 || yes_ask > 1.0 || no_ask <= 0.0 || no_ask > 1.0) {
        return opp;  // Invalid prices
    }

    // Step 4: Check for directional bias (one side > $0.63 and < $0.90)
    bool yes_has_bias = (yes_ask > 0.63 && yes_ask < 0.90);
    bool no_has_bias = (no_ask > 0.63 && no_ask < 0.90);

    // Require EXACTLY ONE side to be expensive
    if (!yes_has_bias && !no_has_bias) {
        return opp;  // Balanced market (both ~$0.50), skip
    }

    if (yes_has_bias && no_has_bias) {
        return opp;  // Both expensive (overpriced market), skip
    }

    // Step 5: Calculate advanced momentum indicators (10-second window)
    double yes_ema = yes_book.get_ema(10);
    double no_ema = no_book.get_ema(10);

    // Linear regression slope (price/second)
    double yes_slope = yes_book.get_linear_regression_slope(10);
    double no_slope = no_book.get_linear_regression_slope(10);

    // Volatility for filtering choppy markets
    double yes_volatility = yes_book.get_price_std_dev(10);
    double no_volatility = no_book.get_price_std_dev(10);

    // VWAP for volume-weighted price
    double yes_vwap = yes_book.get_vwap(10);
    double no_vwap = no_book.get_vwap(10);

    // Keep old indicators for backward compatibility/logging
    double yes_acceleration = yes_book.get_price_acceleration(10);
    double no_acceleration = no_book.get_price_acceleration(10);
    double yes_momentum = yes_book.get_price_momentum(10);
    double no_momentum = no_book.get_price_momentum(10);

    // Step 7: Determine which side is expensive and check trend strength
    // Strategy: Buy the EXPENSIVE side (>0.63) ONLY if it has positive slope
    OutcomeType first_outcome;
    double expensive_side_slope;
    double expensive_side_volatility;
    double expensive_price;
    double expensive_ema;
    std::string first_token_id;
    double first_price;

    if (yes_has_bias) {
        // YES is expensive (> 0.63)
        expensive_side_slope = yes_slope;
        expensive_side_volatility = yes_volatility;
        expensive_price = yes_ask;
        expensive_ema = yes_ema;
        first_outcome = OutcomeType::YES;  // Buy expensive YES
        first_token_id = yes_token_id;
        first_price = yes_ask;
    } else {
        // NO is expensive (> 0.63)
        expensive_side_slope = no_slope;
        expensive_side_volatility = no_volatility;
        expensive_price = no_ask;
        expensive_ema = no_ema;
        first_outcome = OutcomeType::NO;   // Buy expensive NO
        first_token_id = no_token_id;
        first_price = no_ask;
    }

    // Step 8: Enhanced validation using multiple indicators

    // 1. Positive slope (uptrend on expensive side)
    if (expensive_side_slope <= 0.0) {
        return opp;  // No positive trend
    }

    // 2. Volatility filter - avoid choppy markets
    // Only trade if volatility is significant (strong directional move)
    const double MIN_VOLATILITY = 0.001;  // $0.001 minimum volatility
    const double MAX_VOLATILITY = 0.05;   // $0.05 max (too chaotic)
    if (expensive_side_volatility < MIN_VOLATILITY || expensive_side_volatility > MAX_VOLATILITY) {
        return opp;  // Market too stable or too chaotic
    }

    // 3. Trend consistency - check if price is above EMA (confirms uptrend)
    if (expensive_ema > 0.0 && expensive_price <= expensive_ema) {
        return opp;  // Price below EMA, weak trend
    }

    // Step 9: Calculate expected profit based on take profit target
    const double tick_size = 0.01;
    double expected_profit = config_.take_profit_ticks * tick_size * config_.position_size;

    // Step 10: Build valid opportunity struct
    opp.is_valid = true;

    // Create single entry order for the expensive side
    OrderRequest entry_order;
    entry_order.token_id = first_token_id;
    entry_order.side = OrderSide::BUY;
    entry_order.size = config_.position_size;
    entry_order.price = 0.0;  // Market order
    entry_order.order_type = "FOK";

    opp.entry_orders.push_back(entry_order);
    opp.decision_reason = generate_decision_reason(
        first_outcome, first_price,
        yes_slope, no_slope, yes_ema, no_ema, yes_volatility, no_volatility, expected_profit);
    opp.expected_profit = expected_profit;
    opp.timestamp_ms = current_timestamp_ms();

    // Store metadata for logging/analysis
    opp.metadata["yes_slope"] = yes_slope;
    opp.metadata["no_slope"] = no_slope;
    opp.metadata["yes_ema"] = yes_ema;
    opp.metadata["no_ema"] = no_ema;
    opp.metadata["yes_volatility"] = yes_volatility;
    opp.metadata["no_volatility"] = no_volatility;
    opp.metadata["yes_vwap"] = yes_vwap;
    opp.metadata["no_vwap"] = no_vwap;
    opp.metadata["yes_momentum"] = yes_momentum;
    opp.metadata["no_momentum"] = no_momentum;
    opp.metadata["yes_acceleration"] = yes_acceleration;
    opp.metadata["no_acceleration"] = no_acceleration;
    opp.metadata["expensive_side"] = (first_outcome == OutcomeType::YES ? "YES" : "NO");
    opp.metadata["entry_price"] = first_price;

    return opp;
}

bool MomentumStrategy::check_exit_conditions(
    const OrderBook& position_book,
    double entry_price,
    uint64_t entry_time_ms,
    bool& should_take_profit,
    bool& should_stop_loss
) const {
    if (!position_book.is_valid()) {
        should_take_profit = false;
        should_stop_loss = false;
        return false;
    }

    double current_bid = position_book.get_best_bid();
    const double tick_size = 0.01;

    double tp_price = entry_price + (config_.take_profit_ticks * tick_size);
    double sl_price = entry_price - (config_.stop_loss_ticks * tick_size);

    should_take_profit = (current_bid >= tp_price);

    uint64_t elapsed = current_timestamp_ms() - entry_time_ms;
    should_stop_loss = (current_bid <= sl_price) &&
                       (elapsed >= config_.stop_loss_delay_ms);

    return should_take_profit || should_stop_loss;
}

std::string MomentumStrategy::generate_decision_reason(
    OutcomeType first,
    double first_price,
    double yes_slope,
    double no_slope,
    double yes_ema,
    double no_ema,
    double yes_volatility,
    double no_volatility,
    double profit
) const {
    std::ostringstream reason;

    // First outcome description
    const char* first_str = (first == OutcomeType::YES) ? "YES" : "NO";

    // Build reason string with slope, EMA, and volatility
    // Slope is in $/s, convert to basis points per second for readability
    double yes_slope_bps = yes_slope * 10000.0;  // $/s to bps/s
    double no_slope_bps = no_slope * 10000.0;

    reason << "Slope: YES=" << std::fixed << std::setprecision(2) << yes_slope_bps << "bps/s "
           << "NO=" << no_slope_bps << "bps/s | "
           << "EMA: YES=$" << std::setprecision(4) << yes_ema << " "
           << "NO=$" << no_ema << " | "
           << "Vol: YES=" << std::setprecision(4) << yes_volatility << " "
           << "NO=" << no_volatility << " → Buy " << first_str << " @ $"
           << first_price
           << " | Expected Profit: $" << std::setprecision(2) << profit;

    return reason.str();
}
