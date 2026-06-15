#include "strategy_factory.hpp"
#include "momentum_strategy.hpp"
#include "arbitrage_lock_strategy.hpp"
#include "two_leg_momentum_strategy.hpp"
#include <stdexcept>

std::unique_ptr<TradingStrategy> StrategyFactory::create(
    StrategyType type,
    const StrategyConfig& config
) {
    switch (type) {
        case StrategyType::MOMENTUM:
            return std::make_unique<MomentumStrategy>(config);
        case StrategyType::ARBITRAGE_LOCK:
            return std::make_unique<ArbitrageLockStrategy>(config);
        case StrategyType::TWO_LEG_MOMENTUM:
            return std::make_unique<TwoLegMomentumStrategy>(config);
        default:
            throw std::runtime_error("Unknown strategy type");
    }
}

StrategyType StrategyFactory::parse_strategy_name(const std::string& name) {
    if (name == "momentum") return StrategyType::MOMENTUM;
    if (name == "arbitrage" || name == "lock") return StrategyType::ARBITRAGE_LOCK;
    if (name == "twoleg" || name == "two-leg") return StrategyType::TWO_LEG_MOMENTUM;
    throw std::runtime_error("Unknown strategy name: " + name);
}

std::string StrategyFactory::strategy_name(StrategyType type) {
    switch (type) {
        case StrategyType::MOMENTUM: return "momentum";
        case StrategyType::ARBITRAGE_LOCK: return "arbitrage_lock";
        case StrategyType::TWO_LEG_MOMENTUM: return "two_leg_momentum";
        default: return "unknown";
    }
}
