#include "backtest/backtest_engine.hpp"
#include "backtest/backtest_result.hpp"
#include "strategy_factory.hpp"
#include "config.hpp"
#include <iostream>
#include <fstream>

/**
 * Backtest executable - Runs historical backtests
 *
 * Usage:
 *   ./backtest <config_file>
 *
 * Example:
 *   ./backtest config/backtest_config.json
 */

nlohmann::json load_config(const std::string& config_path) {
    std::ifstream file(config_path);
    if (!file.is_open()) {
        throw std::runtime_error("Failed to open config file: " + config_path);
    }

    nlohmann::json config;
    file >> config;
    return config;
}

backtest::BacktestEngine::Config parse_backtest_config(const nlohmann::json& json) {
    backtest::BacktestEngine::Config config;

    if (json.contains("capital")) {
        config.initial_capital = json["capital"].value("initial_capital", 1000.0);
        config.enforce_capital_limits = json["capital"].value("enforce_limits", true);
    }

    if (json.contains("simulation")) {
        auto& sim = json["simulation"];
        config.fill_config.use_realistic_fills = sim.value("use_realistic_fills", true);
        config.fill_config.slippage_bps = sim.value("slippage_bps", 0.0);
        config.fill_config.fill_delay_ms = sim.value("fill_delay_ms", 50);
        config.fill_config.allow_partial_fills = sim.value("allow_partial_fills", true);
    }

    if (json.contains("output")) {
        config.output_dir = json["output"].value("directory", "backtest_results/");
        config.verbose_logging = json["output"].value("verbose", false);
    }

    if (json.contains("strategy")) {
        config.position_size = json["strategy"].value("position_size", 5.0);
    }

    return config;
}

std::pair<std::string, StrategyConfig> parse_strategy_config(const nlohmann::json& json) {
    std::string strategy_type = "momentum";
    StrategyConfig config;

    if (json.contains("strategy")) {
        auto& strategy_json = json["strategy"];

        strategy_type = strategy_json.value("type", "momentum");
        config.position_size = strategy_json.value("position_size", 5.0);
        config.take_profit_ticks = strategy_json.value("take_profit_ticks", 9);
        config.stop_loss_ticks = strategy_json.value("stop_loss_ticks", 5);
        config.stop_loss_delay_ms = strategy_json.value("stop_loss_delay_ms", 5000);
        config.fee_percentage = strategy_json.value("fee_percentage", 0.0);
    }

    return {strategy_type, config};
}

int main(int argc, char* argv[]) {
    try {
        // Parse command line arguments
        if (argc < 2) {
            std::cerr << "Usage: " << argv[0] << " <config_file>" << std::endl;
            std::cerr << "Example: " << argv[0] << " config/backtest_config.json" << std::endl;
            return 1;
        }

        std::string config_path = argv[1];

        // Load configuration
        std::cout << "Loading configuration from: " << config_path << std::endl;
        auto json_config = load_config(config_path);

        // Parse backtest config
        auto backtest_config = parse_backtest_config(json_config);
        auto [strategy_type, strategy_config] = parse_strategy_config(json_config);

        // Get data path
        std::string data_path = json_config.value("data_path", "");
        if (data_path.empty()) {
            std::cerr << "Error: data_path not specified in config" << std::endl;
            return 1;
        }

        std::cout << "Data path: " << data_path << std::endl;
        std::cout << "Strategy: " << strategy_type << std::endl;
        std::cout << "Initial capital: $" << backtest_config.initial_capital << std::endl;
        std::cout << std::endl;

        // Create strategy
        auto strategy = StrategyFactory::create(
            StrategyFactory::parse_strategy_name(strategy_type),
            strategy_config
        );
        if (!strategy) {
            std::cerr << "Error: Failed to create strategy" << std::endl;
            return 1;
        }

        // Create and run backtest engine
        backtest::BacktestEngine engine(data_path, strategy.get(), backtest_config);
        auto result = engine.run();

        std::cout << std::endl;

        // Display results
        backtest::BacktestResultWriter::write_terminal_summary(result);

        // Save results to files
        if (json_config.contains("output") &&
            json_config["output"].value("save_results", true)) {

            backtest::BacktestResultWriter::write_all(result, backtest_config.output_dir);
        }

        // Return exit code based on profitability
        return (result.metrics.total_pnl > 0.0) ? 0 : 1;

    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << std::endl;
        return 1;
    }
}
