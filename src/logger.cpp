#include "logger.hpp"
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <spdlog/async.h>
#include <spdlog/sinks/stdout_color_sinks.h>
#include <spdlog/sinks/rotating_file_sink.h>

// ============================================================================
// Logger Implementation - High-Performance Market-Specific Logging
// ============================================================================

Logger::Logger() {
    // Private constructor for singleton pattern
}

Logger::~Logger() {
    // Ensure all logs are flushed before destruction
    flush_all();

    // Shutdown spdlog's thread pool
    spdlog::shutdown();
}

Logger& Logger::instance() {
    static Logger instance;
    return instance;
}

void Logger::initialize(const std::string& market_slug) {
    if (initialized_) {
        throw std::runtime_error("Logger already initialized with market: " + market_slug_);
    }

    if (market_slug.empty()) {
        throw std::invalid_argument("Market slug cannot be empty");
    }

    market_slug_ = market_slug;

    // Create logs directory structure
    std::string log_dir = "logs/" + market_slug_;
    try {
        std::filesystem::create_directories(log_dir);
    } catch (const std::exception& e) {
        std::cerr << "[Logger] ERROR: Failed to create directory " << log_dir
                  << ": " << e.what() << std::endl;
        throw;
    }

    // Initialize spdlog's async thread pool
    // Queue size: 8192 entries (sufficient for high-frequency logging)
    // Thread count: 1 (single background thread for I/O)
    spdlog::init_thread_pool(8192, 1);

    // Setup loggers
    setup_order_logger();
    setup_other_logger();

    initialized_ = true;

    // Log initialization success
    LOG_ORDER_INFO("=== Logger initialized for market: {} ===", market_slug_);
    LOG_ORDER_INFO("=== Order logs: terminal + {}/orders.log ===", log_dir);
    LOG_MARKET_INFO("=== Market logs: {}/market.log ===", log_dir);
}

void Logger::setup_order_logger() {
    try {
        std::string log_file = "logs/" + market_slug_ + "/orders.log";

        // Create sinks
        std::vector<spdlog::sink_ptr> sinks;

        // Sink 1: Colored console output (stdout)
        auto console_sink = std::make_shared<spdlog::sinks::stdout_color_sink_mt>();
        console_sink->set_level(spdlog::level::debug);
        console_sink->set_pattern("[%Y-%m-%d %H:%M:%S.%e] [%^%l%$] %v");
        sinks.push_back(console_sink);

        // Sink 2: Rotating file sink
        // Max file size: 10 MB (10 * 1024 * 1024 bytes)
        // Max files: 5 (total 50 MB per market)
        auto file_sink = std::make_shared<spdlog::sinks::rotating_file_sink_mt>(
            log_file,
            10 * 1024 * 1024,  // 10 MB
            5                   // 5 files
        );
        file_sink->set_level(spdlog::level::debug);
        file_sink->set_pattern("[%Y-%m-%d %H:%M:%S.%e] [%l] %v");
        sinks.push_back(file_sink);

        // Create async logger with both sinks
        order_logger_ = std::make_shared<spdlog::async_logger>(
            "order_logger",
            sinks.begin(),
            sinks.end(),
            spdlog::thread_pool(),
            spdlog::async_overflow_policy::block
        );

        // Set log level (can be configured based on DEBUG/RELEASE)
#ifdef DEBUG
        order_logger_->set_level(spdlog::level::debug);
#else
        order_logger_->set_level(spdlog::level::info);
#endif

        // Register with spdlog
        spdlog::register_logger(order_logger_);

    } catch (const std::exception& e) {
        std::cerr << "[Logger] ERROR: Failed to setup order logger: " << e.what() << std::endl;
        throw;
    }
}

void Logger::setup_other_logger() {
    try {
        std::string log_file = "logs/" + market_slug_ + "/market.log";

        // Create single rotating file sink (no console output)
        auto file_sink = std::make_shared<spdlog::sinks::rotating_file_sink_mt>(
            log_file,
            10 * 1024 * 1024,  // 10 MB
            5                   // 5 files
        );
        file_sink->set_level(spdlog::level::debug);
        file_sink->set_pattern("[%Y-%m-%d %H:%M:%S.%e] [%l] %v");

        // Create async logger with file sink only
        other_logger_ = std::make_shared<spdlog::async_logger>(
            "other_logger",
            file_sink,
            spdlog::thread_pool(),
            spdlog::async_overflow_policy::block
        );

        // Set log level
#ifdef DEBUG
        other_logger_->set_level(spdlog::level::debug);
#else
        other_logger_->set_level(spdlog::level::info);
#endif

        // Register with spdlog
        spdlog::register_logger(other_logger_);

    } catch (const std::exception& e) {
        std::cerr << "[Logger] ERROR: Failed to setup other logger: " << e.what() << std::endl;
        throw;
    }
}

void Logger::check_initialized() const {
    if (!initialized_) {
        throw std::runtime_error(
            "Logger not initialized. Call Logger::instance().initialize(market_slug) first."
        );
    }
}

void Logger::flush_order_logs() {
    if (order_logger_) {
        order_logger_->flush();
    }
}

void Logger::flush_other_logs() {
    if (other_logger_) {
        other_logger_->flush();
    }
}

void Logger::flush_all() {
    flush_order_logs();
    flush_other_logs();
}
