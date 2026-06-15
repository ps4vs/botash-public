#include "backtest/backtest_data_loader.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <algorithm>

namespace backtest {

BacktestDataLoader::BacktestDataLoader(const std::string& data_path)
    : data_path_(data_path)
    , loaded_(false)
{
}

void BacktestDataLoader::load() {
    if (loaded_) {
        std::cout << "Data already loaded" << std::endl;
        return;
    }

    std::cout << "Loading backtest data from: " << data_path_ << std::endl;

    parse_jsonl_file();
    validate_events();
    extract_metadata();

    loaded_ = true;

    std::cout << "Loaded " << events_.size() << " events" << std::endl;
    std::cout << "Time range: " << metadata_.start_time_ms
              << " - " << metadata_.end_time_ms
              << " (" << (metadata_.end_time_ms - metadata_.start_time_ms) / 1000.0 << "s)"
              << std::endl;
}

void BacktestDataLoader::parse_jsonl_file() {
    std::ifstream file(data_path_);
    if (!file.is_open()) {
        throw std::runtime_error("Failed to open data file: " + data_path_);
    }

    std::string line;
    size_t line_num = 0;

    while (std::getline(file, line)) {
        line_num++;

        if (line.empty()) continue;

        try {
            nlohmann::json json = nlohmann::json::parse(line);
            MarketEvent event = parse_event(json);
            events_.push_back(event);
        } catch (const std::exception& e) {
            std::cerr << "Warning: Failed to parse line " << line_num
                      << ": " << e.what() << std::endl;
            // Continue parsing other lines
        }
    }

    if (events_.empty()) {
        throw std::runtime_error("No valid events found in data file");
    }
}

MarketEvent BacktestDataLoader::parse_event(const nlohmann::json& json) {
    std::string event_type = json.at("event");
    uint64_t timestamp = json.at("ts");

    MarketEvent::Type type;
    if (event_type == "book") {
        type = MarketEvent::BOOK_SNAPSHOT;
    } else if (event_type == "price_change") {
        type = MarketEvent::PRICE_CHANGE;
    } else if (event_type == "metadata") {
        type = MarketEvent::METADATA;
    } else {
        throw std::runtime_error("Unknown event type: " + event_type);
    }

    return MarketEvent(type, timestamp, json);
}

void BacktestDataLoader::validate_events() {
    if (events_.empty()) return;

    // Sort events by timestamp (should already be sorted, but ensure)
    std::sort(events_.begin(), events_.end(),
        [](const MarketEvent& a, const MarketEvent& b) {
            return a.timestamp_ms < b.timestamp_ms;
        });

    // Check chronological order and validity
    uint64_t prev_time = 0;
    size_t gaps = 0;

    for (size_t i = 0; i < events_.size(); ++i) {
        const auto& event = events_[i];

        // Check timestamps are non-decreasing
        if (event.timestamp_ms < prev_time) {
            std::cerr << "Warning: Event " << i << " has timestamp "
                      << event.timestamp_ms << " before previous " << prev_time
                      << std::endl;
        }

        // Check for large time gaps (> 10 seconds)
        if (prev_time > 0 && event.timestamp_ms - prev_time > 10000) {
            gaps++;
        }

        // Validate prices and sizes
        if (event.type == MarketEvent::PRICE_CHANGE) {
            double price = event.data.value("price", -1.0);
            double size = event.data.value("size", -1.0);

            if (price < 0.0 || price > 1.0) {
                std::cerr << "Warning: Invalid price " << price << " at event " << i << std::endl;
            }
            if (size < 0.0) {
                std::cerr << "Warning: Negative size " << size << " at event " << i << std::endl;
            }
        }

        prev_time = event.timestamp_ms;
    }

    if (gaps > 0) {
        std::cout << "Warning: Found " << gaps << " time gaps > 10 seconds" << std::endl;
    }
}

void BacktestDataLoader::extract_metadata() {
    if (events_.empty()) return;

    // Find metadata event
    for (const auto& event : events_) {
        if (event.type == MarketEvent::METADATA) {
            metadata_.market_slug = event.data.value("market_slug", "");
            metadata_.yes_token_id = event.data.value("yes_token", "");
            metadata_.no_token_id = event.data.value("no_token", "");
            break;
        }
    }

    // Extract time range from non-metadata events
    bool found_start = false;
    for (const auto& event : events_) {
        if (event.type != MarketEvent::METADATA) {
            if (!found_start) {
                metadata_.start_time_ms = event.timestamp_ms;
                found_start = true;
            }
            metadata_.end_time_ms = event.timestamp_ms;
        }
    }

    metadata_.total_events = events_.size();
}

} // namespace backtest
