/**
 * @file arbitrage_lock_strategy.cpp
 * @brief Implementation of true arbitrage lock strategy
 */

#include "arbitrage_lock_strategy.hpp"
#include "logger.hpp"
#include <sstream>
#include <iomanip>
#include <algorithm>

ArbitrageLockStrategy::ArbitrageLockStrategy(const StrategyConfig& config)
    : config_(config)
{
    config_.needs_exit_monitoring = false;
    config_.num_entry_orders = 2;
    if (config_.fee_percentage == 0.0) {
        config_.fee_percentage = 0.0;  // TODO: Get actual Polymarket fee
    }
}

TradingOpportunity ArbitrageLockStrategy::evaluate_opportunity(
    const OrderBook& yes_book,
    const OrderBook& no_book,
    const std::string& yes_token_id,
    const std::string& no_token_id
) const {
    TradingOpportunity opp;

    // Validate books
    if (!yes_book.is_valid() || !no_book.is_valid()) {
        return opp;
    }

    double yes_ask = yes_book.get_best_ask();
    double no_ask = no_book.get_best_ask();

    if (yes_ask <= 0.0 || yes_ask >= 1.0 || no_ask <= 0.0 || no_ask >= 1.0) {
        return opp;
    }

    // Calculate NO price using formula: (1.0 - yes_price - fee)
    double calculated_no_price = 1.0 - yes_ask - config_.fee_percentage;

    // Check if we can buy NO at calculated price or better
    // Use whichever is cheaper: current ask or calculated price
    double target_no_price = std::min(no_ask, calculated_no_price);

    // Calculate combined cost
    double combined_cost = yes_ask + target_no_price;
    double profit_per_share = 1.00 - combined_cost;

    // Require minimum profit margin
    const double MIN_PROFIT = 0.01;  // $0.01 minimum after fees
    if (profit_per_share < MIN_PROFIT) {
        return opp;
    }

    opp.is_valid = true;

    // Create YES order
    OrderRequest yes_order;
    yes_order.token_id = yes_token_id;
    yes_order.side = OrderSide::BUY;
    yes_order.size = config_.position_size;
    yes_order.price = 0.0;  // Market order (FOK)
    yes_order.order_type = "FOK";

    // Create NO order
    OrderRequest no_order;
    no_order.token_id = no_token_id;
    no_order.side = OrderSide::BUY;
    no_order.size = config_.position_size;
    no_order.price = 0.0;  // Market order (FOK)
    no_order.order_type = "FOK";

    opp.entry_orders.push_back(yes_order);
    opp.entry_orders.push_back(no_order);

    std::ostringstream reason;
    reason << "Arbitrage Lock: YES=$" << std::fixed << std::setprecision(4) << yes_ask
           << " + NO=$" << target_no_price
           << " (calc: $" << calculated_no_price << ")"
           << " = $" << combined_cost << " < $1.00"
           << " | Profit: $" << profit_per_share << "/share";

    opp.decision_reason = reason.str();
    opp.expected_profit = profit_per_share * config_.position_size;
    opp.timestamp_ms = TradingStrategy::current_timestamp_ms();

    opp.metadata["yes_price"] = yes_ask;
    opp.metadata["no_price_market"] = no_ask;
    opp.metadata["no_price_calculated"] = calculated_no_price;
    opp.metadata["no_price_used"] = target_no_price;
    opp.metadata["combined_cost"] = combined_cost;
    opp.metadata["profit_per_share"] = profit_per_share;

    return opp;
}
