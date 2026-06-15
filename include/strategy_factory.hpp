#pragma once
#include "trading_strategy.hpp"
#include <memory>
#include <string>

enum class StrategyType {
    MOMENTUM,
    ARBITRAGE_LOCK,
    TWO_LEG_MOMENTUM
};

class StrategyFactory {
public:
    static std::unique_ptr<TradingStrategy> create(
        StrategyType type,
        const StrategyConfig& config = StrategyConfig{}
    );

    static StrategyType parse_strategy_name(const std::string& name);
    static std::string strategy_name(StrategyType type);
};
