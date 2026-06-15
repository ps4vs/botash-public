#ifndef LOGGER_HPP
#define LOGGER_HPP

#include <string>
#include <memory>
#include <spdlog/spdlog.h>
#include <spdlog/sinks/stdout_color_sinks.h>
#include <spdlog/sinks/rotating_file_sink.h>
#include <spdlog/async.h>

// ============================================================================
// Logger - High-Performance Singleton Logger with Market-Specific Routing
// ============================================================================
//
// Features:
// - Market-specific directories: logs/{market-slug}/
// - Dual routing: Order logs → terminal + file, Other logs → file only
// - Async logging: 1-5µs latency (200-500x faster than std::cout)
// - Thread-safe: Lock-free async queues
// - Log rotation: 10 MB max, 5 files per type
//
// Usage:
//   1. Initialize once in main():
//      Logger::instance().initialize("btc-updown-15m-1768754700");
//
//   2. Use macros for logging:
//      LOG_ORDER_INFO("[ORDER] Creating order: {} {} @ ${:.4f}", side, size, price);
//      LOG_MARKET_INFO("[MARKET] Order book updated");
//
// ============================================================================

class Logger {
public:
    // Get singleton instance
    static Logger& instance();

    // Initialize logger with market slug (call once at startup)
    void initialize(const std::string& market_slug);

    // Check if logger is initialized
    bool is_initialized() const { return initialized_; }

    // Get current market slug
    const std::string& market_slug() const { return market_slug_; }

    // Log order-related messages (goes to both terminal and file)
    template<typename... Args>
    void log_order(spdlog::level::level_enum level, spdlog::format_string_t<Args...> fmt, Args&&... args) {
        check_initialized();
        if (order_logger_) {
            order_logger_->log(level, fmt, std::forward<Args>(args)...);
        }
    }

    // Log other messages (goes to file only)
    template<typename... Args>
    void log_other(spdlog::level::level_enum level, spdlog::format_string_t<Args...> fmt, Args&&... args) {
        check_initialized();
        if (other_logger_) {
            other_logger_->log(level, fmt, std::forward<Args>(args)...);
        }
    }

    // Explicit flush (useful for critical events)
    void flush_order_logs();
    void flush_other_logs();
    void flush_all();

    // Disable copy and move
    Logger(const Logger&) = delete;
    Logger& operator=(const Logger&) = delete;
    Logger(Logger&&) = delete;
    Logger& operator=(Logger&&) = delete;

private:
    Logger();
    ~Logger();

    void check_initialized() const;
    void setup_order_logger();
    void setup_other_logger();

    std::shared_ptr<spdlog::logger> order_logger_;  // Console + file
    std::shared_ptr<spdlog::logger> other_logger_;  // File only
    std::string market_slug_;
    bool initialized_ = false;
};

// ============================================================================
// Logging Macros - Convenient Logging Interface
// ============================================================================

// Order-related logs (terminal + file)
#define LOG_ORDER_DEBUG(...)    Logger::instance().log_order(spdlog::level::debug, __VA_ARGS__)
#define LOG_ORDER_INFO(...)     Logger::instance().log_order(spdlog::level::info, __VA_ARGS__)
#define LOG_ORDER_WARN(...)     Logger::instance().log_order(spdlog::level::warn, __VA_ARGS__)
#define LOG_ORDER_ERROR(...)    Logger::instance().log_order(spdlog::level::err, __VA_ARGS__)
#define LOG_ORDER_CRITICAL(...) Logger::instance().log_order(spdlog::level::critical, __VA_ARGS__)

// Trade events (terminal + file)
#define LOG_TRADE_DEBUG(...)    Logger::instance().log_order(spdlog::level::debug, __VA_ARGS__)
#define LOG_TRADE_INFO(...)     Logger::instance().log_order(spdlog::level::info, __VA_ARGS__)
#define LOG_TRADE_WARN(...)     Logger::instance().log_order(spdlog::level::warn, __VA_ARGS__)
#define LOG_TRADE_ERROR(...)    Logger::instance().log_order(spdlog::level::err, __VA_ARGS__)

// Crypto/signing (terminal + file)
#define LOG_CRYPTO_DEBUG(...)   Logger::instance().log_order(spdlog::level::debug, __VA_ARGS__)
#define LOG_CRYPTO_INFO(...)    Logger::instance().log_order(spdlog::level::info, __VA_ARGS__)
#define LOG_CRYPTO_WARN(...)    Logger::instance().log_order(spdlog::level::warn, __VA_ARGS__)
#define LOG_CRYPTO_ERROR(...)   Logger::instance().log_order(spdlog::level::err, __VA_ARGS__)

// Position tracking (terminal + file)
#define LOG_POSITION_DEBUG(...) Logger::instance().log_order(spdlog::level::debug, __VA_ARGS__)
#define LOG_POSITION_INFO(...)  Logger::instance().log_order(spdlog::level::info, __VA_ARGS__)
#define LOG_POSITION_WARN(...)  Logger::instance().log_order(spdlog::level::warn, __VA_ARGS__)
#define LOG_POSITION_ERROR(...) Logger::instance().log_order(spdlog::level::err, __VA_ARGS__)

// Risk monitoring (terminal + file)
#define LOG_RISK_DEBUG(...)     Logger::instance().log_order(spdlog::level::debug, __VA_ARGS__)
#define LOG_RISK_INFO(...)      Logger::instance().log_order(spdlog::level::info, __VA_ARGS__)
#define LOG_RISK_WARN(...)      Logger::instance().log_order(spdlog::level::warn, __VA_ARGS__)
#define LOG_RISK_ERROR(...)     Logger::instance().log_order(spdlog::level::err, __VA_ARGS__)

// Main application order callbacks (terminal + file)
#define LOG_MAIN_ORDER_DEBUG(...) Logger::instance().log_order(spdlog::level::debug, __VA_ARGS__)
#define LOG_MAIN_ORDER_INFO(...)  Logger::instance().log_order(spdlog::level::info, __VA_ARGS__)
#define LOG_MAIN_ORDER_WARN(...)  Logger::instance().log_order(spdlog::level::warn, __VA_ARGS__)
#define LOG_MAIN_ORDER_ERROR(...) Logger::instance().log_order(spdlog::level::err, __VA_ARGS__)

// Market data (file only)
#define LOG_MARKET_DEBUG(...)   Logger::instance().log_other(spdlog::level::debug, __VA_ARGS__)
#define LOG_MARKET_INFO(...)    Logger::instance().log_other(spdlog::level::info, __VA_ARGS__)
#define LOG_MARKET_WARN(...)    Logger::instance().log_other(spdlog::level::warn, __VA_ARGS__)
#define LOG_MARKET_ERROR(...)   Logger::instance().log_other(spdlog::level::err, __VA_ARGS__)

// BTC price tracking (file only)
#define LOG_BTC_DEBUG(...)      Logger::instance().log_other(spdlog::level::debug, __VA_ARGS__)
#define LOG_BTC_INFO(...)       Logger::instance().log_other(spdlog::level::info, __VA_ARGS__)
#define LOG_BTC_WARN(...)       Logger::instance().log_other(spdlog::level::warn, __VA_ARGS__)
#define LOG_BTC_ERROR(...)      Logger::instance().log_other(spdlog::level::err, __VA_ARGS__)

// WebSocket operations (file only)
#define LOG_WS_DEBUG(...)       Logger::instance().log_other(spdlog::level::debug, __VA_ARGS__)
#define LOG_WS_INFO(...)        Logger::instance().log_other(spdlog::level::info, __VA_ARGS__)
#define LOG_WS_WARN(...)        Logger::instance().log_other(spdlog::level::warn, __VA_ARGS__)
#define LOG_WS_ERROR(...)       Logger::instance().log_other(spdlog::level::err, __VA_ARGS__)

// Authentication (file only)
#define LOG_AUTH_DEBUG(...)     Logger::instance().log_other(spdlog::level::debug, __VA_ARGS__)
#define LOG_AUTH_INFO(...)      Logger::instance().log_other(spdlog::level::info, __VA_ARGS__)
#define LOG_AUTH_WARN(...)      Logger::instance().log_other(spdlog::level::warn, __VA_ARGS__)
#define LOG_AUTH_ERROR(...)     Logger::instance().log_other(spdlog::level::err, __VA_ARGS__)

// Signal handling (file only)
#define LOG_SIGNAL_DEBUG(...)   Logger::instance().log_other(spdlog::level::debug, __VA_ARGS__)
#define LOG_SIGNAL_INFO(...)    Logger::instance().log_other(spdlog::level::info, __VA_ARGS__)
#define LOG_SIGNAL_WARN(...)    Logger::instance().log_other(spdlog::level::warn, __VA_ARGS__)
#define LOG_SIGNAL_ERROR(...)   Logger::instance().log_other(spdlog::level::err, __VA_ARGS__)

// General application logs (file only)
#define LOG_APP_DEBUG(...)      Logger::instance().log_other(spdlog::level::debug, __VA_ARGS__)
#define LOG_APP_INFO(...)       Logger::instance().log_other(spdlog::level::info, __VA_ARGS__)
#define LOG_APP_WARN(...)       Logger::instance().log_other(spdlog::level::warn, __VA_ARGS__)
#define LOG_APP_ERROR(...)      Logger::instance().log_other(spdlog::level::err, __VA_ARGS__)

// Compile-time log level control for debug builds
#ifdef DEBUG
    #define LOG_DEBUG_ONLY(...) __VA_ARGS__
#else
    #define LOG_DEBUG_ONLY(...) ((void)0)
#endif

#endif // LOGGER_HPP
