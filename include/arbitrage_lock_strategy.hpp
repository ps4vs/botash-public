#pragma once
#include "trading_strategy.hpp"

/**
 * @class ArbitrageLockStrategy
 * @brief True arbitrage strategy for Polymarket binary markets
 *
 * Strategy:
 * - Buys YES shares at market price X
 * - Buys NO shares at calculated price: (1.0 - X - fee)
 * - Locks in guaranteed profit when both orders fill
 * - No exit monitoring needed (profit locked at entry)
 *
 * Entry Conditions:
 * - YES price + NO price < $1.00 (after fees)
 * - Minimum profit threshold met
 *
 * Exit:
 * - No active exit monitoring
 * - Position completes when both orders fill
 * - Profit realized at market settlement
 */
class ArbitrageLockStrategy : public TradingStrategy {
public:
    explicit ArbitrageLockStrategy(const StrategyConfig& config = StrategyConfig{});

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
        // No exit monitoring for arbitrage lock
        should_take_profit = false;
        should_stop_loss = false;
        return false;
    }

    StrategyConfig get_config() const override { return config_; }
    std::string get_name() const override { return "ArbitrageLockStrategy"; }

private:
    StrategyConfig config_;
};
