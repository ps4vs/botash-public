#pragma once

#include <string>
#include <fstream>
#include <vector>
#include <mutex>
#include <nlohmann/json.hpp>

/**
 * DataRecorder - Captures market events during live/paper trading for backtesting
 *
 * Records market data (book snapshots, price changes) to JSONL files for replay.
 * Uses buffered writes for performance.
 */
class DataRecorder {
public:
    /**
     * Constructor
     * @param market_slug Market identifier for organizing data
     * @param enabled Whether recording is enabled
     * @param base_path Base directory for data storage
     */
    DataRecorder(const std::string& market_slug,
                 bool enabled = true,
                 const std::string& base_path = "backtest_data/");

    ~DataRecorder();

    /**
     * Record a full order book snapshot
     * @param asset_id Token ID (YES or NO)
     * @param bids Array of [price, size] bids
     * @param asks Array of [price, size] asks
     * @param timestamp_ms Timestamp in milliseconds
     */
    void record_book_snapshot(const std::string& asset_id,
                              const nlohmann::json& bids,
                              const nlohmann::json& asks,
                              uint64_t timestamp_ms);

    /**
     * Record a price change event
     * @param asset_id Token ID
     * @param price Changed price level
     * @param size New size at that level (0 = removed)
     * @param side "BUY" or "SELL"
     * @param timestamp_ms Timestamp in milliseconds
     */
    void record_price_change(const std::string& asset_id,
                            double price,
                            double size,
                            const std::string& side,
                            uint64_t timestamp_ms);

    /**
     * Record market metadata (tokens, market info)
     * Should be called once at start
     */
    void record_metadata(const std::string& market_slug,
                        const std::string& yes_token_id,
                        const std::string& no_token_id);

    /**
     * Start recording (opens file)
     */
    void start_recording();

    /**
     * Stop recording and close file
     */
    void stop_recording();

    /**
     * Flush buffered events to disk
     * Called automatically every N events or on stop
     */
    void flush();

    /**
     * Check if recording is enabled
     */
    bool is_enabled() const { return enabled_; }

private:
    std::string market_slug_;
    std::string output_path_;
    std::string base_path_;
    bool enabled_;
    bool is_recording_;

    std::ofstream file_stream_;
    std::vector<nlohmann::json> buffer_;
    std::mutex mutex_;

    static constexpr size_t BUFFER_SIZE = 100;  // Flush every 100 events

    void write_event(const nlohmann::json& event);
    void ensure_directory_exists();
};
