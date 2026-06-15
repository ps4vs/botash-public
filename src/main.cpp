/**
 * @file main.cpp
 * @brief Polymarket Arbitrage Bot - Main Entry Point
 * @author Subhash Padala
 *
 */

#include <iostream>
#include <string>
#include <chrono>
#include <ctime>
#include <csignal>
#include <cstdlib>
#include <thread>
#include <atomic>
#include "config.hpp"
#include "http_client.hpp"
#include "websocket_client.hpp"
#include "order_book.hpp"
#include "btc_price_tracker.hpp"
// #include "arbitrage_strategy.hpp"
// #include "trading_strategy.hpp"
// #include "strategy_factory.hpp"
// #include "order_manager.hpp"
// #include "position_tracker.hpp"
#include "logger.hpp"
// #include "shared_state.hpp"
#include "market_utils.hpp"
#include "data_recorder.hpp"
#include <unordered_map>
#include <fstream>

// Global pointers for signal handler
// WebSocketClient* g_user_ws = nullptr;
WebSocketClient* g_market_ws = nullptr;
BtcPriceTracker* g_btc_tracker = nullptr;

/**
 * @brief Signal handler for graceful shutdown (CTRL+C)
 */
void signal_handler(int signal) {
    if (signal == SIGINT) {
        LOG_SIGNAL_INFO("\n[SIGNAL] CTRL+C detected, shutting down gracefully...");
        // if (g_user_ws)
        //     g_user_ws->stop();
        if (g_market_ws)
            g_market_ws->stop();
        if (g_btc_tracker)
            g_btc_tracker->close();
    }
}

/**
 * @brief Main entry point for the trading bot
 *
 * Initialization flow:
 * 1. Load configuration (API keys, parameters)
 * 2. Initialize Polymarket client
 * 3. Connect to WebSocket
 * 4. Subscribe to BTC 15-min markets
 * 5. Start event loop
 *
 * @return Exit code (0 for success)
 */


int main(int argc, char* argv[]) {
    // ========== PARSE COMMAND-LINE ARGUMENTS ==========
    MarketType market_type = MarketType::FIFTEEN_MINUTE;  // Default
    // StrategyType strategy_type = StrategyType::MOMENTUM;  // Default

    if (argc >= 2) {
        try {
            market_type = MarketUtils::parse_market_type(argv[1]);
        } catch (const std::exception& e) {
            std::cerr << "Error: " << e.what() << std::endl;
            std::cerr << "Usage: " << argv[0] << " [15m|1h] [strategy]" << std::endl;
            std::cerr << "  15m - Trade 15-minute markets (default)" << std::endl;
            std::cerr << "  1h  - Trade 1-hour markets" << std::endl;
            // std::cerr << "  strategy - momentum (default) | twoleg | arbitrage" << std::endl;
            return 1;
        }
    }

    // if (argc >= 3) {
    //     try {
    //         strategy_type = StrategyFactory::parse_strategy_name(argv[2]);
    //     } catch (const std::exception& e) {
    //         std::cerr << "Error: Invalid strategy name: " << argv[2] << std::endl;
    //         std::cerr << "Available strategies: momentum, twoleg, arbitrage" << std::endl;
    //         return 1;
    //     }
    // }

    // ========== INITIALIZE LOGGER ==========
    // Calculate market slug for logger (before any logging)
    std::time_t window_start = (market_type == MarketType::FIFTEEN_MINUTE)
        ? MarketUtils::get_next_15m_window()
        : MarketUtils::get_next_1h_window_et();

    std::string market_slug = MarketUtils::generate_slug(window_start, market_type);
    Logger::instance().initialize(market_slug);

    // Now we can use logger
    LOG_APP_INFO("==================================");
    LOG_APP_INFO("  Polymarket Arbitrage Bot v0.1  ");
    LOG_APP_INFO("==================================");
    LOG_APP_INFO("Market Type: {}", MarketUtils::market_type_name(market_type));
    // LOG_APP_INFO("Strategy: {}", StrategyFactory::strategy_name(strategy_type));
    LOG_APP_INFO("");

    // ========== FETCH MARKET ==========
    Config config("config/api_keys.json");

    MarketInfo market_info;
    try {
        market_info = MarketUtils::get_active_market(market_type);
    } catch (const std::exception& e) {
        LOG_APP_ERROR("Failed to fetch market: {}", e.what());
        return 1;
    }

    // // ========== LOAD STRATEGY CONFIG ==========
    // StrategyConfig strat_config;
    // try {
    //     // Try to load from config/strategy_config.json
    //     std::ifstream strategy_file("config/strategy_config.json");
    //     if (strategy_file.good()) {
    //         nlohmann::json strategy_json;
    //         strategy_file >> strategy_json;
    //
    //         std::string strategy_name = StrategyFactory::strategy_name(strategy_type);
    //         if (strategy_json.contains(strategy_name)) {
    //             auto& s = strategy_json[strategy_name];
    //             if (s.contains("position_size")) strat_config.position_size = s["position_size"];
    //             if (s.contains("take_profit_ticks")) strat_config.take_profit_ticks = s["take_profit_ticks"];
    //             if (s.contains("stop_loss_ticks")) strat_config.stop_loss_ticks = s["stop_loss_ticks"];
    //             if (s.contains("stop_loss_delay_ms")) strat_config.stop_loss_delay_ms = s["stop_loss_delay_ms"];
    //             if (s.contains("fee_percentage")) strat_config.fee_percentage = s["fee_percentage"];
    //             LOG_APP_INFO("Loaded strategy config from file");
    //         }
    //     } else {
    //         LOG_APP_INFO("No strategy config found, using defaults");
    //     }
    // } catch (const std::exception& e) {
    //     LOG_APP_WARN("Failed to load strategy config: {}, using defaults", e.what());
    // }
    //
    // // Log strategy configuration
    // LOG_APP_INFO("Strategy Config:");
    // LOG_APP_INFO("  Position Size: {} shares", strat_config.position_size);
    // LOG_APP_INFO("  Take Profit: +{} ticks", strat_config.take_profit_ticks);
    // LOG_APP_INFO("  Stop Loss: -{} ticks", strat_config.stop_loss_ticks);
    // LOG_APP_INFO("  Stop Loss Delay: {}ms", strat_config.stop_loss_delay_ms);
    // LOG_APP_INFO("");

    // Initialize data recorder for backtesting
    DataRecorder data_recorder(
        market_slug,
        config.enable_data_recording(),
        config.data_recording_path()
    );
    if (config.enable_data_recording()) {
        data_recorder.start_recording();
        LOG_APP_INFO("Data recording enabled for backtesting");
    }

    // ===== Generate Fresh API Credentials =====
    LOG_AUTH_INFO("\n=== Polymarket Authentication ===");

    // Skip Python credential generation when using Builder mode
    // Builder mode handles all authentication internally via poly_init_builder()
    if (config.use_builder()) {
        LOG_AUTH_INFO("[AUTH] Builder mode enabled - skipping Python credential generation");
        LOG_AUTH_INFO("[AUTH] Rust FFI will handle all authentication internally");
    } else {
        LOG_AUTH_INFO("[AUTH] Generating fresh API credentials...");
        LOG_AUTH_INFO("[AUTH] Running: python3 scripts/generate_api_keys.py");

        int result = std::system("python3 scripts/generate_api_keys.py");

        if (result != 0) {
            LOG_AUTH_ERROR("[ERROR/AUTH] Failed to generate API credentials!");
            LOG_AUTH_ERROR("[ERROR/AUTH] Please ensure py-clob-client is installed: pip3 install py-clob-client");
            return 1;
        }

        LOG_AUTH_INFO("[AUTH] Credentials generated! Reloading config...");

        // Reload config to get the new credentials
        try {
            config = Config("config/api_keys.json");
        } catch (const std::exception& e) {
            LOG_AUTH_ERROR("[ERROR/AUTH] Failed to reload config: {}", e.what());
            return 1;
        }

        // Verify credentials were actually generated
        if (config.api_key().empty() || config.api_secret().empty() || config.api_passphrase().empty()) {
            LOG_AUTH_ERROR("[ERROR/AUTH] Credentials still missing after generation!");
            return 1;
        }

        LOG_AUTH_INFO("[AUTH] ✅ Fresh credentials generated and loaded!");
        LOG_AUTH_INFO("[AUTH] API Key: {}", config.api_key());
    }

    // Record market metadata for backtesting
    data_recorder.record_metadata(
        market_slug,
        market_info.up_token_id,
        market_info.down_token_id
    );

    // ========== TWO-THREAD ARCHITECTURE ==========
    // LOG_APP_INFO("\n=== Initializing Two-Thread Trading System ===");
    // LOG_APP_INFO("[ARCHITECTURE] Market Thread: WebSocket data + strategy evaluation");
    // LOG_APP_INFO("[ARCHITECTURE] Order Thread: Order execution + fills");

    // // Create strategy instance
    // auto strategy = StrategyFactory::create(strategy_type, strat_config);
    // LOG_APP_INFO("Initialized strategy: {}", strategy->get_name());

    // Market I/O context (Thread 1: market data processing)
    boost::asio::io_context market_ioc;
    WebSocketClient market_ws(market_ioc, "ws-subscriptions-clob.polymarket.com", "443", "/ws/market");
    BtcPriceTracker btc_tracker(market_ioc);

    // // Order I/O context (Thread 2: order execution - CRITICAL PATH)
    // boost::asio::io_context order_ioc;
    // WebSocketClient user_ws(order_ioc, "ws-subscriptions-clob.polymarket.com", "443", "/ws/user");
    // HttpClient rest_client(order_ioc, "clob.polymarket.com", "443");
    // OrderManager order_manager(order_ioc, rest_client, config);
    // PositionTracker position_tracker(order_manager, strategy.get());

    // // Shared state for cross-thread communication
    // SharedPositionState shared_position;

    // Prepare WebSocket subscription messages
    nlohmann::json token_ids_array = nlohmann::json::array({
        market_info.up_token_id,
        market_info.down_token_id
    });

    nlohmann::json  market_sub_msg = {
        {"assets_ids", token_ids_array},
        {"type", "market"},
        {"custom_feature_enabled", true}
    };

    // nlohmann::json user_sub_msg = {
    //     {"markets", nlohmann::json::array()},
    //     {"type", "user"},
    //     {"auth", {
    //         { "apiKey", config.api_key()},
    //         {"secret", config.api_secret()},
    //         {"passphrase", config.api_passphrase()}
    //         }
    //     }
    // };

    // Register signal handler for graceful shutdown
    // g_user_ws = &user_ws;
    g_market_ws = &market_ws;
    g_btc_tracker = &btc_tracker;

    std::signal(SIGINT, signal_handler);
    LOG_APP_INFO("Press CTRL+C to exit gracefully");

    // Market thread components (order books + strategy)
    std::unordered_map<std::string, OrderBook> order_books;
    std::string up_token_id = market_info.up_token_id;
    std::string down_token_id = market_info.down_token_id;

    // // Set order fill callback (runs in ORDER THREAD)
    // order_manager.set_fill_callback([&](const Order& order) {
    //     LOG_MAIN_ORDER_INFO("[MAIN] Order filled callback: {}...", order.order_id.substr(0, 16));
    //
    //     // Route to position tracker based on state AND order identity
    //     if (position_tracker.get_state() == PositionState::FIRST_ORDER_PENDING) {
    //         // First order fill
    //         LOG_MAIN_ORDER_INFO("[MAIN] Processing as FIRST order fill");
    //         position_tracker.on_first_order_filled(order);
    //
    //         // Update shared state for market thread
    //         boost::asio::post(market_ioc, [&, price = order.price]() {
    //             shared_position.in_position = true;
    //             shared_position.exit_order_placed = false;
    //             shared_position.needs_exit_monitoring = strategy->should_monitor_exit();
    //             shared_position.position_token_id = order.token_id;
    //             shared_position.entry_price = price;
    //
    //             if (strategy->should_monitor_exit()) {
    //                 const auto& config = strategy->get_config();
    //                 shared_position.take_profit_price = price + (config.take_profit_ticks * 0.01);
    //                 shared_position.stop_loss_price = price - (config.stop_loss_ticks * 0.01);
    //             }
    //
    //             shared_position.entry_time_ms =
    //                 std::chrono::duration_cast<std::chrono::milliseconds>(
    //                     std::chrono::system_clock::now().time_since_epoch()
    //                 ).count();
    //             LOG_MAIN_ORDER_INFO("[SYNC] Position state updated for market thread");
    //         });
    //
    //     } else if (position_tracker.get_state() == PositionState::FIRST_ORDER_FILLED) {
    //         // Could be duplicate first order event OR second order fill
    //         // Check if this is the same order as first_order (duplicate event)
    //         auto first_order_id = position_tracker.get_first_order_id();
    //
    //         if (!first_order_id.empty() && order.order_id == first_order_id) {
    //             // Duplicate event for first order (PLACEMENT → MINED → CONFIRMED → MATCHED)
    //             LOG_MAIN_ORDER_INFO("[MAIN] Ignoring duplicate fill event for first order");
    //             return;
    //         }
    //
    //         // This is the second order fill
    //         LOG_MAIN_ORDER_INFO("[MAIN] Processing as SECOND order fill");
    //         position_tracker.on_second_order_filled(order);
    //
    //         // Clear position state
    //         boost::asio::post(market_ioc, [&]() {
    //             shared_position.in_position = false;
    //             shared_position.exit_order_placed = false;
    //             LOG_MAIN_ORDER_INFO("[SYNC] Position cleared for market thread");
    //         });
    //     } else {
    //         LOG_MAIN_ORDER_INFO("[MAIN] Ignoring fill event in state: {}",
    //                            static_cast<int>(position_tracker.get_state()));
    //     }
    // });
    //
    // // Set order error callback (runs in ORDER THREAD)
    // order_manager.set_error_callback([&](const Order& order, std::string reason) {
    //     position_tracker.on_order_failed(order, reason);
    //
    //     // Clear position state on error
    //     boost::asio::post(market_ioc, [&]() {
    //         shared_position.in_position = false;
    //         shared_position.exit_order_placed = false;
    //     });
    // });

    // Connect BTC tracker
    btc_tracker.async_connect([](boost::system::error_code ec) {
        if (ec) {
            LOG_APP_ERROR("[BTC] Connection failed: {}", ec.message());
        } else {
            LOG_APP_INFO("[BTC] ✅ Ready");
        }
    });

    LOG_APP_INFO("=== Trading System Ready ===");

    // Helper function to process market events
    auto process_market_event = [&](const nlohmann::json& json) {
        std::string event_type = json["event_type"];

        if (event_type == "book") {
            // Initial order book snapshot
            std::string asset_id = json["asset_id"];

            // Create order book if doesn't exist
            if (order_books.find(asset_id) == order_books.end()) {
                order_books.emplace(asset_id, OrderBook(asset_id));
            }

            // Apply snapshot
            uint64_t timestamp = std::stoull(json["timestamp"].get<std::string>());
            order_books.at(asset_id).apply_snapshot(
                json["bids"],
                json["asks"],
                json["hash"],
                timestamp
            );

            // Record snapshot for backtesting
            data_recorder.record_book_snapshot(
                asset_id,
                json["bids"],
                json["asks"],
                timestamp
            );

            // Print initial state (0 = print all levels)
            order_books.at(asset_id).print_top_n(5);

        } else if (event_type == "price_change") {
            // Incremental order book update
            for (const auto& change : json["price_changes"]) {
                std::string asset_id = change["asset_id"];

                if (order_books.find(asset_id) != order_books.end()) {
                    double price = std::stod(change["price"].get<std::string>());
                    double size = std::stod(change["size"].get<std::string>());
                    std::string side = change["side"];
                    uint64_t timestamp = std::stoull(json["timestamp"].get<std::string>());

                    order_books.at(asset_id).apply_delta(
                        price, size, side, timestamp
                    );

                    // Record price change for backtesting
                    data_recorder.record_price_change(
                        asset_id, price, size, side, timestamp
                    );
                }
            }

            // Arbitrage detection: Check if UP + DOWN prices deviate from $1.00
            if (order_books.count(up_token_id) && order_books.count(down_token_id)) {
                auto& up_book = order_books.at(up_token_id);
                auto& down_book = order_books.at(down_token_id);

                if (up_book.is_valid() && down_book.is_valid()) {
                    double up_bid = up_book.get_best_bid();
                    double down_bid = down_book.get_best_bid();
                    double up_ask = up_book.get_best_ask();
                    double down_ask = down_book.get_best_ask();

                    double implied_sell = up_bid + down_bid;  // Revenue if we sell both
                    double implied_buy = up_ask + down_ask;   // Cost if we buy both

                    // // ===== EXIT CONDITION MONITORING (MARKET THREAD) =====
                    // if (shared_position.in_position.load() &&
                    //     !shared_position.exit_order_placed.load() &&
                    //     shared_position.needs_exit_monitoring.load()) {
                    //
                    //     // Determine which book to check
                    //     const OrderBook* position_book = nullptr;
                    //     if (shared_position.position_token_id == up_token_id) {
                    //         position_book = &up_book;
                    //     } else if (shared_position.position_token_id == down_token_id) {
                    //         position_book = &down_book;
                    //     }
                    //
                    //     if (position_book && position_book->is_valid()) {
                    //         bool should_take_profit = false;
                    //         bool should_stop_loss = false;
                    //
                    //         bool should_exit = strategy->check_exit_conditions(
                    //             *position_book,
                    //             shared_position.entry_price,
                    //             shared_position.entry_time_ms,
                    //             should_take_profit,
                    //             should_stop_loss
                    //         );
                    //
                    //         if (should_exit) {
                    //             shared_position.exit_order_placed = true;  // Prevent duplicate exits
                    //
                    //             // Post exit command to ORDER THREAD
                    //             boost::asio::post(order_ioc, [&]() {
                    //                 position_tracker.check_exit_conditions(up_book, down_book);
                    //             });
                    //         }
                    //     }
                    // }
                    //
                    // // ===== SECOND LEG PLACEMENT RETRY (MARKET THREAD) =====
                    // // For two-leg strategies, retry placing second leg with fresh order books
                    // // This runs on market thread where order books are continuously updated
                    // boost::asio::post(order_ioc, [&, up_book, down_book]() {
                    //     position_tracker.try_place_second_leg(up_book, down_book);
                    // });
                    //
                    // // ===== ENTRY OPPORTUNITY DETECTION (MARKET THREAD) =====
                    // // For TwoLeg strategy, no price threshold - let strategy decide
                    // // For other strategies, keep 0.63 threshold for directional bias
                    // double max_side = std::max(up_ask, down_ask);
                    // bool should_evaluate = !shared_position.in_position.load() &&
                    //                       (strategy->get_name() == "TwoLegMomentumStrategy" || max_side > 0.63);
                    //
                    // if (should_evaluate) {
                    //     // Evaluate opportunity with strategy
                    //     auto opp = strategy->evaluate_opportunity(
                    //         up_book, down_book, up_token_id, down_token_id);
                    //
                    //     if (opp.is_valid) {
                    //         LOG_MARKET_INFO("\n🚨 [TRADING OPPORTUNITY]");
                    //         LOG_MARKET_INFO("   {}", opp.decision_reason);
                    //         LOG_MARKET_INFO("   Expected profit: ${:.4f}\n", opp.expected_profit);
                    //
                    //         // Note: For now, we still need ArbitrageOpportunity for position_tracker
                    //         // This will be refactored in a future update
                    //         // Convert TradingOpportunity to ArbitrageOpportunity
                    //         if (strategy->get_name() == "MomentumStrategy" && opp.entry_orders.size() == 1) {
                    //             ArbitrageOpportunity arb_opp;
                    //             arb_opp.is_valid = true;
                    //             arb_opp.first_token_id = opp.entry_orders[0].token_id;
                    //             arb_opp.first_order_outcome = opp.metadata.contains("expensive_side") &&
                    //                                            opp.metadata["expensive_side"] == "YES" ?
                    //                                            OutcomeType::YES : OutcomeType::NO;
                    //             arb_opp.second_order_outcome = (arb_opp.first_order_outcome == OutcomeType::YES) ?
                    //                                             OutcomeType::NO : OutcomeType::YES;
                    //             arb_opp.first_price = opp.metadata.value("entry_price", 0.0);
                    //             arb_opp.decision_reason = opp.decision_reason;
                    //             arb_opp.profit_per_share = opp.expected_profit;
                    //             arb_opp.ticks_below_ask = 0;  // Market order
                    //
                    //             // Post entry command to ORDER THREAD
                    //             boost::asio::post(order_ioc, [&, arb_opp, up_book, down_book]() {
                    //                 if (position_tracker.can_start_new_arbitrage()) {
                    //                     position_tracker.start_new_arbitrage(arb_opp, up_book, down_book);
                    //                 }
                    //             });
                    //         } else if (strategy->get_name() == "TwoLegMomentumStrategy" && opp.entry_orders.size() == 1) {
                    //             // Two-leg strategy: convert with second leg info
                    //             ArbitrageOpportunity arb_opp;
                    //             arb_opp.is_valid = true;
                    //             arb_opp.first_token_id = opp.entry_orders[0].token_id;
                    //             arb_opp.first_order_outcome = opp.metadata.contains("first_outcome") &&
                    //                                            opp.metadata["first_outcome"] == "YES" ?
                    //                                            OutcomeType::YES : OutcomeType::NO;
                    //             arb_opp.second_order_outcome = (arb_opp.first_order_outcome == OutcomeType::YES) ?
                    //                                             OutcomeType::NO : OutcomeType::YES;
                    //             arb_opp.second_token_id = opp.metadata.value("second_token_id", "");
                    //             arb_opp.first_price = 0.0;  // Will be filled on execution
                    //             arb_opp.second_price = opp.metadata.value("second_price_target", 0.0);
                    //             arb_opp.decision_reason = opp.decision_reason;
                    //             arb_opp.profit_per_share = opp.expected_profit / strategy->get_config().position_size;
                    //             arb_opp.ticks_below_ask = 0;  // Will place second order at market
                    //             arb_opp.stronger_momentum = 1.0;  // Metadata flag for two-leg
                    //
                    //             // Post entry command to ORDER THREAD
                    //             boost::asio::post(order_ioc, [&, arb_opp, up_book, down_book]() {
                    //                 if (position_tracker.can_start_new_arbitrage()) {
                    //                     position_tracker.start_new_arbitrage(arb_opp, up_book, down_book);
                    //                 }
                    //             });
                    //         }
                    //     }
                    // }

                    // Market health logging (every 10th update to reduce spam)
                    static size_t update_counter = 0;
                    if (++update_counter % 10 == 0) {
                        LOG_MARKET_INFO("[MARKET] UP: ${:.4f}/{:.4f} | DOWN: ${:.4f}/{:.4f} | Implied: ${:.4f} / ${:.4f} | Spread: {:.2f}/{:.2f} bps",
                                  up_bid, up_ask, down_bid, down_ask, implied_sell, implied_buy,
                                  up_book.get_spread_bps(), down_book.get_spread_bps());
                    }
                }
            }

        } else if (event_type == "last_trade_price") {
            // Log trades
            LOG_MARKET_INFO("[TRADE] {} {} @ ${}", json["side"].get<std::string>(), json["size"].dump(), json["price"].dump());
        }
    };

    market_ws.set_message_handler([&](const std::string& msg) {
        auto json = nlohmann::json::parse(msg);

        // Handle array messages (initial snapshots for multiple assets)
        if (json.is_array()) {
            for (const auto& item : json) {
                if (item.is_object() && item.contains("event_type")) {
                    process_market_event(item);
                }
            }
            return;
        }

        // Handle single object messages
        if (!json.is_object()) {
            LOG_MARKET_INFO("[MARKET] Unexpected message type: {}", json.dump());
            return;
        }

        // Check if event_type exists
        if (!json.contains("event_type")) {
            LOG_MARKET_INFO("[MARKET] No event_type: {}", json.dump());
            return;
        }

        // Process single event
        process_market_event(json);
    });

    market_ws.set_error_handler([&](const std::string& error) {
        LOG_MARKET_INFO("[ERROR/MARKET_CHANNEL]: {}", error);
    });
    market_ws.async_connect([&](boost::system::error_code ec) {
        if (ec) {
            LOG_MARKET_INFO("[ERROR/MARKET_CHANNEL] Connection failed: {}", ec.message());
            return;
        }

        market_ws.async_subscribe(market_sub_msg, [&](boost::system::error_code ec) {
            if(ec) {
                LOG_MARKET_INFO("[ERROR/MARKET_CHANNEL] Subscribe failed: {}", ec.message());
                return;
            }

            // Start operations
            market_ws.start_read_loop(); // Read messages continously
            market_ws.start_ping_timer();  // Ping every 30s
        });
    });

    // user_ws.set_message_handler([&](const std::string& msg) {
    //     auto json = nlohmann::json::parse(msg);
    //
    //     // Process order updates (fills, status changes)
    //     if (json.contains("event_type")) {
    //         std::string event_type = json["event_type"].get<std::string>();
    //         // Updated to match Polymarket official event types: "trade" and "order"
    //         if (event_type == "trade" || event_type == "order") {
    //             order_manager.on_order_update(json);
    //         } else {
    //             LOG_MARKET_INFO("[USER CHANNEL] {}: {}", event_type, json.dump());
    //         }
    //     } else {
    //         LOG_MARKET_INFO("[USER CHANNEL]: {}", json.dump());
    //     }
    // });
    // user_ws.set_error_handler([&](const std::string& error) {
    //     LOG_MARKET_INFO("[ERROR/USER_CHANNEL]: {}", error);
    // });
    // user_ws.async_connect([&](boost::system::error_code ec) {
    //     if (ec) {
    //         LOG_MARKET_INFO("[ERROR/USER_CHANNEL] Connection failed: {}", ec.message());
    //         return;
    //     }
    //     user_ws.async_subscribe(user_sub_msg, [&](boost::system::error_code ec) {
    //             if(ec) {
    //                 LOG_MARKET_INFO("[ERROR/USER_CHANNEL] Subscribe failed: {}", ec.message());
    //                 return;
    //             }
    //
    //             // Start operations
    //             user_ws.start_read_loop(); // Read messages continously
    //             user_ws.start_ping_timer(); // Ping every 30s
    //     });
    // });

    // ========== LAUNCH TWO THREADS ==========
    LOG_APP_INFO("\n=== Launching Two Threads ===");

    // Launch market thread (market data processing)
    std::thread market_thread([&]() {
        LOG_APP_INFO("[MARKET THREAD] Started");
        market_ioc.run();
        LOG_APP_INFO("[MARKET THREAD] Stopped");
    });

    // // Launch order thread (order execution - CRITICAL PATH)
    // std::thread order_thread([&]() {
    //     LOG_APP_INFO("[ORDER THREAD] Started");
    //     order_ioc.run();
    //     LOG_APP_INFO("[ORDER THREAD] Stopped");
    // });

    LOG_APP_INFO("=== Threads Running ===");
    LOG_APP_INFO("Press CTRL+C to shutdown gracefully");

    // Wait for threads to complete
    market_thread.join();
    // order_thread.join();

    // Stop data recording
    if (config.enable_data_recording()) {
        data_recorder.stop_recording();
        LOG_APP_INFO("Data recording stopped");
    }

    // Clean up global pointers
    // g_user_ws = nullptr;
    g_market_ws = nullptr;
    g_btc_tracker = nullptr;

    LOG_APP_INFO("Program finished!");

    return 0;
}
