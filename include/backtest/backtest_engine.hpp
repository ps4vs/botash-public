#pragma once

#include "backtest_types.hpp"
#include "backtest_data_loader.hpp"
#include "mock_order_manager.hpp"
#include "metrics_calculator.hpp"
#include "backtest_result.hpp"
#include "trading_strategy.hpp"
#include "order_book.hpp"
#include <memory>

// Forward declarations
class Position;
class PositionTracker;

namespace backtest {

/**
 * BacktestEngine - Orchestrates event replay and strategy evaluation
 *
 * Main backtest orchestrator that:
 * 1. Loads historical market data
 * 2. Replays events chronologically
 * 3. Updates order books
 * 4. Evaluates strategy signals
 * 5. Simulates order fills
 * 6. Tracks positions and P&L
 * 7. Computes performance metrics
 */
class BacktestEngine {
public:
    struct Config {
        double initial_capital = 1000.0;
        bool enforce_capital_limits = true;
        bool verbose_logging = false;
        std::string output_dir = "backtest_results/";
        MockOrderManager::Config fill_config;

        // Strategy config
        double position_size = 5.0;
    };

    /**
     * Constructor
     * @param data_path Path to JSONL events file
     * @param strategy Trading strategy to evaluate
     * @param config Backtest configuration
     */
    BacktestEngine(const std::string& data_path,
                   TradingStrategy* strategy,
                   const Config& config);

    /**
     * Run the backtest
     * @return Complete backtest result with metrics
     */
    BacktestResult run();

private:
    BacktestDataLoader data_loader_;
    std::unique_ptr<MockOrderManager> order_manager_;
    TradingStrategy* strategy_;
    Config config_;

    // State
    OrderBook yes_book_;
    OrderBook no_book_;
    double available_capital_;
    uint64_t current_time_ms_;

    // Position state (simplified tracking)
    bool in_position_;
    std::string position_token_id_;
    double position_entry_price_;
    double position_size_;
    uint64_t position_entry_time_;
    double take_profit_price_;
    double stop_loss_price_;

    // Recording
    std::vector<TradeRecord> trades_;
    std::vector<PositionRecord> positions_;
    std::vector<double> equity_curve_;

    // Event processing
    void process_event(const MarketEvent& event, size_t event_index);
    void update_order_book(const MarketEvent& event);
    void check_entry_opportunity(uint64_t timestamp_ms);
    void check_exit_opportunity(uint64_t timestamp_ms);
    void record_state(uint64_t timestamp_ms);

    // Position management
    void open_position(const std::string& token_id, double entry_price, double size);
    void close_position(double exit_price, const std::string& reason);

    // Helpers
    void log(const std::string& message);
    void log_progress(size_t current, size_t total);
};

} // namespace backtest
