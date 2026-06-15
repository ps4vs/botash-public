#include "data_recorder.hpp"
#include <iostream>
#include <sstream>
#include <sys/stat.h>
#include <sys/types.h>
#include <chrono>
#include <iomanip>

DataRecorder::DataRecorder(const std::string& market_slug,
                           bool enabled,
                           const std::string& base_path)
    : market_slug_(market_slug)
    , base_path_(base_path)
    , enabled_(enabled)
    , is_recording_(false)
{
    if (enabled_) {
        ensure_directory_exists();

        // Create timestamped filename
        auto now = std::chrono::system_clock::now();
        auto time_t = std::chrono::system_clock::to_time_t(now);
        std::stringstream ss;
        ss << base_path_ << market_slug_ << "/events_"
           << std::put_time(std::localtime(&time_t), "%Y%m%d_%H%M%S")
           << ".jsonl";
        output_path_ = ss.str();

        buffer_.reserve(BUFFER_SIZE);
    }
}

DataRecorder::~DataRecorder() {
    if (is_recording_) {
        stop_recording();
    }
}

void DataRecorder::ensure_directory_exists() {
    std::string dir_path = base_path_ + market_slug_;

    // Create base directory
    mkdir(base_path_.c_str(), 0755);

    // Create market-specific directory
    mkdir(dir_path.c_str(), 0755);
}

void DataRecorder::start_recording() {
    if (!enabled_) return;

    std::lock_guard<std::mutex> lock(mutex_);

    file_stream_.open(output_path_, std::ios::out | std::ios::app);
    if (!file_stream_.is_open()) {
        std::cerr << "Failed to open recording file: " << output_path_ << std::endl;
        enabled_ = false;
        return;
    }

    is_recording_ = true;
    std::cout << "DataRecorder: Recording to " << output_path_ << std::endl;
}

void DataRecorder::stop_recording() {
    if (!enabled_ || !is_recording_) return;

    std::lock_guard<std::mutex> lock(mutex_);

    flush();

    if (file_stream_.is_open()) {
        file_stream_.close();
    }

    is_recording_ = false;
    std::cout << "DataRecorder: Stopped recording" << std::endl;
}

void DataRecorder::write_event(const nlohmann::json& event) {
    if (!enabled_ || !is_recording_) return;

    std::lock_guard<std::mutex> lock(mutex_);

    buffer_.push_back(event);

    if (buffer_.size() >= BUFFER_SIZE) {
        flush();
    }
}

void DataRecorder::flush() {
    if (buffer_.empty() || !file_stream_.is_open()) return;

    for (const auto& event : buffer_) {
        file_stream_ << event.dump() << "\n";
    }

    file_stream_.flush();
    buffer_.clear();
}

void DataRecorder::record_book_snapshot(const std::string& asset_id,
                                       const nlohmann::json& bids,
                                       const nlohmann::json& asks,
                                       uint64_t timestamp_ms) {
    if (!enabled_) return;

    nlohmann::json event = {
        {"event", "book"},
        {"ts", timestamp_ms},
        {"asset", asset_id},
        {"bids", bids},
        {"asks", asks}
    };

    write_event(event);
}

void DataRecorder::record_price_change(const std::string& asset_id,
                                      double price,
                                      double size,
                                      const std::string& side,
                                      uint64_t timestamp_ms) {
    if (!enabled_) return;

    nlohmann::json event = {
        {"event", "price_change"},
        {"ts", timestamp_ms},
        {"asset", asset_id},
        {"price", price},
        {"size", size},
        {"side", side}
    };

    write_event(event);
}

void DataRecorder::record_metadata(const std::string& market_slug,
                                  const std::string& yes_token_id,
                                  const std::string& no_token_id) {
    if (!enabled_) return;

    auto now = std::chrono::system_clock::now();
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        now.time_since_epoch()).count();

    nlohmann::json event = {
        {"event", "metadata"},
        {"ts", ms},
        {"market_slug", market_slug},
        {"yes_token", yes_token_id},
        {"no_token", no_token_id}
    };

    write_event(event);
}
