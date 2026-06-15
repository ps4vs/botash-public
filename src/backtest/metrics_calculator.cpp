#include "backtest/metrics_calculator.hpp"
#include <cmath>
#include <algorithm>
#include <numeric>
#include <iostream>

namespace backtest {

PerformanceMetrics MetricsCalculator::calculate(
    const std::vector<TradeRecord>&,
    const std::vector<PositionRecord>& positions,
    const std::vector<double>& equity_curve,
    double initial_capital)
{
    PerformanceMetrics metrics;

    if (positions.empty()) {
        return metrics;  // No positions, return empty metrics
    }

    // Calculate P&L
    metrics.total_pnl = 0.0;
    for (const auto& pos : positions) {
        metrics.total_pnl += pos.pnl;
    }
    metrics.total_return_pct = (metrics.total_pnl / initial_capital) * 100.0;

    // Calculate returns for risk-adjusted metrics
    auto returns = calculate_returns(equity_curve);

    if (!returns.empty()) {
        // Sharpe and Sortino ratios
        // Note: For intraday trading, we don't annualize
        metrics.sharpe_ratio = calculate_sharpe_ratio(returns);
        metrics.sortino_ratio = calculate_sortino_ratio(returns);
    }

    // Drawdown
    if (!equity_curve.empty()) {
        metrics.max_drawdown = calculate_max_drawdown(equity_curve);
        metrics.max_drawdown_pct = calculate_max_drawdown_pct(equity_curve);
    }

    // Win rate and profit factor
    metrics.total_trades = positions.size();
    metrics.winning_trades = std::count_if(positions.begin(), positions.end(),
        [](const PositionRecord& p) { return p.pnl > 0.0; });

    metrics.win_rate = metrics.total_trades > 0
        ? static_cast<double>(metrics.winning_trades) / metrics.total_trades
        : 0.0;

    auto [avg_win, avg_loss, profit_factor] = calculate_win_loss_stats(positions);
    metrics.avg_win = avg_win;
    metrics.avg_loss = avg_loss;
    metrics.profit_factor = profit_factor;

    // Timing statistics
    if (!positions.empty()) {
        double total_duration = 0.0;
        for (const auto& pos : positions) {
            total_duration += (pos.exit_time_ms - pos.entry_time_ms);
        }
        metrics.avg_position_duration_ms = total_duration / positions.size();
    }

    return metrics;
}

std::vector<double> MetricsCalculator::calculate_returns(
    const std::vector<double>& equity_curve)
{
    std::vector<double> returns;
    if (equity_curve.size() < 2) return returns;

    returns.reserve(equity_curve.size() - 1);

    for (size_t i = 1; i < equity_curve.size(); ++i) {
        if (equity_curve[i - 1] > 0.0) {
            double ret = (equity_curve[i] - equity_curve[i - 1]) / equity_curve[i - 1];
            returns.push_back(ret);
        }
    }

    return returns;
}

double MetricsCalculator::calculate_sharpe_ratio(
    const std::vector<double>& returns,
    double annualization_factor)
{
    if (returns.empty()) return 0.0;

    double mean_return = mean(returns);
    double std_return = stddev(returns, mean_return);

    if (std_return == 0.0) return 0.0;

    return (mean_return / std_return) * annualization_factor;
}

double MetricsCalculator::calculate_sortino_ratio(
    const std::vector<double>& returns,
    double annualization_factor)
{
    if (returns.empty()) return 0.0;

    double mean_return = mean(returns);
    double downside_dev = downside_deviation(returns);

    if (downside_dev == 0.0) return 0.0;

    return (mean_return / downside_dev) * annualization_factor;
}

double MetricsCalculator::calculate_max_drawdown(
    const std::vector<double>& equity_curve)
{
    if (equity_curve.empty()) return 0.0;

    double peak = equity_curve[0];
    double max_dd = 0.0;

    for (double value : equity_curve) {
        if (value > peak) {
            peak = value;
        }
        double drawdown = peak - value;
        if (drawdown > max_dd) {
            max_dd = drawdown;
        }
    }

    return max_dd;
}

double MetricsCalculator::calculate_max_drawdown_pct(
    const std::vector<double>& equity_curve)
{
    if (equity_curve.empty()) return 0.0;

    double peak = equity_curve[0];
    double max_dd_pct = 0.0;

    for (double value : equity_curve) {
        if (value > peak) {
            peak = value;
        }
        if (peak > 0.0) {
            double dd_pct = (peak - value) / peak;
            if (dd_pct > max_dd_pct) {
                max_dd_pct = dd_pct;
            }
        }
    }

    return max_dd_pct;
}

std::tuple<double, double, double> MetricsCalculator::calculate_win_loss_stats(
    const std::vector<PositionRecord>& positions)
{
    double total_wins = 0.0;
    double total_losses = 0.0;
    size_t num_wins = 0;
    size_t num_losses = 0;

    for (const auto& pos : positions) {
        if (pos.pnl > 0.0) {
            total_wins += pos.pnl;
            num_wins++;
        } else if (pos.pnl < 0.0) {
            total_losses += std::abs(pos.pnl);
            num_losses++;
        }
    }

    double avg_win = num_wins > 0 ? total_wins / num_wins : 0.0;
    double avg_loss = num_losses > 0 ? total_losses / num_losses : 0.0;
    double profit_factor = total_losses > 0.0 ? total_wins / total_losses : 0.0;

    return {avg_win, avg_loss, profit_factor};
}

double MetricsCalculator::mean(const std::vector<double>& values) {
    if (values.empty()) return 0.0;
    return std::accumulate(values.begin(), values.end(), 0.0) / values.size();
}

double MetricsCalculator::stddev(const std::vector<double>& values, double mean_val) {
    if (values.size() < 2) return 0.0;

    double sum_sq_diff = 0.0;
    for (double val : values) {
        double diff = val - mean_val;
        sum_sq_diff += diff * diff;
    }

    return std::sqrt(sum_sq_diff / (values.size() - 1));
}

double MetricsCalculator::downside_deviation(const std::vector<double>& returns) {
    if (returns.empty()) return 0.0;

    double sum_sq_downside = 0.0;
    size_t count = 0;

    for (double ret : returns) {
        if (ret < 0.0) {
            sum_sq_downside += ret * ret;
            count++;
        }
    }

    if (count == 0) return 0.0;

    return std::sqrt(sum_sq_downside / count);
}

} // namespace backtest
