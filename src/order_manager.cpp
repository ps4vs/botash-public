/**
 * @file order_manager.cpp
 * @brief Implementation of order manager
 */

#include "order_manager.hpp"
#include "order_book.hpp"
#include "logger.hpp"
#include "polymarket_ffi.h"
#include <chrono>
#include <stdexcept>

OrderManager::OrderManager(boost::asio::io_context& ioc, HttpClient& http_client, const Config& config)
    : ioc_(ioc)
    , http_client_(http_client)
    , config_(config)
    , clob_client_(config.use_builder()
          ? std::make_unique<ClobClient>(
                config.clob_endpoint(),
                config.private_key(),
                config.chain_id(),
                config.builder_api_key(),
                config.builder_secret(),
                config.builder_passphrase()
            )
          : std::make_unique<ClobClient>(
                config.clob_endpoint(),
                config.private_key(),
                config.chain_id()
            ))
    , placement_timeout_timer_(ioc)
{
    if (config.use_builder()) {
        LOG_ORDER_INFO("✅ OrderManager initialized using rust-clob-client/ffi in BUILDER mode (GASLESS)");
    } else {
        LOG_ORDER_INFO("✅ OrderManager initialized using rust-clob-client/ffi in NORMAL mode");
    }
}

void OrderManager::place_limit_order_async(
    const std::string& token_id,
    OrderSide side,
    double price,
    double size,
    const std::string& order_type,
    std::function<void(const Order&)> on_submit_success,
    std::function<void(const std::string&)> on_submit_error
) {
    try {
        LOG_ORDER_INFO("[ORDER] Creating order: {} {} @ ${:.4f}",
                       side == OrderSide::BUY ? "BUY" : "SELL", size, price);

        std::string side_str = (side == OrderSide::BUY) ? "BUY" : "SELL";

        if (order_type == "FOK") {
            // FOK → market order (poly_market_order_shares)
            std::string tracking_id = "tmp_" + std::to_string(current_timestamp_ms());

            Order order;
            order.order_id = tracking_id;  // Will be replaced by real order_id from WebSocket
            order.token_id = token_id;
            order.side = side;
            order.price = price;
            order.size = size;
            order.status = OrderStatus::PENDING;
            order.submit_time_ms = current_timestamp_ms();
            order.filled_size = 0.0;

            pending_orders_[tracking_id] = order;
            pending_callbacks_[tracking_id] = PendingOrderCallbacks{
                on_submit_success, on_submit_error, current_timestamp_ms(), false, false, ""
            };

            start_placement_timeout(tracking_id);

            auto result = clob_client_->place_market_order_shares(token_id, side_str, size);

            if (!result.success) {
                mark_order_failed(tracking_id, result.error_msg);
                return;
            }

            LOG_ORDER_INFO("[ORDER] Market order spawned (tracking_id: {})", tracking_id);

        } else {
            // GTC/GTD → limit order (poly_limit_order)
            if (order_type == "GTD") {
                LOG_ORDER_WARN("[ORDER] GTD not supported by rust-clob-client/ffi, using GTC");
            }

            std::string tracking_id = "tmp_" + std::to_string(current_timestamp_ms());

            Order order;
            order.order_id = tracking_id;
            order.token_id = token_id;
            order.side = side;
            order.price = price;
            order.size = size;
            order.status = OrderStatus::PENDING;
            order.submit_time_ms = current_timestamp_ms();
            order.filled_size = 0.0;

            pending_orders_[tracking_id] = order;
            pending_callbacks_[tracking_id] = PendingOrderCallbacks{
                on_submit_success, on_submit_error, current_timestamp_ms(), false, false, ""
            };

            start_placement_timeout(tracking_id);

            auto result = clob_client_->place_limit_order(token_id, side_str, price, size);

            if (!result.success) {
                mark_order_failed(tracking_id, result.error_msg);
                return;
            }

            LOG_ORDER_INFO("[ORDER] Limit order spawned (tracking_id: {})", tracking_id);
        }

    } catch (const std::exception& e) {
        std::string error = std::string("Order creation failed: ") + e.what();
        LOG_ORDER_ERROR("[ORDER] {}", error);
        if (on_submit_error) {
            on_submit_error(error);
        }
    }
}

void OrderManager::place_market_order_async(
    const std::string& token_id,
    OrderSide side,
    double size,
    const OrderBook& order_book,
    std::function<void(const Order&)> on_submit_success,
    std::function<void(const std::string&)> on_submit_error
) {
    // Determine market price based on side
    double market_price;

    if (side == OrderSide::BUY) {
        // For BUY: use best ask (price we pay)
        market_price = order_book.get_best_ask();
        LOG_ORDER_INFO("[ORDER] Market BUY: best_ask=${:.4f}, FOK limit=${:.4f}",
                       market_price, market_price);
    } else {
        // For SELL: use best bid (price we receive)
        market_price = order_book.get_best_bid();
        LOG_ORDER_INFO("[ORDER] Market SELL: best_bid=${:.4f}, FOK limit=${:.4f}",
                       market_price, market_price);
    }

    // Place FOK at aggressive market price (no buffer for fast fills)
    place_limit_order_async(
        token_id,
        side,
        market_price,  // Aggressive: best bid/ask (no buffer) for fast fills
        size,
        "FOK",         // Fill-Or-Kill
        on_submit_success,
        on_submit_error
    );
}

void OrderManager::cancel_order_async(
    const std::string& order_id,
    std::function<void()> on_success,
    std::function<void(const std::string&)> on_error
) {
    LOG_ORDER_INFO("[ORDER] Canceling order: {}...", order_id.substr(0, 16));

    auto result = clob_client_->cancel_order(order_id);

    if (!result.success) {
        LOG_ORDER_ERROR("[ORDER] Cancel failed: {}", result.error_msg);
        if (on_error) {
            on_error(result.error_msg);
        }
        return;
    }

    LOG_ORDER_INFO("[ORDER] Cancel request spawned");

    // Invoke success callback (fire-and-forget)
    // Note: WebSocket CANCELLATION event will update order status
    if (on_success) {
        on_success();
    }
}

void OrderManager::mark_order_failed(
    const std::string& order_id,
    const std::string& error
) {
    // Mark FAILED
    if (pending_orders_.find(order_id) != pending_orders_.end()) {
        pending_orders_[order_id].status = OrderStatus::FAILED;
    }

    // Invoke error callback
    auto it = pending_callbacks_.find(order_id);
    if (it != pending_callbacks_.end() && it->second.on_error) {
        it->second.on_error(error);
    }

    // Cleanup
    placement_timeout_timer_.cancel();
    pending_callbacks_.erase(order_id);
    pending_orders_.erase(order_id);
}

void OrderManager::start_placement_timeout(const std::string& order_id) {
    placement_timeout_timer_.expires_after(placement_timeout_);
    placement_timeout_timer_.async_wait(
        [this, order_id](boost::system::error_code ec) {
            if (ec == boost::asio::error::operation_aborted) {
                return;  // Timer was cancelled (PLACEMENT arrived)
            }

            // Timeout expired!
            handle_placement_timeout(order_id);
        }
    );
}

void OrderManager::handle_placement_timeout(const std::string& order_id) {
    auto it = pending_callbacks_.find(order_id);
    if (it == pending_callbacks_.end()) {
        return;  // Already handled
    }

    LOG_ORDER_ERROR("[ORDER] Timeout waiting for PLACEMENT confirmation for order: {}...",
                    order_id.substr(0, 16));

    mark_order_failed(order_id, "Timeout waiting for PLACEMENT confirmation");
}

void OrderManager::on_order_update(const nlohmann::json& user_message) {
    try {
        // Validate message has event_type
        if (!user_message.contains("event_type")) {
            LOG_ORDER_ERROR("[ORDER] Message missing event_type: {}", user_message.dump());
            return;
        }

        std::string event_type = user_message["event_type"].get<std::string>();
        LOG_ORDER_INFO("[ORDER] User channel event: {}", event_type);

        // Dispatch to appropriate handler based on Polymarket's official event types
        if (event_type == "trade") {
            handle_trade_event(user_message);
        } else if (event_type == "order") {
            handle_order_event(user_message);
        } else {
            LOG_ORDER_INFO("[ORDER] Unknown event type: {}", event_type);
        }

    } catch (const std::exception& e) {
        LOG_ORDER_ERROR("[ORDER] Error processing user message: {}", e.what());
        LOG_ORDER_ERROR("[ORDER] Message: {}", user_message.dump());
    }
}

void OrderManager::handle_trade_event(const nlohmann::json& msg) {
    try {
        // Validate required fields
        if (!msg.contains("status") || !msg.contains("taker_order_id")) {
            LOG_TRADE_ERROR("[TRADE] Malformed trade event (missing status or taker_order_id): {}", msg.dump());
            return;
        }

        std::string trade_status = msg["status"].get<std::string>();
        std::string taker_order_id = msg["taker_order_id"].get<std::string>();

        if (msg.contains("size") && msg.contains("price")) {
            LOG_TRADE_INFO("[TRADE] Status: {}, Size: {}, Price: {}",
                          trade_status, msg["size"].get<std::string>(), msg["price"].get<std::string>());
        } else {
            LOG_TRADE_INFO("[TRADE] Status: {}", trade_status);
        }

        // Check if we're the taker (direct match or parameter match)
        std::string our_order_id;
        std::string matched_tracking_id;  // For remapping
        bool is_taker = false;

        if (pending_orders_.find(taker_order_id) != pending_orders_.end()) {
            // Direct match
            is_taker = true;
            our_order_id = taker_order_id;
        } else if (msg.contains("asset_id") && msg.contains("side") && msg.contains("size")) {
            // Parameter match for tracking_id orders
            std::string ws_token_id = msg["asset_id"].get<std::string>();
            std::string ws_side = msg["side"].get<std::string>();
            double ws_size = std::stod(msg["size"].get<std::string>());

            for (auto& [id, order] : pending_orders_) {
                if (order.token_id == ws_token_id &&
                    ((order.side == OrderSide::BUY && ws_side == "BUY") ||
                     (order.side == OrderSide::SELL && ws_side == "SELL")) &&
                    std::abs(order.size - ws_size) < 0.01) {

                    is_taker = true;
                    matched_tracking_id = id;
                    our_order_id = taker_order_id;
                    LOG_TRADE_INFO("[TRADE] Parameter match: tracking_id={} → order_id={}",
                                 id, taker_order_id.substr(0, 16));

                    // Remap tracking_id → real order_id
                    order.order_id = taker_order_id;
                    pending_orders_[taker_order_id] = order;
                    pending_orders_.erase(id);

                    if (pending_callbacks_.find(id) != pending_callbacks_.end()) {
                        pending_callbacks_[taker_order_id] = pending_callbacks_[id];
                        pending_callbacks_.erase(id);
                    }
                    break;
                }
            }
        }

        // Check if we're a maker
        bool is_maker = false;
        double matched_amount = 0.0;

        if (msg.contains("maker_orders") && msg["maker_orders"].is_array()) {
            for (const auto& maker : msg["maker_orders"]) {
                if (!maker.contains("order_id")) continue;

                std::string maker_order_id = maker["order_id"].get<std::string>();

                if (pending_orders_.find(maker_order_id) != pending_orders_.end()) {
                    is_maker = true;
                    our_order_id = maker_order_id;

                    // Extract matched amount for this maker order
                    if (maker.contains("matched_amount")) {
                        matched_amount = std::stod(maker["matched_amount"].get<std::string>());
                    }
                    break;
                }
            }
        }

        // If this trade doesn't involve us, skip it
        if (!is_taker && !is_maker) {
            return;
        }

        Order& order = pending_orders_[our_order_id];
        order.is_maker = is_maker;
        order.last_trade_status = trade_status;

        // Store trade ID for tracking
        if (msg.contains("id")) {
            std::string trade_id = msg["id"].get<std::string>();
            order.trade_ids.push_back(trade_id);
        }

        LOG_TRADE_INFO("[TRADE] Our order {}... involved as {}",
                      our_order_id.substr(0, 16), is_maker ? "MAKER" : "TAKER");

        // Handle different trade statuses
        if (trade_status == "MATCHED") {
            // Trade matched off-chain
            double trade_size = 0.0;

            if (is_taker && msg.contains("size")) {
                // Taker: full trade size is our fill
                trade_size = std::stod(msg["size"].get<std::string>());
            } else if (is_maker) {
                // Maker: only the matched_amount applies to us
                trade_size = matched_amount;
            }

            order.filled_size += trade_size;

            LOG_TRADE_INFO("[TRADE] Matched: {} shares", trade_size);
            LOG_TRADE_INFO("[TRADE] Total filled: {} / {}", order.filled_size, order.size);

            // Check if fully filled
            if (order.filled_size >= order.size - 0.0001) {  // Small epsilon
                order.status = OrderStatus::MATCHED;
                LOG_TRADE_INFO("[TRADE] Order fully filled: {}...", our_order_id.substr(0, 16));

                // Cancel PLACEMENT timeout and invoke success callback
                // MATCHED is the authoritative success signal - PLACEMENT may arrive late or not at all
                auto callback_it = pending_callbacks_.find(our_order_id);
                if (callback_it != pending_callbacks_.end()) {
                    placement_timeout_timer_.cancel();
                    LOG_ORDER_INFO("[ORDER] Cancelling PLACEMENT timeout (order MATCHED and filled)");

                    // Invoke success callback
                    if (callback_it->second.on_success) {
                        callback_it->second.on_success(order);
                    }

                    // Cleanup callbacks
                    pending_callbacks_.erase(callback_it);
                } else {
                    // CRITICAL: Callback not found - timeout won't be cancelled!
                    LOG_ORDER_ERROR("[ORDER] ⚠️  CRITICAL: Callback not found for order {}... - TIMEOUT WON'T BE CANCELLED!",
                                   our_order_id.substr(0, 16));
                    LOG_ORDER_ERROR("[ORDER] Pending callbacks count: {}", pending_callbacks_.size());

                    // Force cancel timeout anyway as defensive measure
                    placement_timeout_timer_.cancel();
                    LOG_ORDER_INFO("[ORDER] Force-cancelled timeout defensively");
                }

                // Invoke fill callback
                if (fill_callback_) {
                    fill_callback_(order);
                }

                // Remove from pending orders
                pending_orders_.erase(our_order_id);
            } else {
                order.status = OrderStatus::PARTIAL;
            }

        } else if (trade_status == "CONFIRMED") {
            // Trade confirmed on-chain
            LOG_TRADE_INFO("[TRADE] Trade confirmed on-chain for order: {}...", our_order_id.substr(0, 16));

            // Cancel placement timeout (order succeeded)
            auto callback_it = pending_callbacks_.find(our_order_id);
            if (callback_it != pending_callbacks_.end()) {
                placement_timeout_timer_.cancel();
                LOG_ORDER_INFO("[ORDER] Cancelling PLACEMENT timeout (order CONFIRMED)");
                pending_callbacks_.erase(callback_it);
            }

            // For FOK orders, CONFIRMED means filled - invoke fill callback
            if (fill_callback_) {
                LOG_TRADE_INFO("[TRADE] Invoking fill callback on CONFIRMED (FOK order)");
                fill_callback_(order);
            }

        } else if (trade_status == "FAILED") {
            // Trade failed
            LOG_TRADE_ERROR("[TRADE] Trade FAILED for order: {}...", our_order_id.substr(0, 16));

            // Revert the filled amount if we had added it
            // Note: This is approximate - proper implementation would track per-trade fills
            if (order.status == OrderStatus::PARTIAL || order.status == OrderStatus::MATCHED) {
                LOG_TRADE_ERROR("[TRADE] WARNING: Trade failure after partial fill - order state may be inconsistent");
            }

            if (error_callback_) {
                error_callback_(order, "Trade failed on-chain: " + trade_status);
            }

        } else if (trade_status == "MINED") {
            // Trade mined (transaction submitted to blockchain)
            LOG_TRADE_INFO("[TRADE] Transaction mined for order: {}...", our_order_id.substr(0, 16));

            // Cancel placement timeout (order succeeded)
            auto callback_it = pending_callbacks_.find(our_order_id);
            if (callback_it != pending_callbacks_.end()) {
                placement_timeout_timer_.cancel();
                LOG_ORDER_INFO("[ORDER] Cancelling PLACEMENT timeout (order MINED)");
                pending_callbacks_.erase(callback_it);
            }

            // For FOK orders, MINED means filled - invoke fill callback
            if (fill_callback_) {
                LOG_TRADE_INFO("[TRADE] Invoking fill callback on MINED (FOK order)");
                fill_callback_(order);
            }

        } else if (trade_status == "RETRYING") {
            // Trade retrying
            LOG_TRADE_INFO("[TRADE] Retrying transaction for order: {}...", our_order_id.substr(0, 16));

        } else {
            LOG_TRADE_INFO("[TRADE] Unknown trade status: {}", trade_status);
        }

    } catch (const std::exception& e) {
        LOG_TRADE_ERROR("[TRADE] Error processing trade event: {}", e.what());
        LOG_TRADE_ERROR("[TRADE] Message: {}", msg.dump());
    }
}

void OrderManager::handle_order_event(const nlohmann::json& msg) {
    try {
        // Validate required fields
        if (!msg.contains("type") || !msg.contains("id")) {
            LOG_ORDER_ERROR("[ORDER] Malformed order event (missing type or id): {}", msg.dump());
            return;
        }

        std::string type = msg["type"].get<std::string>();
        std::string order_id = msg["id"].get<std::string>();

        LOG_ORDER_INFO("[ORDER] Order event type: {} for order: {}...", type, order_id.substr(0, 16));

        if (type == "PLACEMENT") {
            std::string matched_id;
            Order* order_ptr = nullptr;

            // Case 1: Direct order_id match
            if (pending_orders_.find(order_id) != pending_orders_.end()) {
                matched_id = order_id;
                order_ptr = &pending_orders_[order_id];
            }
            // Case 2: Match by parameters (tracking_id scenario)
            else {
                std::string ws_token_id = msg["asset_id"].get<std::string>();
                std::string ws_side = msg["side"].get<std::string>();
                double ws_size = std::stod(msg["original_size"].get<std::string>());

                // Search pending orders for match
                for (auto& [id, order] : pending_orders_) {
                    if (order.token_id == ws_token_id &&
                        ((order.side == OrderSide::BUY && ws_side == "BUY") ||
                         (order.side == OrderSide::SELL && ws_side == "SELL")) &&
                        std::abs(order.size - ws_size) < 0.01) {

                        matched_id = id;
                        order_ptr = &order;
                        LOG_ORDER_INFO("[ORDER] Parameter match: tracking_id={} → order_id={}",
                                     id, order_id.substr(0, 16));
                        break;
                    }
                }
            }

            if (!order_ptr) {
                LOG_ORDER_INFO("[ORDER] PLACEMENT for unknown order: {}...", order_id.substr(0, 16));
                return;
            }

            Order& order = *order_ptr;
            order.status = OrderStatus::LIVE;

            if (msg.contains("original_size")) {
                order.original_size = std::stod(msg["original_size"].get<std::string>());
            }

            // REMAP: tracking_id → real order_id
            if (matched_id != order_id) {
                order.order_id = order_id;
                pending_orders_[order_id] = order;
                pending_orders_.erase(matched_id);

                if (pending_callbacks_.find(matched_id) != pending_callbacks_.end()) {
                    pending_callbacks_[order_id] = pending_callbacks_[matched_id];
                    pending_callbacks_.erase(matched_id);
                }
            }

            LOG_ORDER_INFO("[ORDER] Order LIVE: {}...", order_id.substr(0, 16));

            // Invoke success callback
            auto callback_it = pending_callbacks_.find(order_id);
            if (callback_it != pending_callbacks_.end()) {
                placement_timeout_timer_.cancel();

                if (callback_it->second.on_success) {
                    callback_it->second.on_success(order);
                }

                pending_callbacks_.erase(callback_it);
            }

            // For FOK orders, PLACEMENT means filled - invoke fill callback
            if (fill_callback_) {
                LOG_ORDER_INFO("[ORDER] Invoking fill callback on PLACEMENT (FOK order)");
                fill_callback_(order);
            }

        } else if (type == "UPDATE") {
            // Order partially or fully filled
            if (pending_orders_.find(order_id) == pending_orders_.end()) {
                LOG_ORDER_INFO("[ORDER] UPDATE for unknown order: {}...", order_id.substr(0, 16));
                return;
            }

            if (!msg.contains("size_matched") || !msg.contains("original_size")) {
                LOG_ORDER_ERROR("[ORDER] UPDATE event missing size fields");
                return;
            }

            Order& order = pending_orders_[order_id];

            double size_matched = std::stod(msg["size_matched"].get<std::string>());
            double original_size = std::stod(msg["original_size"].get<std::string>());

            order.filled_size = size_matched;
            order.original_size = original_size;

            // Check if fully filled
            if (size_matched >= original_size - 0.0001) {  // Small epsilon for floating point comparison
                order.status = OrderStatus::MATCHED;
                LOG_ORDER_INFO("[ORDER] Order fully filled: {}...", order_id.substr(0, 16));
                LOG_ORDER_INFO("[ORDER] Filled: {} / {}", size_matched, original_size);

                // Invoke fill callback
                if (fill_callback_) {
                    fill_callback_(order);
                }

                // Remove from pending orders
                pending_orders_.erase(order_id);
            } else {
                // Partial fill
                order.status = OrderStatus::PARTIAL;
                LOG_ORDER_INFO("[ORDER] Order partially filled: {} / {}", size_matched, original_size);
            }

        } else if (type == "CANCELLATION") {
            // Order cancelled
            if (pending_orders_.find(order_id) == pending_orders_.end()) {
                LOG_ORDER_INFO("[ORDER] CANCELLATION for unknown order: {}...", order_id.substr(0, 16));
                return;
            }

            Order& order = pending_orders_[order_id];
            order.status = OrderStatus::CANCELLED;
            LOG_ORDER_INFO("[ORDER] Order cancelled: {}...", order_id.substr(0, 16));

            // Remove from pending orders
            pending_orders_.erase(order_id);

        } else {
            LOG_ORDER_INFO("[ORDER] Unknown order event type: {}", type);
        }

    } catch (const std::exception& e) {
        LOG_ORDER_ERROR("[ORDER] Error processing order event: {}", e.what());
        LOG_ORDER_ERROR("[ORDER] Message: {}", msg.dump());
    }
}

void OrderManager::set_fill_callback(std::function<void(const Order&)> callback) {
    fill_callback_ = callback;
}

void OrderManager::set_error_callback(std::function<void(const Order&, std::string)> callback) {
    error_callback_ = callback;
}

bool OrderManager::has_pending_order(const std::string& order_id) const {
    return pending_orders_.find(order_id) != pending_orders_.end();
}

Order OrderManager::get_order(const std::string& order_id) const {
    auto it = pending_orders_.find(order_id);
    if (it == pending_orders_.end()) {
        throw std::runtime_error("Order not found: " + order_id);
    }
    return it->second;
}

uint64_t OrderManager::current_timestamp_ms() {
    auto now = std::chrono::system_clock::now();
    auto duration = now.time_since_epoch();
    return std::chrono::duration_cast<std::chrono::milliseconds>(duration).count();
}
