#pragma once
#include "trading_strategy.hpp"

/**
 * @class TwoLegMomentumStrategy
 * @brief Sequential two-leg momentum strategy for Polymarket
 *
 * Strategy:
 * 1. Analyze momentum to identify expensive side (directional bias)
 * 2. Buy expensive side first (market order FOK)
 * 3. After first fill, buy cheap side to complete pair
 * 4. Lock guaranteed profit when combined_cost < $1.00
 *
 * Entry:
 * - First order: Expensive side with positive momentum
 * - Second order: Cheap side (placed after first fills)
 *
 * Exit:
 * - No exit monitoring needed
 * - Profit locked at entry when both orders fill
 * - Settlement at market close realizes profit
 */
class TwoLegMomentumStrategy : public TradingStrategy {
public:
    explicit TwoLegMomentumStrategy(const StrategyConfig& config = StrategyConfig{});

    TradingOpportunity evaluate_opportunity(
        const OrderBook& yes_book,
        const OrderBook& no_book,
        const std::string& yes_token_id,
        const std::string& no_token_id
    ) const override;

    bool should_monitor_exit() const override { return false; }

    bool check_exit_conditions(
        const OrderBook& /* position_book */,
        double /* entry_price */,
        uint64_t /* entry_time_ms */,
        bool& should_take_profit,
        bool& should_stop_loss
    ) const override {
        // No exit monitoring for two-leg strategy
        should_take_profit = false;
        should_stop_loss = false;
        return false;
    }

    StrategyConfig get_config() const override { return config_; }
    std::string get_name() const override { return "TwoLegMomentumStrategy"; }

private:
    StrategyConfig config_;

    std::string generate_decision_reason(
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
    ) const;
};