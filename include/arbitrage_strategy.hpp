/**
 * @file arbitrage_strategy.hpp
 * @brief Momentum-based arbitrage strategy for Polymarket binary markets
 *
 * Strategy: Buy YES and NO shares when combined price < $1.00
 * Decision: Polymarket price momentum determines which to buy first
 * - YES momentum > NO → Buy YES first (YES under buying pressure)
 * - NO momentum > YES → Buy NO first (NO under buying pressure)
 */

#pragma once

#include "order_book.hpp"
#include "trading_strategy.hpp"
#include <string>

/**
 * @struct ArbitrageOpportunity
 * @brief Represents a detected arbitrage opportunity with execution details
 */
struct ArbitrageOpportunity {
    bool is_valid;                    // True if opportunity exists

    // Outcome ordering (which to buy first)
    OutcomeType first_order_outcome;  // YES or NO (buy this first)
    OutcomeType second_order_outcome; // Opposite of first

    // Token IDs for trading
    std::string first_token_id;
    std::string second_token_id;

    // Pricing details
    double first_price;               // Best ask for first order
    double second_price;              // Best ask for second order
    double combined_cost;             // first_price + second_price
    double profit_per_share;          // $1.00 - combined_cost

    // Decision rationale
    std::string decision_reason;      // Human-readable explanation
    double yes_momentum;              // YES price momentum (% change)
    double no_momentum;               // NO price momentum (% change)
    double yes_acceleration;          // YES price acceleration (%/s)
    double no_acceleration;           // NO price acceleration (%/s)

    // Advanced indicators
    double yes_slope;                 // YES linear regression slope ($/s)
    double no_slope;                  // NO linear regression slope ($/s)
    double yes_ema;                   // YES exponential moving average
    double no_ema;                    // NO exponential moving average
    double yes_volatility;            // YES standard deviation
    double no_volatility;             // NO standard deviation
    double yes_vwap;                  // YES volume-weighted average price
    double no_vwap;                   // NO volume-weighted average price

    // Timestamp
    uint64_t timestamp_ms;

    // Momentum data for limit order placement
    double stronger_momentum;         // Momentum of first (stronger) side
    int ticks_below_ask;              // How many ticks to place limit below ask
                                      // (0 = at ask, 1 = -$0.01, 2 = -$0.02)

    /**
     * @brief Default constructor (creates invalid opportunity)
     */
    ArbitrageOpportunity()
        : is_valid(false)
        , first_order_outcome(OutcomeType::YES)
        , second_order_outcome(OutcomeType::NO)
        , first_price(0.0)
        , second_price(0.0)
        , combined_cost(0.0)
        , profit_per_share(0.0)
        , yes_momentum(0.0)
        , no_momentum(0.0)
        , yes_acceleration(0.0)
        , no_acceleration(0.0)
        , yes_slope(0.0)
        , no_slope(0.0)
        , yes_ema(0.0)
        , no_ema(0.0)
        , yes_volatility(0.0)
        , no_volatility(0.0)
        , yes_vwap(0.0)
        , no_vwap(0.0)
        , timestamp_ms(0)
        , stronger_momentum(0.0)
        , ticks_below_ask(0) {}
};

/**
 * @class ArbitrageStrategy
 * @brief Polymarket momentum-based arbitrage decision engine
 *
 * Design:
 * - Evaluates arbitrage opportunities based on Polymarket price momentum
 * - Requires directional bias (one side > $0.63)
 * - Buys the side with stronger upward momentum first
 * - Profitability relies on momentum continuation, not initial spread
 * - Pure computation (no side effects, thread-safe)
 *
 * Usage:
 *   ArbitrageStrategy strategy;
 *
 *   auto opp = strategy.evaluate_opportunity(yes_book, no_book, yes_token, no_token);
 *   if (opp.is_valid) {
 *       // Execute trades (stronger momentum side FOK, then other side GTC limit)
 *   }
 */
class ArbitrageStrategy {
public:
    /**
     * @brief Construct arbitrage strategy
     */
    ArbitrageStrategy() = default;

    /**
     * @brief Evaluate arbitrage opportunity for YES/NO market pair
     *
     * Momentum-based strategy:
     * - Requires directional bias (one side > $0.63)
     * - Calculates price momentum for both YES and NO
     * - Buys side with stronger upward momentum first
     * - Profitability comes from momentum continuation, not initial spread
     * - First order (stronger momentum) fills at current price
     * - Second order (weaker momentum) fills lower as momentum continues
     *
     * @param yes_book Order book for YES outcome
     * @param no_book Order book for NO outcome
     * @param yes_token_id Token ID for YES outcome
     * @param no_token_id Token ID for NO outcome
     * @return ArbitrageOpportunity with full execution details (or invalid if no opportunity)
     */
    ArbitrageOpportunity evaluate_opportunity(
        const OrderBook& yes_book,
        const OrderBook& no_book,
        const std::string& yes_token_id,
        const std::string& no_token_id
    ) const;

private:
    /**
     * @brief Generate human-readable decision explanation
     * @param first Outcome selected first
     * @param first_price First order price
     * @param second_price Second order price
     * @param yes_slope YES linear regression slope ($/s)
     * @param no_slope NO linear regression slope ($/s)
     * @param yes_ema YES exponential moving average
     * @param no_ema NO exponential moving average
     * @param yes_volatility YES price volatility (std dev)
     * @param no_volatility NO price volatility (std dev)
     * @param profit Expected profit
     * @return Explanation string
     */
    std::string generate_decision_reason(
        OutcomeType first,
        double first_price,
        double second_price,
        double yes_slope,
        double no_slope,
        double yes_ema,
        double no_ema,
        double yes_volatility,
        double no_volatility,
        double profit
    ) const;

    /**
     * @brief Get current Unix timestamp in milliseconds
     * @return Timestamp in milliseconds since epoch
     */
    static uint64_t current_timestamp_ms();
};
