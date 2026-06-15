/**
 * @file market_utils.cpp
 * @brief Implementation of market utilities
 */

#include "market_utils.hpp"
#include "http_client.hpp"
#include "logger.hpp"
#include <sstream>
#include <iomanip>
#include <stdexcept>
#include <cstring>

// Parse market type from command-line argument
MarketType MarketUtils::parse_market_type(const std::string& arg) {
    if (arg == "15m" || arg == "15") {
        return MarketType::FIFTEEN_MINUTE;
    } else if (arg == "1h" || arg == "60m" || arg == "1") {
        return MarketType::ONE_HOUR;
    } else {
        throw std::invalid_argument("Invalid market type: " + arg + " (use: 15m or 1h)");
    }
}

// Get human-readable market type name
std::string MarketUtils::market_type_name(MarketType type) {
    return (type == MarketType::FIFTEEN_MINUTE) ? "15 Minute" : "1 Hour";
}

// Calculate next 15-minute window boundary
std::time_t MarketUtils::get_next_15m_window() {
    auto now = std::chrono::system_clock::now();
    std::time_t now_t = std::chrono::system_clock::to_time_t(now);

    std::tm* utc_time = std::gmtime(&now_t);

    // Round to current 15-minute boundary (00, 15, 30, 45)
    int current_minute = utc_time->tm_min;
    int rounded_minute = (current_minute / 15) * 15;

    if (rounded_minute >= 60) {
        utc_time->tm_hour++;
        utc_time->tm_min = 0;
    } else {
        utc_time->tm_min = rounded_minute;
    }

    utc_time->tm_sec = 0;

    return timegm(utc_time);
}

// Month number to lowercase name
const char* MarketUtils::get_month_name(int month) {
    static const char* months[] = {
        "january", "february", "march", "april", "may", "june",
        "july", "august", "september", "october", "november", "december"
    };
    return (month >= 1 && month <= 12) ? months[month - 1] : "invalid";
}

// Calculate Nth weekday of month (e.g., 2nd Sunday)
// Helper for DST calculation
static int nth_weekday_of_month(int year, int month, int weekday, int n) {
    std::tm tm = {};
    tm.tm_year = year - 1900;
    tm.tm_mon = month - 1;
    tm.tm_mday = 1;
    tm.tm_hour = 0;
    tm.tm_min = 0;
    tm.tm_sec = 0;

    std::time_t first_of_month = timegm(&tm);
    std::tm* first_tm = std::gmtime(&first_of_month);

    // Find first occurrence of target weekday
    int first_weekday = first_tm->tm_wday;
    int days_until_target = (weekday - first_weekday + 7) % 7;
    int first_occurrence = 1 + days_until_target;

    // Calculate Nth occurrence
    return first_occurrence + (n - 1) * 7;
}

// Check if DST is active (US rules)
bool MarketUtils::is_dst_active(int year, int month, int day) {
    // DST starts: 2nd Sunday of March at 2:00 AM
    // DST ends: 1st Sunday of November at 2:00 AM

    if (month < 3 || month > 11) {
        return false;  // January, February, December = no DST
    }

    if (month > 3 && month < 11) {
        return true;   // April through October = DST
    }

    // March: DST starts on 2nd Sunday
    if (month == 3) {
        int dst_start_day = nth_weekday_of_month(year, 3, 0, 2);  // 0 = Sunday
        return day >= dst_start_day;
    }

    // November: DST ends on 1st Sunday
    if (month == 11) {
        int dst_end_day = nth_weekday_of_month(year, 11, 0, 1);
        return day < dst_end_day;
    }

    return false;
}

// Convert UTC to ET (Eastern Time)
std::tm MarketUtils::utc_to_et(std::time_t utc_timestamp) {
    std::tm* utc_tm = std::gmtime(&utc_timestamp);

    int year = utc_tm->tm_year + 1900;
    int month = utc_tm->tm_mon + 1;
    int day = utc_tm->tm_mday;

    // Determine ET offset
    // EST = UTC-5, EDT = UTC-4
    int offset_hours = is_dst_active(year, month, day) ? -4 : -5;

    // Apply offset
    std::time_t et_timestamp = utc_timestamp + (offset_hours * 3600);
    std::tm* et_tm = std::gmtime(&et_timestamp);

    return *et_tm;
}

// Calculate next 1-hour window boundary (ET-aligned)
std::time_t MarketUtils::get_next_1h_window_et() {
    auto now = std::chrono::system_clock::now();
    std::time_t now_utc = std::chrono::system_clock::to_time_t(now);

    // Convert to ET
    std::tm et_time = utc_to_et(now_utc);

    // Round to current hour in ET
    et_time.tm_min = 0;
    et_time.tm_sec = 0;

    // Convert ET time back to UTC timestamp
    // First, get the "fake UTC" timestamp (treating ET as UTC)
    std::time_t et_as_utc = timegm(&et_time);

    // Determine offset for this specific date
    int year = et_time.tm_year + 1900;
    int month = et_time.tm_mon + 1;
    int day = et_time.tm_mday;
    int offset_hours = is_dst_active(year, month, day) ? -4 : -5;

    // Convert back to real UTC
    std::time_t window_start_utc = et_as_utc - (offset_hours * 3600);

    return window_start_utc;
}

// Generate 15-minute market slug
std::string MarketUtils::generate_15m_slug(std::time_t window_start_utc) {
    return "btc-updown-15m-" + std::to_string(window_start_utc);
}

// Generate 1-hour market slug
std::string MarketUtils::generate_1h_slug(std::time_t window_start_utc) {
    // Convert UTC to ET
    std::tm et_time = utc_to_et(window_start_utc);

    // Extract components
    const char* month = get_month_name(et_time.tm_mon + 1);
    int day = et_time.tm_mday;
    int hour_24 = et_time.tm_hour;

    // Convert to 12-hour format
    int hour_12 = (hour_24 == 0) ? 12 : (hour_24 > 12) ? hour_24 - 12 : hour_24;
    const char* am_pm = (hour_24 < 12) ? "am" : "pm";

    // Build slug: bitcoin-up-or-down-january-24-6am-et
    std::ostringstream slug;
    slug << "bitcoin-up-or-down-"
         << month << "-"
         << day << "-"
         << hour_12 << am_pm << "-et";

    return slug.str();
}

// Generate market slug (dispatcher)
std::string MarketUtils::generate_slug(std::time_t window_start_utc, MarketType type) {
    if (type == MarketType::FIFTEEN_MINUTE) {
        return generate_15m_slug(window_start_utc);
    } else {
        return generate_1h_slug(window_start_utc);
    }
}

// Fetch active market from Polymarket API
MarketInfo MarketUtils::get_active_market(MarketType type) {
    MarketInfo info;
    info.type = type;

    // Calculate window boundaries
    if (type == MarketType::FIFTEEN_MINUTE) {
        info.window_start_utc = get_next_15m_window();
        info.duration_minutes = 15;
    } else {
        info.window_start_utc = get_next_1h_window_et();
        info.duration_minutes = 60;
    }

    info.window_end_utc = info.window_start_utc + (info.duration_minutes * 60);
    info.slug = generate_slug(info.window_start_utc, type);

    // Calculate time remaining
    auto now = std::chrono::system_clock::now();
    std::time_t now_t = std::chrono::system_clock::to_time_t(now);
    int seconds_remaining = static_cast<int>(info.window_end_utc - now_t);
    info.minutes_remaining = seconds_remaining / 60;

    // Log market details
    LOG_APP_INFO("\n=== Fetching {} Market ===", market_type_name(type));
    LOG_APP_INFO("Slug: {}", info.slug);

    std::time_t start = info.window_start_utc;
    std::time_t end = info.window_end_utc;
    LOG_APP_INFO("Window start: {}", std::ctime(&start));
    LOG_APP_INFO("Window end:   {}", std::ctime(&end));
    LOG_APP_INFO("Time remaining: {} minutes ({} seconds)", info.minutes_remaining, seconds_remaining);

    // Validate time remaining
    int min_required = (type == MarketType::FIFTEEN_MINUTE) ? 0 : 5;
    if (info.minutes_remaining < min_required) {
        LOG_APP_ERROR("Only {} minutes remaining (need at least {})", info.minutes_remaining, min_required);
        throw std::runtime_error("Not enough time remaining in current window");
    }

    LOG_APP_INFO("✅ Sufficient time remaining. Proceeding...");

    // Fetch from API
    HttpClient client("gamma-api.polymarket.com", "443");
    std::string endpoint = "/markets?slug=" + info.slug + "&closed=false";
    std::string response = client.get(endpoint);

    // Parse JSON response
    auto markets = nlohmann::json::parse(response);

    if (markets.empty()) {
        LOG_APP_ERROR("No market found for slug: {}", info.slug);
        throw std::runtime_error("No active market found for this time window");
    }

    // Extract market metadata
    info.question = markets[0]["question"].get<std::string>();
    info.market_id = markets[0]["id"].get<std::string>();

    // Parse token IDs
    auto token_ids = nlohmann::json::parse(markets[0]["clobTokenIds"].get<std::string>());
    info.up_token_id = token_ids[0].get<std::string>();
    info.down_token_id = token_ids[1].get<std::string>();

    // Log market information
    LOG_MARKET_INFO("\n=== Active Market Found ===");
    LOG_MARKET_INFO("Question: {}", info.question);
    LOG_MARKET_INFO("Market ID: {}", info.market_id);
    LOG_MARKET_INFO("End Date: {}", markets[0]["endDate"].get<std::string>());
    LOG_MARKET_INFO("Liquidity: ${}", markets[0]["liquidity"].dump());
    LOG_MARKET_INFO("Volume: ${}", markets[0]["volume"].dump());

    // Parse outcome prices
    auto outcomes = nlohmann::json::parse(markets[0]["outcomes"].get<std::string>());
    auto prices = nlohmann::json::parse(markets[0]["outcomePrices"].get<std::string>());
    LOG_MARKET_INFO("\nOutcomes:");
    for (size_t i = 0; i < outcomes.size(); ++i) {
        LOG_MARKET_INFO("  {}: ${}", outcomes[i].get<std::string>(), prices[i].get<std::string>());
    }

    LOG_MARKET_INFO("\nCLOB Token IDs:");
    LOG_MARKET_INFO("  Up:   {}", info.up_token_id);
    LOG_MARKET_INFO("  Down: {}", info.down_token_id);

    return info;
}
