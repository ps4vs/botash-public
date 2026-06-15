/**
 * @file btc_price_tracker.cpp
 * @brief Implementation of BTC price tracker
 */

#include "btc_price_tracker.hpp"
#include "logger.hpp"
#include <iostream>
#include <algorithm>
#include <ctime>

namespace beast = boost::beast;
namespace http = beast::http;
namespace websocket = beast::websocket;
namespace net = boost::asio;
namespace ssl = boost::asio::ssl;
using tcp = boost::asio::ip::tcp;

BtcPriceTracker::BtcPriceTracker(net::io_context& ioc)
    : ssl_ctx_(ssl::context::tlsv12_client)
    , resolver_(net::make_strand(ioc))
    , ws_(net::make_strand(ioc), ssl_ctx_)
    , host_("stream.binance.com")
{
    // Configure SSL
    ssl_ctx_.set_default_verify_paths();
    ssl_ctx_.set_verify_mode(ssl::verify_none);
}

void BtcPriceTracker::async_connect(std::function<void(boost::system::error_code)> handler) {
    connect_handler_ = handler;

    LOG_BTC_INFO("[BTC] Connecting to Binance WebSocket...");

    resolver_.async_resolve(
        host_,
        "9443",
        beast::bind_front_handler(
            &BtcPriceTracker::on_resolve,
            this));
}

void BtcPriceTracker::on_resolve(beast::error_code ec, tcp::resolver::results_type results) {
    if (ec) {
        LOG_BTC_ERROR("[BTC] Resolve failed: {}", ec.message());
        if (connect_handler_) {
            connect_handler_(ec);
        }
        return;
    }

    beast::get_lowest_layer(ws_).expires_after(std::chrono::seconds(30));

    beast::get_lowest_layer(ws_).async_connect(
        results,
        beast::bind_front_handler(
            &BtcPriceTracker::on_connect,
            this));
}

void BtcPriceTracker::on_connect(beast::error_code ec, tcp::resolver::results_type::endpoint_type) {
    if (ec) {
        LOG_BTC_ERROR("[BTC] Connect failed: {}", ec.message());
        if (connect_handler_) {
            connect_handler_(ec);
        }
        return;
    }

    beast::get_lowest_layer(ws_).expires_after(std::chrono::seconds(30));

    // Set SNI hostname for SSL
    if (!SSL_set_tlsext_host_name(
        ws_.next_layer().native_handle(),
        host_.c_str()))
    {
        ec = beast::error_code(static_cast<int>(::ERR_get_error()),
                               net::error::get_ssl_category());
        LOG_BTC_ERROR("[BTC] SSL hostname failed: {}", ec.message());
        if (connect_handler_) {
            connect_handler_(ec);
        }
        return;
    }

    ws_.next_layer().async_handshake(
        ssl::stream_base::client,
        beast::bind_front_handler(
            &BtcPriceTracker::on_ssl_handshake,
            this));
}

void BtcPriceTracker::on_ssl_handshake(beast::error_code ec) {
    if (ec) {
        LOG_BTC_ERROR("[BTC] SSL handshake failed: {}", ec.message());
        if (connect_handler_) {
            connect_handler_(ec);
        }
        return;
    }

    beast::get_lowest_layer(ws_).expires_never();

    ws_.set_option(websocket::stream_base::timeout::suggested(beast::role_type::client));

    ws_.set_option(websocket::stream_base::decorator(
        [](websocket::request_type& req) {
            req.set(http::field::user_agent,
                std::string(BOOST_BEAST_VERSION_STRING) +
                    " polybot-btc-tracker");
        }));

    ws_.async_handshake(host_, "/ws/btcusdt@ticker",
        beast::bind_front_handler(
            &BtcPriceTracker::on_websocket_handshake,
            this));
}

void BtcPriceTracker::on_websocket_handshake(beast::error_code ec) {
    if (ec) {
        LOG_BTC_ERROR("[BTC] WebSocket handshake failed: {}", ec.message());
        if (connect_handler_) {
            connect_handler_(ec);
        }
        return;
    }

    is_connected_ = true;
    LOG_BTC_INFO("[BTC] ✅ Connected to Binance (BTC/USDT ticker stream)");

    if (connect_handler_) {
        connect_handler_(ec);  // ec is success (no error)
    }

    // Start reading messages
    do_read();
}

void BtcPriceTracker::do_read() {
    ws_.async_read(
        buffer_,
        beast::bind_front_handler(
            &BtcPriceTracker::on_read,
            this));
}

void BtcPriceTracker::on_read(beast::error_code ec, std::size_t bytes_transferred) {
    boost::ignore_unused(bytes_transferred);

    if (ec) {
        if (ec != websocket::error::closed) {
            LOG_BTC_ERROR("[BTC] Read error: {}", ec.message());
        }
        is_connected_ = false;
        return;
    }

    message_count_++;

    try {
        std::string msg_str = beast::buffers_to_string(buffer_.data());
        nlohmann::json data = nlohmann::json::parse(msg_str);

        process_price_update(data);

    } catch (const nlohmann::json::exception& e) {
        LOG_BTC_ERROR("[BTC] JSON parsing error: {}", e.what());
    } catch (const std::exception& e) {
        LOG_BTC_ERROR("[BTC] Error processing update: {}", e.what());
    }

    buffer_.consume(buffer_.size());

    // Continue reading
    do_read();
}

void BtcPriceTracker::process_price_update(const nlohmann::json& msg) {
    // Binance ticker message format:
    // {
    //   "c": "94878.00",  // current price
    //   "P": "+3.19",     // 24h price change percent
    //   ...
    // }

    double new_price = std::stod(msg["c"].get<std::string>());
    last_price_24h_change_ = std::stod(msg["P"].get<std::string>());

    uint64_t timestamp = current_timestamp_ms();

    // Add to price history
    add_price_sample(timestamp, new_price);

    // Update atomic current price
    current_price_.store(new_price, std::memory_order_relaxed);

    // Calculate 1-minute momentum and update direction
    update_direction();

    // Invoke callback if set
    if (update_callback_) {
        BtcPriceData data;
        data.current_price = new_price;
        data.price_change_1m = current_price_change_1m_.load(std::memory_order_relaxed);
        data.price_change_24h = last_price_24h_change_;
        data.direction = current_direction_.load(std::memory_order_relaxed);
        data.timestamp_ms = timestamp;

        update_callback_(data);
    }
}

void BtcPriceTracker::add_price_sample(uint64_t timestamp_ms, double price) {
    // Add new sample
    price_history_.push_back({timestamp_ms, price});

    // Remove samples older than MAX_HISTORY_SIZE
    // (This keeps ~5 minutes of data at 1 sample/second)
    if (price_history_.size() > MAX_HISTORY_SIZE) {
        price_history_.pop_front();
    }
}

double BtcPriceTracker::calculate_price_change(int window_seconds) const {
    if (price_history_.size() < 2) {
        return 0.0;
    }

    uint64_t current_time = price_history_.back().first;
    double current_price = price_history_.back().second;

    uint64_t window_ms = static_cast<uint64_t>(window_seconds) * 1000;
    uint64_t target_time = current_time - window_ms;

    // Find the price closest to target_time
    // Search backwards from end (most recent)
    double old_price = current_price;
    for (auto it = price_history_.rbegin(); it != price_history_.rend(); ++it) {
        if (it->first <= target_time) {
            old_price = it->second;
            break;
        }
    }

    if (old_price == 0.0 || old_price == current_price) {
        return 0.0;
    }

    // Calculate percentage change
    return ((current_price - old_price) / old_price) * 100.0;
}

void BtcPriceTracker::update_direction() {
    double change_1m = calculate_price_change(DIRECTION_WINDOW_SECONDS);

    // Update atomic 1-minute change
    current_price_change_1m_.store(change_1m, std::memory_order_relaxed);

    // Determine direction
    BtcDirection new_direction;
    if (change_1m > UP_THRESHOLD) {
        new_direction = BtcDirection::UP;
    } else if (change_1m < DOWN_THRESHOLD) {
        new_direction = BtcDirection::DOWN;
    } else {
        new_direction = BtcDirection::NEUTRAL;
    }

    // Update atomic direction
    BtcDirection old_direction = current_direction_.load(std::memory_order_relaxed);
    current_direction_.store(new_direction, std::memory_order_relaxed);

    // Log direction changes
    if (new_direction != old_direction && message_count_ > 10) {
        const char* dir_str = (new_direction == BtcDirection::UP) ? "UP" :
                              (new_direction == BtcDirection::DOWN) ? "DOWN" : "NEUTRAL";
        LOG_BTC_INFO("[BTC] Direction changed: {} (1m change: {:.2f}%)", dir_str, change_1m);
    }
}

uint64_t BtcPriceTracker::current_timestamp_ms() {
    auto now = std::chrono::system_clock::now();
    auto duration = now.time_since_epoch();
    return std::chrono::duration_cast<std::chrono::milliseconds>(duration).count();
}

// === Public API (thread-safe getters) ===

void BtcPriceTracker::set_update_callback(std::function<void(const BtcPriceData&)> callback) {
    update_callback_ = callback;
}

BtcDirection BtcPriceTracker::get_current_direction() const {
    return current_direction_.load(std::memory_order_relaxed);
}

double BtcPriceTracker::get_current_price() const {
    return current_price_.load(std::memory_order_relaxed);
}

double BtcPriceTracker::get_price_change_1m() const {
    return current_price_change_1m_.load(std::memory_order_relaxed);
}

BtcPriceData BtcPriceTracker::get_price_data() const {
    BtcPriceData data;
    data.current_price = current_price_.load(std::memory_order_relaxed);
    data.price_change_1m = current_price_change_1m_.load(std::memory_order_relaxed);
    data.price_change_24h = last_price_24h_change_;
    data.direction = current_direction_.load(std::memory_order_relaxed);
    data.timestamp_ms = current_timestamp_ms();
    return data;
}

void BtcPriceTracker::close() {
    if (is_connected_) {
        ws_.async_close(websocket::close_code::normal,
            [](beast::error_code ec) {
                if (ec) {
                    LOG_BTC_ERROR("[BTC] Close error: {}", ec.message());
                }
            });
        is_connected_ = false;
    }
}
