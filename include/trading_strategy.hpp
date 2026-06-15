#pragma once
#include "order_book.hpp"
#include "order_manager.hpp"
#include <nlohmann/json.hpp>
#include <vector>
#include <string>
#include <chrono>

enum class OutcomeType {
    YES,  // Outcome: event happens
    NO    // Outcome: event doesn't happen
};

struct StrategyConfig {
    double position_size = 5.0;
    int take_profit_ticks = 9;
    int stop_loss_ticks = 5;
    uint64_t stop_loss_delay_ms = 5000;
    bool needs_exit_monitoring = true;
    int num_entry_orders = 1;
    double fee_percentage = 0.0;  // Polymarket fee
};

struct OrderRequest {
    std::string token_id;
    OrderSide side;
    double size;
    double price;
    std::string order_type;
};

struct TradingOpportunity {
    bool is_valid = false;
    std::vector<OrderRequest> entry_orders;
    std::string decision_reason;
    double expected_profit = 0.0;
    uint64_t timestamp_ms = 0;
    nlohmann::json metadata;
};

class TradingStrategy {
public:
    virtual ~TradingStrategy() = default;

    virtual TradingOpportunity evaluate_opportunity(
        const OrderBook& yes_book,
        const OrderBook& no_book,
        const std::string& yes_token_id,
        const std::string& no_token_id
    ) const = 0;

    virtual bool should_monitor_exit() const = 0;

    virtual bool check_exit_conditions(
        const OrderBook& position_book,
        double entry_price,
        uint64_t entry_time_ms,
        bool& should_take_profit,
        bool& should_stop_loss
    ) const = 0;

    virtual StrategyConfig get_config() const = 0;
    virtual std::string get_name() const = 0;

protected:
    static uint64_t current_timestamp_ms() {
        return std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch()
        ).count();
    }
};
