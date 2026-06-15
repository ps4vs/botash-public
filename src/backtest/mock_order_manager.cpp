#include "backtest/mock_order_manager.hpp"
#include <iostream>
#include <sstream>
#include <iomanip>
#include <chrono>
#include <cmath>

namespace backtest {

MockOrderManager::MockOrderManager(const Config& config)
    : config_(config)
    , yes_book_("temp_yes")
    , no_book_("temp_no")
    , order_counter_(0)
    , filled_counter_(0)
    , partial_fills_counter_(0)
{
}

std::string MockOrderManager::generate_order_id() {
    std::stringstream ss;
    ss << "MOCK_" << std::setfill('0') << std::setw(8) << (++order_counter_);
    return ss.str();
}

void MockOrderManager::set_fill_callback(std::function<void(const Order&)> cb) {
    fill_callback_ = cb;
}

void MockOrderManager::set_error_callback(
    std::function<void(const Order&, const std::string&)> cb)
{
    error_callback_ = cb;
}

void MockOrderManager::update_order_books(const OrderBook& yes_book,
                                         const OrderBook& no_book) {
    std::lock_guard<std::mutex> lock(mutex_);
    yes_book_ = yes_book;
    no_book_ = no_book;
}

void MockOrderManager::place_limit_order_async(
    const std::string& token_id,
    OrderSide side,
    double price,
    double size,
    const std::string&,  // order_type (unused)
    std::function<void(const Order&)> on_submit,
    std::function<void(const std::string&)>)  // on_error (unused)
{
    std::lock_guard<std::mutex> lock(mutex_);

    Order order;
    order.order_id = generate_order_id();
    order.token_id = token_id;
    order.side = side;
    order.price = price;
    order.size = size;
    order.filled_size = 0.0;
    order.status = OrderStatus::PENDING;

    pending_orders_[order.order_id] = order;

    // Call submit callback immediately
    if (on_submit) {
        on_submit(order);
    }
}

void MockOrderManager::place_market_order_async(
    const std::string& token_id,
    OrderSide side,
    double size,
    const OrderBook& order_book,
    std::function<void(const Order&)> on_submit,
    std::function<void(const std::string&)> on_error)
{
    std::lock_guard<std::mutex> lock(mutex_);

    Order order;
    order.order_id = generate_order_id();
    order.token_id = token_id;
    order.side = side;
    order.size = size;
    order.filled_size = 0.0;
    order.status = OrderStatus::PENDING;

    // Try to fill immediately if realistic fills enabled
    if (config_.use_realistic_fills) {
        bool fully_filled = simulate_market_fill(order, order_book);

        if (fully_filled) {
            order.status = OrderStatus::MATCHED;
            filled_counter_++;

            if (on_submit) {
                on_submit(order);
            }

            // Trigger fill callback
            if (fill_callback_) {
                fill_callback_(order);
            }
        } else {
            // Partial or no fill
            if (order.filled_size > 0.0) {
                order.status = OrderStatus::PARTIAL;
                partial_fills_counter_++;

                if (on_submit) {
                    on_submit(order);
                }

                if (fill_callback_) {
                    fill_callback_(order);
                }
            } else {
                // No fill - insufficient liquidity
                if (on_error) {
                    on_error("Insufficient liquidity for market order");
                }
                if (error_callback_) {
                    error_callback_(order, "Insufficient liquidity");
                }
            }
        }
    } else {
        // Simple fill at mid price
        pending_orders_[order.order_id] = order;

        if (on_submit) {
            on_submit(order);
        }
    }
}

void MockOrderManager::process_pending_orders(uint64_t) {
    std::lock_guard<std::mutex> lock(mutex_);

    std::vector<std::string> to_remove;

    // In simplified version, process all pending orders immediately
    for (auto& [order_id, order] : pending_orders_) {
        // Time to fill this order
        const OrderBook& book = (order.token_id == yes_book_.get_asset_id())
                                ? yes_book_
                                : no_book_;

        // For simplicity, treat all orders as market orders in backtest
        bool filled = simulate_market_fill(order, book);

        if (filled) {
            order.status = OrderStatus::MATCHED;
            filled_counter_++;

            if (fill_callback_) {
                fill_callback_(order);
            }

            to_remove.push_back(order_id);
        } else if (order.filled_size > 0.0) {
            // Partial fill
            order.status = OrderStatus::PARTIAL;
            partial_fills_counter_++;

            if (fill_callback_) {
                fill_callback_(order);
            }

            to_remove.push_back(order_id);
        }
    }

    // Remove filled orders
    for (const auto& id : to_remove) {
        pending_orders_.erase(id);
    }
}

bool MockOrderManager::simulate_market_fill(Order& order, const OrderBook& book) {
    // Simplified fill simulation using best bid/ask
    // In a real backtest, we'd walk the full order book, but this is a reasonable approximation

    if (!book.is_valid()) {
        return false;
    }

    double fill_price = 0.0;
    double available_size = 0.0;

    if (order.side == OrderSide::BUY) {
        // Buy at the ask price
        fill_price = book.get_best_ask();
        available_size = book.get_best_ask_size();
    } else {
        // Sell at the bid price
        fill_price = book.get_best_bid();
        available_size = book.get_best_bid_size();
    }

    // Apply slippage
    fill_price = apply_slippage(fill_price, order.side);

    // Determine fill amount (limited by available liquidity)
    double fill_amount = order.size;
    if (!config_.allow_partial_fills && fill_amount > available_size) {
        // Insufficient liquidity and partial fills not allowed
        return false;
    }

    // Partial fill if needed
    fill_amount = std::min(fill_amount, available_size);

    // Update order
    order.filled_size = fill_amount;
    order.price = fill_price;

    return order.filled_size > 0.0;
}

bool MockOrderManager::simulate_limit_fill(Order& order, const OrderBook& book) {
    // For limit orders, check if our price crosses the spread

    if (!book.is_valid()) {
        return false;
    }

    if (order.side == OrderSide::BUY) {
        // Check if our bid is >= best ask (immediate fill)
        double best_ask = book.get_best_ask();
        if (order.price >= best_ask) {
            // Would fill immediately at best ask
            order.filled_size = std::min(order.size, book.get_best_ask_size());
            order.price = apply_slippage(best_ask, OrderSide::BUY);
            return order.filled_size > 0.0;
        }
    } else {
        // Check if our ask is <= best bid (immediate fill)
        double best_bid = book.get_best_bid();
        if (order.price <= best_bid) {
            // Would fill immediately at best bid
            order.filled_size = std::min(order.size, book.get_best_bid_size());
            order.price = apply_slippage(best_bid, OrderSide::SELL);
            return order.filled_size > 0.0;
        }
    }

    return false;  // Limit order not filled (waiting in book)
}

double MockOrderManager::calculate_average_fill_price(
    double, const OrderBook& book, OrderSide side)
{
    // Simplified: just use best bid/ask
    // In production, this would walk multiple price levels

    if (!book.is_valid()) {
        return 0.0;
    }

    double price = (side == OrderSide::BUY)
        ? book.get_best_ask()
        : book.get_best_bid();

    return apply_slippage(price, side);
}

double MockOrderManager::apply_slippage(double price, OrderSide side) {
    if (config_.slippage_bps == 0.0) return price;

    double slippage = config_.slippage_bps / 10000.0;  // Convert bps to decimal

    if (side == OrderSide::BUY) {
        return price * (1.0 + slippage);  // Pay more
    } else {
        return price * (1.0 - slippage);  // Receive less
    }
}

} // namespace backtest
