#pragma once
#include "trading_strategy.hpp"

/**
 * @class MomentumStrategy
 * @brief Single-leg momentum trading strategy for Polymarket
 *
 * Strategy:
 * - Detects directional bias (one side > $0.63)
 * - Validates positive slope, volatility, and trend consistency
 * - Buys the expensive side (momentum continuation bet)
 * - Monitors exit with configurable take profit/stop loss
 *
 * This is the refactored version of the original ArbitrageStrategy
 * that only places one entry order and monitors the exit.
 */
class MomentumStrategy : public TradingStrategy {
public:
    explicit MomentumStrategy(const StrategyConfig& config = StrategyConfig{});

    TradingOpportunity evaluate_opportunity(
        const OrderBook& yes_book,
        const OrderBook& no_book,
        const std::string& yes_token_id,
        const std::string& no_token_id
    ) const override;

    bool should_monitor_exit() const override { return true; }

    bool check_exit_conditions(
        const OrderBook& position_book,
        double entry_price,
        uint64_t entry_time_ms,
        bool& should_take_profit,
        bool& should_stop_loss
    ) const override;

    StrategyConfig get_config() const override { return config_; }
    std::string get_name() const override { return "MomentumStrategy"; }

private:
    StrategyConfig config_;

    std::string generate_decision_reason(
        OutcomeType first,
        double first_price,
        double yes_slope,
        double no_slope,
        double yes_ema,
        double no_ema,
        double yes_volatility,
        double no_volatility,
        double profit
    ) const;
};
