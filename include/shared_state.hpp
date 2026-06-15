/**
 * @file shared_state.hpp
 * @brief Shared state between market and order threads
 */

#pragma once

#include <string>
#include <atomic>

/**
 * @brief Lightweight position state for market thread monitoring
 * Updated by order thread via post(), read by market thread for exit checks
 */
struct SharedPositionState {
    std::atomic<bool> in_position{false};
    std::atomic<bool> exit_order_placed{false};
    std::atomic<bool> needs_exit_monitoring{true};  // Whether strategy requires exit monitoring
    std::string position_token_id;  // Protected by io_context serialization
    double entry_price = 0.0;
    double take_profit_price = 0.0;
    double stop_loss_price = 0.0;
    uint64_t entry_time_ms = 0;
};
