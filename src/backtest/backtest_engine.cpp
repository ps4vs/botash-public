#include "backtest/backtest_engine.hpp"
#include <iostream>
#include <iomanip>

namespace backtest {

BacktestEngine::BacktestEngine(const std::string& data_path,
                               TradingStrategy* strategy,
                               const Config& config)
    : data_loader_(data_path)
    , strategy_(strategy)
    , config_(config)
    , yes_book_("temp_yes")   // Will be initialized properly when loading data
    , no_book_("temp_no")     // Will be initialized properly when loading data
    , available_capital_(config.initial_capital)
    , current_time_ms_(0)
    , in_position_(false)
    , position_entry_price_(0.0)
    , position_size_(0.0)
    , position_entry_time_(0)
    , take_profit_price_(0.0)
    , stop_loss_price_(0.0)
{
    // Initialize mock order manager
    order_manager_ = std::make_unique<MockOrderManager>(config.fill_config);

    // Reserve space for equity curve
    equity_curve_.reserve(10000);
    equity_curve_.push_back(available_capital_);
}

BacktestResult BacktestEngine::run() {
    log("Starting backtest...");

    // Load data
    data_loader_.load();
    auto events = data_loader_.get_events();
    auto metadata = data_loader_.get_metadata();

    log("Processing " + std::to_string(events.size()) + " events...");

    // Initialize order books with token IDs
    yes_book_ = OrderBook(metadata.yes_token_id);
    no_book_ = OrderBook(metadata.no_token_id);

    // Process events
    for (size_t i = 0; i < events.size(); ++i) {
        process_event(events[i], i);

        // Log progress
        if (i % (std::max(events.size() / 10, size_t(1))) == 0) {
            log_progress(i, events.size());
        }
    }

    log_progress(events.size(), events.size());
    log("Backtest complete!");

    // Calculate metrics
    auto metrics = MetricsCalculator::calculate(
        trades_,
        positions_,
        equity_curve_,
        config_.initial_capital);

    // Build result
    BacktestResult result;
    result.metrics = metrics;
    result.trades = trades_;
    result.positions = positions_;
    result.equity_curve = equity_curve_;
    result.metadata = metadata;
    result.strategy_name = strategy_ ? strategy_->get_name() : "Unknown";

    // Store config as JSON
    result.config = {
        {"initial_capital", config_.initial_capital},
        {"position_size", config_.position_size},
        {"use_realistic_fills", config_.fill_config.use_realistic_fills},
        {"slippage_bps", config_.fill_config.slippage_bps},
        {"fill_delay_ms", config_.fill_config.fill_delay_ms}
    };

    return result;
}

void BacktestEngine::process_event(const MarketEvent& event, size_t event_index) {
    current_time_ms_ = event.timestamp_ms;

    // Update order books
    update_order_book(event);

    // Update order manager with latest book state
    order_manager_->update_order_books(yes_book_, no_book_);

    // Process pending orders (check for fills)
    order_manager_->process_pending_orders(current_time_ms_);

    // Check for entry/exit opportunities (skip metadata events)
    if (event.type != MarketEvent::METADATA) {
        check_exit_opportunity(current_time_ms_);
        check_entry_opportunity(current_time_ms_);
    }

    // Record state periodically
    if (event_index % 100 == 0) {
        record_state(current_time_ms_);
    }
}

void BacktestEngine::update_order_book(const MarketEvent& event) {
    if (event.type == MarketEvent::METADATA) {
        return;  // Skip metadata events
    }

    std::string asset_id = event.data.value("asset", "");
    OrderBook* target_book = nullptr;

    if (asset_id == yes_book_.get_asset_id()) {
        target_book = &yes_book_;
    } else if (asset_id == no_book_.get_asset_id()) {
        target_book = &no_book_;
    } else {
        return;  // Unknown asset
    }

    if (event.type == MarketEvent::BOOK_SNAPSHOT) {
        // Full snapshot
        auto bids = event.data.value("bids", nlohmann::json::array());
        auto asks = event.data.value("asks", nlohmann::json::array());
        std::string hash = "";  // Not stored in backtest data

        target_book->apply_snapshot(bids, asks, hash, event.timestamp_ms);

    } else if (event.type == MarketEvent::PRICE_CHANGE) {
        // Delta update
        double price = event.data.value("price", 0.0);
        double size = event.data.value("size", 0.0);
        std::string side = event.data.value("side", "");

        target_book->apply_delta(price, size, side, event.timestamp_ms);
    }
}

void BacktestEngine::check_entry_opportunity(uint64_t) {
    if (!strategy_) return;

    // Check if we already have a position
    if (in_position_) {
        return;
    }

    // Check if we have enough capital
    if (config_.enforce_capital_limits && available_capital_ < config_.position_size) {
        return;
    }

    // Get strategy signal
    auto opportunity = strategy_->evaluate_opportunity(
        yes_book_, no_book_,
        yes_book_.get_asset_id(), no_book_.get_asset_id()
    );

    if (opportunity.is_valid && !opportunity.entry_orders.empty()) {
        // Use first entry order
        const auto& entry = opportunity.entry_orders[0];

        // Open position with strategy signal price
        open_position(entry.token_id, entry.price, entry.size);

        // Set take profit and stop loss from strategy config
        auto config = strategy_->get_config();
        take_profit_price_ = entry.price + (config.take_profit_ticks * 0.01);
        stop_loss_price_ = entry.price - (config.stop_loss_ticks * 0.01);

        log("Entry signal: " + entry.token_id.substr(0, 8) + "... at " +
            std::to_string(entry.price));
    }
}

void BacktestEngine::check_exit_opportunity(uint64_t) {
    if (!in_position_) return;

    // Get current price for the position token
    const OrderBook& position_book = (position_token_id_ == yes_book_.get_asset_id())
                                     ? yes_book_
                                     : no_book_;

    if (!position_book.is_valid()) return;

    double current_price = position_book.get_best_bid();  // Exit price (we sell)

    // Check take profit
    if (take_profit_price_ > 0.0 && current_price >= take_profit_price_) {
        close_position(current_price, "take_profit");
        log("Take profit hit at " + std::to_string(current_price));
        return;
    }

    // Check stop loss
    if (stop_loss_price_ > 0.0 && current_price <= stop_loss_price_) {
        close_position(current_price, "stop_loss");
        log("Stop loss hit at " + std::to_string(current_price));
        return;
    }
}

void BacktestEngine::record_state(uint64_t) {
    // Calculate current equity
    double open_pnl = 0.0;
    if (in_position_) {
        const OrderBook& position_book = (position_token_id_ == yes_book_.get_asset_id())
                                         ? yes_book_
                                         : no_book_;
        if (position_book.is_valid()) {
            double current_price = position_book.get_best_bid();
            open_pnl = (current_price - position_entry_price_) * position_size_;
        }
    }

    double current_equity = available_capital_ + open_pnl;
    equity_curve_.push_back(current_equity);
}

void BacktestEngine::open_position(const std::string& token_id,
                                   double entry_price,
                                   double size) {
    in_position_ = true;
    position_token_id_ = token_id;
    position_entry_price_ = entry_price;
    position_size_ = size;
    position_entry_time_ = current_time_ms_;

    // Deduct capital
    double cost = size * entry_price;
    if (config_.enforce_capital_limits) {
        available_capital_ -= cost;
    }

    log("Position opened: " + token_id.substr(0, 8) + "... " +
        "size=" + std::to_string(size) + " @ " + std::to_string(entry_price));
}

void BacktestEngine::close_position(double exit_price, const std::string& reason) {
    if (!in_position_) return;

    // Calculate P&L
    double pnl = (exit_price - position_entry_price_) * position_size_;

    // Return capital plus P&L
    double cost = position_size_ * position_entry_price_;
    available_capital_ += cost + pnl;

    // Record position
    PositionRecord record;
    record.position_id = std::to_string(positions_.size() + 1);
    record.entry_time_ms = position_entry_time_;
    record.exit_time_ms = current_time_ms_;
    record.token_id = position_token_id_;
    record.entry_price = position_entry_price_;
    record.exit_price = exit_price;
    record.size = position_size_;
    record.pnl = pnl;
    record.exit_reason = reason;

    positions_.push_back(record);

    log("Position closed: " + position_token_id_.substr(0, 8) + "... " +
        "P&L=" + std::to_string(pnl) + " (" + reason + ")");

    // Clear position state
    in_position_ = false;
    position_token_id_.clear();
    position_size_ = 0.0;
    position_entry_price_ = 0.0;
    position_entry_time_ = 0;
    take_profit_price_ = 0.0;
    stop_loss_price_ = 0.0;

    // Record state after position close
    record_state(current_time_ms_);
}

void BacktestEngine::log(const std::string& message) {
    if (config_.verbose_logging) {
        std::cout << "[Backtest] " << message << std::endl;
    }
}

void BacktestEngine::log_progress(size_t current, size_t total) {
    int percent = (current * 100) / total;
    std::cout << "\rProgress: " << std::setw(3) << percent << "% ("
              << current << "/" << total << " events)" << std::flush;

    if (current == total) {
        std::cout << std::endl;
    }
}

} // namespace backtest
