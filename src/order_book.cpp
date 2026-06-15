/**
 * @file order_book.cpp
 * @brief Implementation of OrderBook class
 */

#include "order_book.hpp"
#include "logger.hpp"
#include <cstdlib>  // For std::strtod

OrderBook::OrderBook(const std::string& asset_id)
    : asset_id_(asset_id)
    , hash_("")
    , last_update_time_(0)
    , update_count_(0)
{
    // std::map doesn't have reserve(), but the default allocator
    // handles small sizes efficiently
}

void OrderBook::apply_snapshot(
    const nlohmann::json& bids_json,
    const nlohmann::json& asks_json,
    const std::string& hash,
    uint64_t timestamp
) {
    // Clear existing data
    bids_.clear();
    asks_.clear();

    // Parse bids (BUY side)
    for (const auto& level : bids_json) {
        double price = parse_price(level["price"].get<std::string>());
        double size = parse_price(level["size"].get<std::string>());
        bids_[price] = size;
    }

    // Parse asks (SELL side)
    for (const auto& level : asks_json) {
        double price = parse_price(level["price"].get<std::string>());
        double size = parse_price(level["size"].get<std::string>());
        asks_[price] = size;
    }

    // Update metadata
    hash_ = hash;
    last_update_time_ = timestamp;
    update_count_++;

    // Record initial price for momentum calculation
    if (is_valid()) {
        price_history_.push_back({timestamp, get_best_ask()});
        // Record price and depth for VWAP calculation
        price_depth_history_.push_back({timestamp, get_best_ask(), get_best_ask_size()});
    }

    LOG_MARKET_INFO("[BOOK_SNAPSHOT] Asset: {}... | Bids: {} levels | Asks: {} levels | Best: ${} / ${}",
              asset_id_.substr(0, 8), bids_.size(), asks_.size(), get_best_bid(), get_best_ask());
}

void OrderBook::apply_delta(
    double price,
    double size,
    const std::string& side,
    uint64_t timestamp
) {
    // Handle BUY and SELL sides separately (can't use ternary due to different map types)
    if (side == "BUY") {
        if (size == 0.0) {
            bids_.erase(price);
        } else {
            bids_[price] = size;
        }
    } else {  // SELL
        if (size == 0.0) {
            asks_.erase(price);
        } else {
            asks_[price] = size;
        }
    }

    // Update metadata
    last_update_time_ = timestamp;
    update_count_++;

    // Record price for momentum calculation (track best ask)
    if (is_valid()) {
        price_history_.push_back({timestamp, get_best_ask()});
        // Record price and depth for VWAP calculation
        price_depth_history_.push_back({timestamp, get_best_ask(), get_best_ask_size()});

        // Trim old history (keep last 2 minutes)
        if (price_history_.size() > MAX_PRICE_HISTORY) {
            price_history_.pop_front();
        }
        if (price_depth_history_.size() > MAX_PRICE_HISTORY) {
            price_depth_history_.pop_front();
        }
    }

    // Optional: Log significant changes (commented out for performance)
    // if (size == 0.0) {
    //     std::cout << "[BOOK_DELTA] Level removed: " << side
    //               << " @ $" << price << std::endl;
    // } else if (price == get_best_bid() || price == get_best_ask()) {
    //     std::cout << "[BOOK_DELTA] Best price updated: " << side
    //               << " @ $" << price << " (" << size << ")" << std::endl;
    // }
}

std::pair<double, double> OrderBook::get_depth(int num_levels) const {
    double bid_depth = 0.0;
    double ask_depth = 0.0;

    // If num_levels <= 0, calculate total depth across all levels
    int bid_limit = (num_levels <= 0) ? bids_.size() : num_levels;
    int ask_limit = (num_levels <= 0) ? asks_.size() : num_levels;

    // Aggregate bid liquidity (top N levels)
    int count = 0;
    for (const auto& [price, size] : bids_) {
        if (count >= bid_limit) break;
        bid_depth += size;
        count++;
    }

    // Aggregate ask liquidity (top N levels)
    count = 0;
    for (const auto& [price, size] : asks_) {
        if (count >= ask_limit) break;
        ask_depth += size;
        count++;
    }

    return {bid_depth, ask_depth};
}

void OrderBook::print_top_n(int n) const {
    LOG_MARKET_INFO("\n=== Order Book: {}... ===", asset_id_.substr(0, 12));

    // If n <= 0, print all levels
    int ask_limit = (n <= 0) ? asks_.size() : n;
    int bid_limit = (n <= 0) ? bids_.size() : n;

    // Print asks in reverse (highest to lowest)
    std::vector<std::pair<double, double>> ask_levels;
    int count = 0;
    for (const auto& [price, size] : asks_) {
        if (count >= ask_limit) break;
        ask_levels.push_back({price, size});
        count++;
    }

    // Display asks from top to bottom
    for (auto it = ask_levels.rbegin(); it != ask_levels.rend(); ++it) {
        LOG_MARKET_INFO("           ASK  ${:.6f}  @  {:.6f}", it->first, it->second);
    }

    LOG_MARKET_INFO("        -------- SPREAD: ${:.6f} ({:.2f} bps) --------", get_spread(), get_spread_bps());

    // Print bids (highest to lowest)
    count = 0;
    for (const auto& [price, size] : bids_) {
        if (count >= bid_limit) break;
        LOG_MARKET_INFO("           BID  ${:.6f}  @  {:.6f}", price, size);
        count++;
    }

    auto [bid_depth, ask_depth] = get_depth(n);
    LOG_MARKET_INFO("\nDepth (top {} levels): Bid={:.6f} | Ask={:.6f}", n, bid_depth, ask_depth);
    LOG_MARKET_INFO("Levels: {} bids, {} asks", bids_.size(), asks_.size());
    LOG_MARKET_INFO("Updates: {}", update_count_);
    LOG_MARKET_INFO("=================================\n");
}

double OrderBook::get_price_momentum(int window_seconds) const {
    if (price_history_.size() < 2) {
        return 0.0;  // Not enough data
    }

    uint64_t current_time = price_history_.back().first;
    double current_price = price_history_.back().second;

    uint64_t window_ms = static_cast<uint64_t>(window_seconds) * 1000;
    uint64_t target_time = current_time - window_ms;

    // Find the price closest to target_time (search backwards)
    double old_price = current_price;
    bool found_old = false;
    for (auto it = price_history_.rbegin(); it != price_history_.rend(); ++it) {
        if (it->first <= target_time) {
            old_price = it->second;
            found_old = true;
            break;
        }
    }

    if (!found_old || old_price == 0.0) {
        return 0.0;  // Not enough historical data or invalid price
    }

    // Calculate percentage change
    return ((current_price - old_price) / old_price) * 100.0;
}

double OrderBook::get_price_acceleration(int window_seconds) const {
    if (price_history_.size() < 3) {
        return 0.0;  // Need at least 3 points for acceleration
    }

    uint64_t current_time = price_history_.back().first;

    // Split window in half to measure velocity change
    int half_window = window_seconds / 2;
    uint64_t mid_time = current_time - (half_window * 1000);
    uint64_t old_time = current_time - (window_seconds * 1000);

    // Find prices at three points: old, mid, current
    double current_price = price_history_.back().second;
    double mid_price = current_price;
    double old_price = current_price;

    bool found_mid = false;
    bool found_old = false;

    for (auto it = price_history_.rbegin(); it != price_history_.rend(); ++it) {
        if (!found_mid && it->first <= mid_time) {
            mid_price = it->second;
            found_mid = true;
        }
        if (!found_old && it->first <= old_time) {
            old_price = it->second;
            found_old = true;
            break;
        }
    }

    if (!found_mid || !found_old || old_price == 0.0 || mid_price == 0.0) {
        return 0.0;
    }

    // Calculate velocity for first half (old → mid)
    double velocity_1 = ((mid_price - old_price) / old_price) * 100.0;

    // Calculate velocity for second half (mid → current)
    double velocity_2 = ((current_price - mid_price) / mid_price) * 100.0;

    // Acceleration = change in velocity per second
    // (velocity_2 - velocity_1) / half_window
    return (velocity_2 - velocity_1) / static_cast<double>(half_window);
}

double OrderBook::get_moving_average(int window_seconds) const {
    if (price_history_.empty()) {
        return 0.0;  // No data
    }

    uint64_t current_time = price_history_.back().first;
    uint64_t window_ms = static_cast<uint64_t>(window_seconds) * 1000;
    uint64_t target_time = current_time - window_ms;

    // Calculate average of all prices within the window
    double sum = 0.0;
    int count = 0;

    for (auto it = price_history_.rbegin(); it != price_history_.rend(); ++it) {
        if (it->first >= target_time) {
            sum += it->second;
            count++;
        } else {
            break;  // Older than window, stop searching
        }
    }

    if (count == 0) {
        return 0.0;  // Not enough data in window
    }

    return sum / static_cast<double>(count);
}

double OrderBook::get_ema(int window_seconds) const {
    if (price_history_.size() < 2) {
        return 0.0;
    }

    // Calculate smoothing factor: alpha = 2 / (N + 1)
    // For 10-second window with ~1 update/sec, N ≈ 10
    double alpha = 2.0 / (static_cast<double>(window_seconds) + 1.0);

    uint64_t current_time = price_history_.back().first;
    uint64_t window_ms = static_cast<uint64_t>(window_seconds) * 1000;
    uint64_t target_time = current_time - window_ms;

    // Initialize EMA with oldest price in window
    double ema = 0.0;
    bool initialized = false;

    // Iterate forward through window calculating EMA
    for (auto it = price_history_.rbegin(); it != price_history_.rend(); ++it) {
        if (it->first >= target_time) {
            if (!initialized) {
                ema = it->second;
                initialized = true;
            } else {
                ema = alpha * it->second + (1.0 - alpha) * ema;
            }
        }
    }

    return initialized ? ema : 0.0;
}

double OrderBook::get_linear_regression_slope(int window_seconds) const {
    if (price_history_.size() < 3) {
        return 0.0;  // Need at least 3 points for regression
    }

    uint64_t current_time = price_history_.back().first;
    uint64_t window_ms = static_cast<uint64_t>(window_seconds) * 1000;
    uint64_t target_time = current_time - window_ms;

    // Collect data points within window
    std::vector<double> x_values;  // Time offsets in seconds
    std::vector<double> y_values;  // Prices

    for (auto it = price_history_.rbegin(); it != price_history_.rend(); ++it) {
        if (it->first >= target_time) {
            // Convert timestamp to seconds offset from oldest point
            double time_offset = static_cast<double>(it->first - target_time) / 1000.0;
            x_values.push_back(time_offset);
            y_values.push_back(it->second);
        } else {
            break;
        }
    }

    int n = x_values.size();
    if (n < 3) return 0.0;

    // Calculate sums for least squares regression
    double sum_x = 0.0, sum_y = 0.0, sum_xy = 0.0, sum_x2 = 0.0;
    for (int i = 0; i < n; i++) {
        sum_x += x_values[i];
        sum_y += y_values[i];
        sum_xy += x_values[i] * y_values[i];
        sum_x2 += x_values[i] * x_values[i];
    }

    // Slope = (n*sum_xy - sum_x*sum_y) / (n*sum_x2 - sum_x^2)
    double denominator = n * sum_x2 - sum_x * sum_x;
    if (std::abs(denominator) < 1e-10) {
        return 0.0;  // Avoid division by zero
    }

    double slope = (n * sum_xy - sum_x * sum_y) / denominator;
    return slope;  // Returns price change per second
}

double OrderBook::get_price_std_dev(int window_seconds) const {
    if (price_history_.size() < 2) {
        return 0.0;
    }

    uint64_t current_time = price_history_.back().first;
    uint64_t window_ms = static_cast<uint64_t>(window_seconds) * 1000;
    uint64_t target_time = current_time - window_ms;

    // First pass: calculate mean
    double sum = 0.0;
    int count = 0;

    for (auto it = price_history_.rbegin(); it != price_history_.rend(); ++it) {
        if (it->first >= target_time) {
            sum += it->second;
            count++;
        } else {
            break;
        }
    }

    if (count < 2) return 0.0;
    double mean = sum / count;

    // Second pass: calculate variance
    double variance_sum = 0.0;
    for (auto it = price_history_.rbegin(); it != price_history_.rend(); ++it) {
        if (it->first >= target_time) {
            double diff = it->second - mean;
            variance_sum += diff * diff;
        } else {
            break;
        }
    }

    double variance = variance_sum / count;
    return std::sqrt(variance);
}

double OrderBook::get_vwap(int window_seconds) const {
    if (price_depth_history_.empty()) {
        return 0.0;
    }

    uint64_t current_time = price_depth_history_.back().timestamp_ms;
    uint64_t window_ms = static_cast<uint64_t>(window_seconds) * 1000;
    uint64_t target_time = current_time - window_ms;

    double sum_price_volume = 0.0;
    double sum_volume = 0.0;

    for (auto it = price_depth_history_.rbegin(); it != price_depth_history_.rend(); ++it) {
        if (it->timestamp_ms >= target_time) {
            sum_price_volume += it->best_ask * it->best_ask_size;
            sum_volume += it->best_ask_size;
        } else {
            break;
        }
    }

    if (sum_volume == 0.0) {
        return 0.0;  // No volume data
    }

    return sum_price_volume / sum_volume;
}

double OrderBook::parse_price(const std::string& price_str) {
    // Fast string-to-double conversion without locale overhead
    // Using C-style conversion for maximum performance
    return std::strtod(price_str.c_str(), nullptr);

    // Alternative (C++17, even faster but requires from_chars support):
    // double result;
    // auto [ptr, ec] = std::from_chars(price_str.data(),
    //                                   price_str.data() + price_str.size(),
    //                                   result);
    // return (ec == std::errc()) ? result : 0.0;
}