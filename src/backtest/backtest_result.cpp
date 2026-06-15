#include "backtest/backtest_result.hpp"
#include <iostream>
#include <iomanip>
#include <sstream>
#include <sys/stat.h>
#include <chrono>
#include <ctime>

namespace backtest {

void BacktestResultWriter::write_terminal_summary(const BacktestResult& result) {
    const auto& m = result.metrics;
    const auto& meta = result.metadata;

    std::cout << "\n========================================\n";
    std::cout << "  Backtest Results: " << result.strategy_name << "\n";
    std::cout << "========================================\n";

    // Period info
    std::cout << "Market: " << meta.market_slug << "\n";
    std::cout << "Period: " << format_timestamp(meta.start_time_ms)
              << " - " << format_timestamp(meta.end_time_ms) << "\n";
    std::cout << "Duration: " << format_duration(meta.end_time_ms - meta.start_time_ms) << "\n";
    std::cout << "Events processed: " << meta.total_events << "\n\n";

    // Performance metrics
    std::cout << "Performance Metrics:\n";
    std::cout << "--------------------\n";
    std::cout << std::fixed << std::setprecision(2);
    std::cout << "Total P&L:           $" << m.total_pnl << "\n";
    std::cout << "Total Return:        " << (m.total_return_pct >= 0 ? "+" : "")
              << m.total_return_pct << "%\n";
    std::cout << "Sharpe Ratio:        " << std::setprecision(3) << m.sharpe_ratio << "\n";
    std::cout << "Sortino Ratio:       " << m.sortino_ratio << "\n";
    std::cout << "Max Drawdown:        -$" << m.max_drawdown
              << " (-" << (m.max_drawdown_pct * 100.0) << "%)\n\n";

    // Trade statistics
    std::cout << "Trade Statistics:\n";
    std::cout << "-----------------\n";
    std::cout << std::setprecision(0);
    std::cout << "Total Trades:        " << m.total_trades << "\n";
    std::cout << "Winning Trades:      " << m.winning_trades
              << " (" << std::setprecision(1) << (m.win_rate * 100.0) << "%)\n";
    std::cout << std::setprecision(2);
    std::cout << "Avg Win:             $" << m.avg_win << "\n";
    std::cout << "Avg Loss:            -$" << m.avg_loss << "\n";
    std::cout << "Profit Factor:       " << std::setprecision(2) << m.profit_factor << "\n";
    std::cout << "Avg Position Duration: " << format_duration(m.avg_position_duration_ms) << "\n\n";

    std::cout << "========================================\n\n";
}

void BacktestResultWriter::write_json(const BacktestResult& result,
                                     const std::string& output_path) {
    nlohmann::json json;

    // Metadata
    json["strategy"] = result.strategy_name;
    json["market"] = result.metadata.market_slug;
    json["start_time_ms"] = result.metadata.start_time_ms;
    json["end_time_ms"] = result.metadata.end_time_ms;
    json["total_events"] = result.metadata.total_events;

    // Metrics
    const auto& m = result.metrics;
    json["metrics"] = {
        {"total_pnl", m.total_pnl},
        {"total_return_pct", m.total_return_pct},
        {"sharpe_ratio", m.sharpe_ratio},
        {"sortino_ratio", m.sortino_ratio},
        {"max_drawdown", m.max_drawdown},
        {"max_drawdown_pct", m.max_drawdown_pct},
        {"total_trades", m.total_trades},
        {"winning_trades", m.winning_trades},
        {"win_rate", m.win_rate},
        {"avg_win", m.avg_win},
        {"avg_loss", m.avg_loss},
        {"profit_factor", m.profit_factor},
        {"avg_position_duration_ms", m.avg_position_duration_ms}
    };

    // Config
    json["config"] = result.config;

    // Write to file
    std::ofstream file(output_path);
    if (file.is_open()) {
        file << json.dump(2) << std::endl;
        std::cout << "Wrote JSON summary to: " << output_path << std::endl;
    } else {
        std::cerr << "Failed to write JSON to: " << output_path << std::endl;
    }
}

void BacktestResultWriter::write_trades_csv(const std::vector<TradeRecord>& trades,
                                           const std::string& output_path) {
    std::ofstream file(output_path);
    if (!file.is_open()) {
        std::cerr << "Failed to write trades CSV to: " << output_path << std::endl;
        return;
    }

    // Header
    file << "timestamp,order_id,token_id,side,price,size,pnl,position_id\n";

    // Data
    for (const auto& trade : trades) {
        file << trade.timestamp_ms << ","
             << trade.order_id << ","
             << trade.token_id << ","
             << trade.side << ","
             << std::fixed << std::setprecision(4) << trade.price << ","
             << trade.size << ","
             << trade.pnl << ","
             << trade.position_id << "\n";
    }

    std::cout << "Wrote trades CSV to: " << output_path << std::endl;
}

void BacktestResultWriter::write_positions_csv(const std::vector<PositionRecord>& positions,
                                              const std::string& output_path) {
    std::ofstream file(output_path);
    if (!file.is_open()) {
        std::cerr << "Failed to write positions CSV to: " << output_path << std::endl;
        return;
    }

    // Header
    file << "position_id,entry_time,exit_time,duration_ms,token_id,entry_price,exit_price,size,pnl,exit_reason\n";

    // Data
    for (const auto& pos : positions) {
        file << pos.position_id << ","
             << pos.entry_time_ms << ","
             << pos.exit_time_ms << ","
             << (pos.exit_time_ms - pos.entry_time_ms) << ","
             << pos.token_id << ","
             << std::fixed << std::setprecision(4) << pos.entry_price << ","
             << pos.exit_price << ","
             << pos.size << ","
             << pos.pnl << ","
             << pos.exit_reason << "\n";
    }

    std::cout << "Wrote positions CSV to: " << output_path << std::endl;
}

void BacktestResultWriter::write_equity_curve_csv(const std::vector<double>& equity_curve,
                                                 const std::string& output_path) {
    std::ofstream file(output_path);
    if (!file.is_open()) {
        std::cerr << "Failed to write equity curve CSV to: " << output_path << std::endl;
        return;
    }

    // Header
    file << "step,equity\n";

    // Data
    for (size_t i = 0; i < equity_curve.size(); ++i) {
        file << i << "," << std::fixed << std::setprecision(2) << equity_curve[i] << "\n";
    }

    std::cout << "Wrote equity curve CSV to: " << output_path << std::endl;
}

void BacktestResultWriter::write_all(const BacktestResult& result,
                                    const std::string& output_dir) {
    ensure_directory_exists(output_dir);

    std::string base_path = output_dir;
    if (base_path.back() != '/') {
        base_path += '/';
    }

    write_json(result, base_path + "summary.json");
    write_trades_csv(result.trades, base_path + "trades.csv");
    write_positions_csv(result.positions, base_path + "positions.csv");
    write_equity_curve_csv(result.equity_curve, base_path + "equity_curve.csv");

    std::cout << "\nAll results saved to: " << output_dir << std::endl;
}

void BacktestResultWriter::ensure_directory_exists(const std::string& path) {
    mkdir(path.c_str(), 0755);
}

std::string BacktestResultWriter::format_timestamp(uint64_t timestamp_ms) {
    time_t seconds = timestamp_ms / 1000;
    struct tm* timeinfo = localtime(&seconds);

    char buffer[80];
    strftime(buffer, sizeof(buffer), "%Y-%m-%d %H:%M:%S", timeinfo);

    return std::string(buffer);
}

std::string BacktestResultWriter::format_duration(double duration_ms) {
    std::stringstream ss;

    if (duration_ms < 1000) {
        ss << std::fixed << std::setprecision(0) << duration_ms << "ms";
    } else if (duration_ms < 60000) {
        ss << std::fixed << std::setprecision(1) << (duration_ms / 1000.0) << "s";
    } else if (duration_ms < 3600000) {
        ss << std::fixed << std::setprecision(1) << (duration_ms / 60000.0) << "min";
    } else {
        ss << std::fixed << std::setprecision(2) << (duration_ms / 3600000.0) << "h";
    }

    return ss.str();
}

} // namespace backtest
