#pragma once

#include "backtest_types.hpp"
#include <string>
#include <fstream>

namespace backtest {

/**
 * BacktestResultWriter - Handles output of backtest results
 */
class BacktestResultWriter {
public:
    /**
     * Write result to terminal (summary view)
     */
    static void write_terminal_summary(const BacktestResult& result);

    /**
     * Write complete result to JSON file
     * @param result Backtest result
     * @param output_path Path to output file
     */
    static void write_json(const BacktestResult& result, const std::string& output_path);

    /**
     * Write trades to CSV file
     * @param trades Trade records
     * @param output_path Path to output file
     */
    static void write_trades_csv(const std::vector<TradeRecord>& trades,
                                 const std::string& output_path);

    /**
     * Write positions to CSV file
     * @param positions Position records
     * @param output_path Path to output file
     */
    static void write_positions_csv(const std::vector<PositionRecord>& positions,
                                    const std::string& output_path);

    /**
     * Write equity curve to CSV file
     * @param equity_curve Equity values over time
     * @param output_path Path to output file
     */
    static void write_equity_curve_csv(const std::vector<double>& equity_curve,
                                      const std::string& output_path);

    /**
     * Write all outputs (JSON + CSVs)
     * @param result Backtest result
     * @param output_dir Directory for output files
     */
    static void write_all(const BacktestResult& result, const std::string& output_dir);

private:
    static void ensure_directory_exists(const std::string& path);
    static std::string format_timestamp(uint64_t timestamp_ms);
    static std::string format_duration(double duration_ms);
};

} // namespace backtest
