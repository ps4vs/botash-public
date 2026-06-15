/**
 * @file arbitrage_strategy.cpp
 * @brief Implementation of Polymarket momentum-based arbitrage strategy
 */

#include "arbitrage_strategy.hpp"
#include <iostream>
#include <sstream>
#include <iomanip>
#include <chrono>
#include <cmath>

ArbitrageOpportunity ArbitrageStrategy::evaluate_opportunity(
    const OrderBook& yes_book,
    const OrderBook& no_book,
    const std::string& yes_token_id,
    const std::string& no_token_id
) const {
    ArbitrageOpportunity opp;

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

    // // Step 3: Calculate combined cost
    // double combined_cost = yes_ask + no_ask;

    // Step 4: Check for directional bias (one side > $0.63 and < $0.90)
    bool yes_has_bias = (yes_ask > 0.63 && yes_ask < 0.90);
    bool no_has_bias = (no_ask > 0.63 && no_ask < 0.90);

    // Require EXACTLY ONE side to be expensive
    if (!yes_has_bias && !no_has_bias) {
        return opp;  // Balanced market (both ~$0.50), skip
    }

    if (yes_has_bias && no_has_bias) {
        return opp;  // Both expensive (overpriced market), skip
                     // This would be sell arbitrage, not implemented
    }

    // Step 5: Calculate advanced momentum indicators (10-second window)
    double yes_ema = yes_book.get_ema(10);
    double no_ema = no_book.get_ema(10);

    // Linear regression slope (price/second) - replaces acceleration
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

    // Debug output
    // std::cout << "YES: slope=" << yes_slope << " EMA=" << yes_ema
    //           << " volatility=" << yes_volatility << " VWAP=" << yes_vwap << " ask=" << yes_ask
    //           << " | NO: slope=" << no_slope << " EMA=" << no_ema
    //           << " volatility=" << no_volatility << " VWAP=" << no_vwap << " ask=" << no_ask << std::endl;

    // Step 7: Determine which side is expensive and check trend strength
    // Strategy: Buy the EXPENSIVE side (>0.63) ONLY if it has positive slope
    OutcomeType first_outcome;
    OutcomeType second_outcome;
    double expensive_side_slope;
    double expensive_side_volatility;
    double expensive_price;
    double expensive_ema;

    if (yes_has_bias) {
        // YES is expensive (> 0.63)
        expensive_side_slope = yes_slope;
        expensive_side_volatility = yes_volatility;
        expensive_price = yes_ask;
        expensive_ema = yes_ema;
        first_outcome = OutcomeType::YES;  // Buy expensive YES first
        second_outcome = OutcomeType::NO;  // Then cheap NO
    } else {
        // NO is expensive (> 0.63)
        expensive_side_slope = no_slope;
        expensive_side_volatility = no_volatility;
        expensive_price = no_ask;
        expensive_ema = no_ema;
        first_outcome = OutcomeType::NO;   // Buy expensive NO first
        second_outcome = OutcomeType::YES; // Then cheap YES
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

    // Step 9: Calculate limit order placement based on slope magnitude
    // Convert slope ($/sec) to percentage change over 10 seconds
    double slope_pct = (expensive_side_slope * 10.0) / expensive_price * 100.0;

    int ticks_below_ask = 0;
    if (slope_pct > 2.0) {        // Strong trend (>2% over 10s)
        ticks_below_ask = 2;
    } else if (slope_pct > 1.0) {  // Moderate (>1%)
        ticks_below_ask = 1;
    }
    // Weak trend → at ask (0 ticks)

    // Step 10: Calculate ACTUAL profit based on limit order placement
    // Polymarket tick size is $0.01
    const double tick_size = 0.01;

    // First order executes at ask (expensive side)
    // Second order placed at limit (cheap side, below ask)
    double first_price = (first_outcome == OutcomeType::YES) ? yes_ask : no_ask;
    double second_price = (first_outcome == OutcomeType::YES) ? no_ask : yes_ask;
    double second_order_limit_price = second_price - (ticks_below_ask * tick_size);

    // Calculate actual combined cost with limit order
    double actual_combined_cost = first_price + second_order_limit_price;
    double expected_profit = 1.00 - actual_combined_cost;

    // // Validate profitability with realistic execution
    // if (expected_profit <= 0.0) {
    //     return opp;  // Not profitable even with limit order, skip
    // }

    // Step 11: Build valid opportunity struct
    opp.is_valid = true;
    opp.first_order_outcome = first_outcome;
    opp.second_order_outcome = second_outcome;

    // Set token IDs and prices based on first order choice
    if (first_outcome == OutcomeType::YES) {
        opp.first_token_id = yes_token_id;
        opp.second_token_id = no_token_id;
        opp.first_price = yes_ask;
        opp.second_price = no_ask;
    } else {
        opp.first_token_id = no_token_id;
        opp.second_token_id = yes_token_id;
        opp.first_price = no_ask;
        opp.second_price = yes_ask;
    }

    opp.combined_cost = actual_combined_cost;  // Use actual cost with limit order
    opp.profit_per_share = expected_profit;    // Use expected profit with limit order
    opp.ticks_below_ask = ticks_below_ask;     // Set limit order aggressiveness

    // Store old indicators for backward compatibility
    opp.yes_momentum = yes_momentum;
    opp.no_momentum = no_momentum;
    opp.yes_acceleration = yes_acceleration;
    opp.no_acceleration = no_acceleration;
    opp.stronger_momentum = (first_outcome == OutcomeType::YES) ? yes_momentum : no_momentum;

    // Store new advanced indicators
    opp.yes_slope = yes_slope;
    opp.no_slope = no_slope;
    opp.yes_ema = yes_ema;
    opp.no_ema = no_ema;
    opp.yes_volatility = yes_volatility;
    opp.no_volatility = no_volatility;
    opp.yes_vwap = yes_vwap;
    opp.no_vwap = no_vwap;

    opp.decision_reason = generate_decision_reason(
        first_outcome, opp.first_price, opp.second_price,
        yes_slope, no_slope, yes_ema, no_ema, yes_volatility, no_volatility, expected_profit);
    opp.timestamp_ms = current_timestamp_ms();

    return opp;
}

std::string ArbitrageStrategy::generate_decision_reason(
    OutcomeType first,
    double first_price,
    double second_price,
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
    const char* second_str = (first == OutcomeType::YES) ? "NO" : "YES";

    // Build reason string with slope, EMA, and volatility (the actual indicators used)
    // Slope is in $/s, convert to basis points per second for readability
    double yes_slope_bps = yes_slope * 10000.0;  // $/s to bps/s
    double no_slope_bps = no_slope * 10000.0;

    reason << "Slope: YES=" << std::fixed << std::setprecision(2) << yes_slope_bps << "bps/s "
           << "NO=" << no_slope_bps << "bps/s | "
           << "EMA: YES=$" << std::setprecision(4) << yes_ema << " "
           << "NO=$" << no_ema << " | "
           << "Vol: YES=" << std::setprecision(4) << yes_volatility << " "
           << "NO=" << no_volatility << " → Buy " << first_str << " first @ $"
           << first_price
           << ", then " << second_str << " @ $" << second_price
           << " | Profit: $" << profit;

    return reason.str();
}

uint64_t ArbitrageStrategy::current_timestamp_ms() {
    auto now = std::chrono::system_clock::now();
    auto duration = now.time_since_epoch();
    return std::chrono::duration_cast<std::chrono::milliseconds>(duration).count();
}
