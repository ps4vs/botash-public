/**
 * @file two_leg_momentum_strategy.cpp
 * @brief Implementation of two-leg sequential momentum strategy
 */

#include "two_leg_momentum_strategy.hpp"
#include "logger.hpp"
#include <sstream>
#include <iomanip>

TwoLegMomentumStrategy::TwoLegMomentumStrategy(const StrategyConfig& config)
    : config_(config)
{
    config_.needs_exit_monitoring = false;  // No exit monitoring
    config_.num_entry_orders = 2;           // Two legs (sequential)
}

TradingOpportunity TwoLegMomentumStrategy::evaluate_opportunity(
    const OrderBook& yes_book,
    const OrderBook& no_book,
    const std::string& yes_token_id,
    const std::string& no_token_id
) const {
    TradingOpportunity opp;

    // Step 1: Validate order books
    if (!yes_book.is_valid() || !no_book.is_valid()) {
        LOG_MARKET_DEBUG("[TWOLEG] ❌ Skip: Order books not ready");
        return opp;
    }

    // Step 2: Get best ask prices
    double yes_ask = yes_book.get_best_ask();
    double no_ask = no_book.get_best_ask();

    if (yes_ask <= 0.0 || yes_ask > 1.0 || no_ask <= 0.0 || no_ask > 1.0) {
        LOG_MARKET_DEBUG("[TWOLEG] ❌ Skip: Invalid prices (YES=${:.4f}, NO=${:.4f})", yes_ask, no_ask);
        return opp;
    }

    // Step 3: Calculate momentum indicators (NO directional bias requirement)
    double yes_ema = yes_book.get_ema(10);
    double no_ema = no_book.get_ema(10);
    double yes_slope = yes_book.get_linear_regression_slope(10);
    double no_slope = no_book.get_linear_regression_slope(10);
    double yes_volatility = yes_book.get_price_std_dev(10);
    double no_volatility = no_book.get_price_std_dev(10);

    // Step 4: Determine which side to buy first
    // REQUIREMENT: Side must have BOTH higher price AND higher momentum
    bool yes_has_momentum = (yes_slope > 0.0);
    bool no_has_momentum = (no_slope > 0.0);

    if (!yes_has_momentum && !no_has_momentum) {
        LOG_MARKET_INFO("[TWOLEG] ❌ Skip: No positive momentum (YES slope={:.6f}, NO slope={:.6f})",
                          yes_slope, no_slope);
        return opp;  // No positive momentum on either side
    }

    // Determine which side has both higher price AND higher momentum
    OutcomeType first_outcome;
    std::string first_token_id;
    std::string second_token_id;
    double first_price;
    double second_price;

    if (yes_ask > no_ask && yes_slope > no_slope) {
        // YES has BOTH higher price AND higher momentum
        first_outcome = OutcomeType::YES;
        first_token_id = yes_token_id;
        second_token_id = no_token_id;
        first_price = yes_ask;
        second_price = no_ask;
    } else if (no_ask > yes_ask && no_slope > yes_slope) {
        // NO has BOTH higher price AND higher momentum
        first_outcome = OutcomeType::NO;
        first_token_id = no_token_id;
        second_token_id = yes_token_id;
        first_price = no_ask;
        second_price = yes_ask;
    } else {
        // No side has both higher price AND higher momentum
        LOG_MARKET_INFO("[TWOLEG] ❌ Skip: No side has BOTH higher price AND higher momentum");
        LOG_MARKET_INFO("[TWOLEG]   YES: price=${:.4f}, slope={:.6f}", yes_ask, yes_slope);
        LOG_MARKET_INFO("[TWOLEG]   NO:  price=${:.4f}, slope={:.6f}", no_ask, no_slope);
        return opp;
    }

    // Step 5: Momentum validation complete
    // (Positive slope already checked above - we only enter if one side has positive slope)
    // NO volatility or EMA checks - accept all opportunities with positive momentum

    const char* expensive_side = (first_outcome == OutcomeType::YES) ? "YES" : "NO";

    // Step 6: Calculate combined cost for logging (second leg validated after first fill)
    double combined_cost = first_price + second_price;
    double profit_per_share = 1.00 - combined_cost;

    // Note: We do NOT reject based on combined cost here!
    // Two-leg strategy evaluates only first leg at entry.
    // Second leg profitability is validated in position_tracker after first leg fills.

    // Step 7: Valid opportunity found!
    LOG_MARKET_INFO("[TWOLEG] ✅ OPPORTUNITY FOUND!");
    LOG_MARKET_INFO("[TWOLEG]   Prices: YES=${:.4f}, NO=${:.4f}", yes_ask, no_ask);
    LOG_MARKET_INFO("[TWOLEG]   Buying {} first (expensive side: ${:.4f})", expensive_side, first_price);
    LOG_MARKET_INFO("[TWOLEG]   Momentum: YES slope={:.6f}, NO slope={:.6f}", yes_slope, no_slope);
    LOG_MARKET_INFO("[TWOLEG]   Target combined: ${:.4f} → Expected profit: ${:.4f}/share (validated after first fill)",
                      combined_cost, profit_per_share);

    // Step 8: Build valid opportunity
    opp.is_valid = true;

    // Create first order (expensive side with momentum)
    OrderRequest first_order;
    first_order.token_id = first_token_id;
    first_order.side = OrderSide::BUY;
    first_order.size = config_.position_size;
    first_order.price = 0.0;  // Market order
    first_order.order_type = "FOK";

    opp.entry_orders.push_back(first_order);

    // Store second leg information in metadata
    opp.metadata["needs_second_leg"] = true;
    opp.metadata["first_outcome"] = (first_outcome == OutcomeType::YES ? "YES" : "NO");
    opp.metadata["second_token_id"] = second_token_id;
    opp.metadata["second_price_target"] = second_price;
    opp.metadata["combined_cost"] = combined_cost;
    opp.metadata["yes_slope"] = yes_slope;
    opp.metadata["no_slope"] = no_slope;
    opp.metadata["yes_ema"] = yes_ema;
    opp.metadata["no_ema"] = no_ema;
    opp.metadata["yes_volatility"] = yes_volatility;
    opp.metadata["no_volatility"] = no_volatility;

    opp.decision_reason = generate_decision_reason(
        first_outcome, first_price, second_price,
        yes_slope, no_slope, yes_ema, no_ema,
        yes_volatility, no_volatility, combined_cost, profit_per_share);
    opp.expected_profit = profit_per_share * config_.position_size;
    opp.timestamp_ms = current_timestamp_ms();

    return opp;
}

std::string TwoLegMomentumStrategy::generate_decision_reason(
    OutcomeType first,
    double first_price,
    double second_price,
    double yes_slope,
    double no_slope,
    double yes_ema,
    double no_ema,
    double yes_volatility,
    double no_volatility,
    double combined_cost,
    double profit
) const {
    std::ostringstream reason;

    const char* first_str = (first == OutcomeType::YES) ? "YES" : "NO";
    const char* second_str = (first == OutcomeType::YES) ? "NO" : "YES";

    // Convert slope to bps/s
    double yes_slope_bps = yes_slope * 10000.0;
    double no_slope_bps = no_slope * 10000.0;

    reason << "Two-Leg Momentum: Slope YES=" << std::fixed << std::setprecision(2) << yes_slope_bps << "bps/s "
           << "NO=" << no_slope_bps << "bps/s | "
           << "EMA: YES=$" << std::setprecision(4) << yes_ema << " NO=$" << no_ema << " | "
           << "Vol: YES=" << yes_volatility << " NO=" << no_volatility << " → "
           << "Buy " << first_str << " @ $" << first_price << ", "
           << "then " << second_str << " @ $" << second_price
           << " = $" << combined_cost << " < $1.00 | "
           << "Profit: $" << std::setprecision(4) << profit << "/share";

    return reason.str();
}
