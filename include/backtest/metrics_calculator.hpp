#pragma once

#include "backtest_types.hpp"
#include <vector>

namespace backtest {

/**
 * MetricsCalculator - Computes performance metrics from backtest results
 */
class MetricsCalculator {
public:
    /**
     * Calculate comprehensive performance metrics
     * @param trades All trades executed
     * @param positions All positions taken
     * @param equity_curve Capital over time
     * @param initial_capital Starting capital
     * @return Complete performance metrics
     */
    static PerformanceMetrics calculate(
        const std::vector<TradeRecord>& trades,
        const std::vector<PositionRecord>& positions,
        const std::vector<double>& equity_curve,
        double initial_capital);

private:
    /**
     * Calculate Sharpe ratio from returns
     * @param returns Series of returns
     * @param annualization_factor Factor to annualize (e.g., sqrt(252) for daily)
     * @return Sharpe ratio
     */
    static double calculate_sharpe_ratio(
        const std::vector<double>& returns,
        double annualization_factor = 1.0);

    /**
     * Calculate Sortino ratio (uses only downside volatility)
     * @param returns Series of returns
     * @param annualization_factor Factor to annualize
     * @return Sortino ratio
     */
    static double calculate_sortino_ratio(
        const std::vector<double>& returns,
        double annualization_factor = 1.0);

    /**
     * Calculate maximum drawdown from equity curve
     * @param equity_curve Capital over time
     * @return Max drawdown (absolute value)
     */
    static double calculate_max_drawdown(const std::vector<double>& equity_curve);

    /**
     * Calculate maximum drawdown percentage
     * @param equity_curve Capital over time
     * @return Max drawdown percentage (0.0 to 1.0)
     */
    static double calculate_max_drawdown_pct(const std::vector<double>& equity_curve);

    /**
     * Calculate win/loss statistics
     * @param positions All positions
     * @return {avg_win, avg_loss, profit_factor}
     */
    static std::tuple<double, double, double> calculate_win_loss_stats(
        const std::vector<PositionRecord>& positions);

    /**
     * Calculate returns from equity curve
     */
    static std::vector<double> calculate_returns(const std::vector<double>& equity_curve);

    /**
     * Calculate mean of a series
     */
    static double mean(const std::vector<double>& values);

    /**
     * Calculate standard deviation
     */
    static double stddev(const std::vector<double>& values, double mean_val);

    /**
     * Calculate downside deviation (only negative returns)
     */
    static double downside_deviation(const std::vector<double>& returns);
};

} // namespace backtest
