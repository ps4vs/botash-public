#pragma once

#include <string>
#include <vector>
#include <nlohmann/json.hpp>

namespace backtest {

/**
 * Market event types for replay
 */
struct MarketEvent {
    enum Type {
        BOOK_SNAPSHOT,      // Full order book snapshot
        PRICE_CHANGE,       // Delta update to order book
        METADATA            // Market metadata (tokens, etc.)
    };

    Type type;
    uint64_t timestamp_ms;
    nlohmann::json data;  // Event-specific data

    MarketEvent() : type(METADATA), timestamp_ms(0) {}
    MarketEvent(Type t, uint64_t ts, const nlohmann::json& d)
        : type(t), timestamp_ms(ts), data(d) {}
};

/**
 * Metadata about a backtest dataset
 */
struct BacktestMetadata {
    std::string market_slug;
    std::string yes_token_id;
    std::string no_token_id;
    uint64_t start_time_ms;
    uint64_t end_time_ms;
    size_t total_events;

    BacktestMetadata()
        : start_time_ms(0)
        , end_time_ms(0)
        , total_events(0)
    {}
};

/**
 * Trade record for analysis
 */
struct TradeRecord {
    uint64_t timestamp_ms;
    std::string order_id;
    std::string token_id;
    std::string side;           // "BUY" or "SELL"
    double price;
    double size;
    double pnl;                 // Realized P&L (0 for entry trades)
    std::string position_id;    // Link to position

    TradeRecord()
        : timestamp_ms(0), price(0.0), size(0.0), pnl(0.0) {}
};

/**
 * Position record for analysis
 */
struct PositionRecord {
    std::string position_id;
    uint64_t entry_time_ms;
    uint64_t exit_time_ms;
    std::string token_id;
    double entry_price;
    double exit_price;
    double size;
    double pnl;
    std::string exit_reason;    // "take_profit", "stop_loss", "manual", etc.

    PositionRecord()
        : entry_time_ms(0)
        , exit_time_ms(0)
        , entry_price(0.0)
        , exit_price(0.0)
        , size(0.0)
        , pnl(0.0)
    {}
};

/**
 * Performance metrics
 */
struct PerformanceMetrics {
    // P&L
    double total_pnl = 0.0;
    double total_return_pct = 0.0;

    // Risk-adjusted
    double sharpe_ratio = 0.0;
    double sortino_ratio = 0.0;

    // Drawdown
    double max_drawdown = 0.0;
    double max_drawdown_pct = 0.0;

    // Win rate
    size_t total_trades = 0;
    size_t winning_trades = 0;
    double win_rate = 0.0;
    double avg_win = 0.0;
    double avg_loss = 0.0;
    double profit_factor = 0.0;  // gross_profit / gross_loss

    // Timing
    double avg_position_duration_ms = 0.0;
    size_t opportunities_detected = 0;
    size_t opportunities_taken = 0;
    double opportunity_conversion_rate = 0.0;
};

/**
 * Complete backtest result
 */
struct BacktestResult {
    PerformanceMetrics metrics;
    std::vector<TradeRecord> trades;
    std::vector<PositionRecord> positions;
    std::vector<double> equity_curve;  // Capital over time
    BacktestMetadata metadata;
    std::string strategy_name;
    nlohmann::json config;  // Backtest configuration

    BacktestResult() {}
};

} // namespace backtest
