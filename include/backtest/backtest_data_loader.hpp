#pragma once

#include "backtest_types.hpp"
#include <string>
#include <vector>

namespace backtest {

/**
 * BacktestDataLoader - Loads and validates historical market data
 *
 * Reads JSONL files produced by DataRecorder and converts them
 * into MarketEvent objects for replay.
 */
class BacktestDataLoader {
public:
    /**
     * Constructor
     * @param data_path Path to JSONL events file
     */
    explicit BacktestDataLoader(const std::string& data_path);

    /**
     * Load and parse the data file
     * @throws std::runtime_error on parsing or validation errors
     */
    void load();

    /**
     * Get loaded events (chronologically sorted)
     */
    const std::vector<MarketEvent>& get_events() const { return events_; }

    /**
     * Get metadata extracted from events
     */
    const BacktestMetadata& get_metadata() const { return metadata_; }

    /**
     * Check if data is loaded
     */
    bool is_loaded() const { return loaded_; }

private:
    std::string data_path_;
    std::vector<MarketEvent> events_;
    BacktestMetadata metadata_;
    bool loaded_;

    void parse_jsonl_file();
    void validate_events();
    void extract_metadata();
    MarketEvent parse_event(const nlohmann::json& json);
};

} // namespace backtest
