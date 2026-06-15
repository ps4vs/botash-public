/**
 * @file market_utils.hpp
 * @brief Market slug generation and window calculation utilities
 */

#pragma once

#include <string>
#include <ctime>
#include <chrono>
#include "nlohmann/json.hpp"

/**
 * @enum MarketType
 * @brief Supported market duration types
 */
enum class MarketType {
    FIFTEEN_MINUTE,
    ONE_HOUR
};

/**
 * @struct MarketInfo
 * @brief Information about a market window
 */
struct MarketInfo {
    MarketType type;
    std::time_t window_start_utc;     // UTC timestamp of window start
    std::time_t window_end_utc;       // UTC timestamp of window end
    std::string slug;                  // Market slug for API query
    int duration_minutes;              // Window duration in minutes
    int minutes_remaining;             // Minutes until window closes

    // Token IDs (populated after API fetch)
    std::string up_token_id;
    std::string down_token_id;

    // Market metadata
    std::string question;
    std::string market_id;
};

/**
 * @class MarketUtils
 * @brief Utilities for market window calculation and slug generation
 */
class MarketUtils {
public:
    /**
     * @brief Parse market type from command-line argument
     * @param arg Command-line string ("15m", "1h", etc.)
     * @return MarketType enum
     * @throws std::invalid_argument if arg is invalid
     */
    static MarketType parse_market_type(const std::string& arg);

    /**
     * @brief Calculate the current 15-minute window boundary
     * @return UTC timestamp at 15-minute boundary (00, 15, 30, 45)
     */
    static std::time_t get_next_15m_window();

    /**
     * @brief Calculate the current 1-hour window boundary (in ET timezone)
     * @return UTC timestamp at hour boundary (ET timezone aligned)
     */
    static std::time_t get_next_1h_window_et();

    /**
     * @brief Generate market slug for given window and type
     * @param window_start_utc UTC timestamp of window start
     * @param type Market type
     * @return Market slug string
     */
    static std::string generate_slug(std::time_t window_start_utc, MarketType type);

    /**
     * @brief Fetch active market information from Polymarket API
     * @param type Market type to fetch
     * @return MarketInfo structure with all details
     * @throws std::runtime_error if market not found or API fails
     */
    static MarketInfo get_active_market(MarketType type);

    /**
     * @brief Get human-readable market type name
     * @param type Market type
     * @return String like "15 Minute" or "1 Hour"
     */
    static std::string market_type_name(MarketType type);

private:
    /**
     * @brief Generate 15-minute market slug
     * @param window_start_utc UTC timestamp at 15-minute boundary
     * @return Slug in format: btc-updown-15m-{timestamp}
     */
    static std::string generate_15m_slug(std::time_t window_start_utc);

    /**
     * @brief Generate 1-hour market slug
     * @param window_start_utc UTC timestamp at hour boundary
     * @return Slug in format: bitcoin-up-or-down-{month}-{day}-{hour}{am/pm}-et
     */
    static std::string generate_1h_slug(std::time_t window_start_utc);

    /**
     * @brief Convert month number to lowercase name
     * @param month Month number (1-12)
     * @return Month name like "january", "february", etc.
     */
    static const char* get_month_name(int month);

    /**
     * @brief Check if DST (Daylight Saving Time) is active for given date
     * Uses US DST rules: 2nd Sunday in March to 1st Sunday in November
     * @param year Year (e.g., 2026)
     * @param month Month (1-12)
     * @param day Day of month (1-31)
     * @return true if DST is active
     */
    static bool is_dst_active(int year, int month, int day);

    /**
     * @brief Convert UTC time to ET (Eastern Time)
     * @param utc_time UTC time structure
     * @return ET time structure (adjusted for EST/EDT)
     */
    static std::tm utc_to_et(std::time_t utc_timestamp);
};
