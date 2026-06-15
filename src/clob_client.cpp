#include "clob_client.hpp"
#include "polymarket_ffi.h"
#include "logger.hpp"
#include <stdexcept>
#include <cstring>
#include <cmath>
#include <sstream>
#include <iomanip>

// Helper: Format price to string with 2 decimal places
std::string ClobClient::format_price(double price) const {
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(2) << price;
    return oss.str();
}

// Helper: Convert side string to uint8_t (0=BUY, 1=SELL)
uint8_t ClobClient::side_to_value(const std::string& side) const {
    if (side == "BUY" || side == "buy") return 0;
    if (side == "SELL" || side == "sell") return 1;
    throw std::invalid_argument("Invalid side: " + side + " (expected BUY or SELL)");
}

ClobClient::ClobClient(const std::string& clob_url, const std::string& private_key, uint64_t chain_id)
    : clob_url_(clob_url)
    , private_key_(private_key)
    , chain_id_(chain_id)
    , initialized_(false)
    , use_builder_(false)
    , builder_api_key_("")
    , builder_secret_("")
    , builder_passphrase_("")
{
    init();
}

ClobClient::ClobClient(const std::string& clob_url, const std::string& private_key, uint64_t chain_id,
                       const std::string& builder_api_key, const std::string& builder_secret,
                       const std::string& builder_passphrase)
    : clob_url_(clob_url)
    , private_key_(private_key)
    , chain_id_(chain_id)
    , initialized_(false)
    , use_builder_(true)
    , builder_api_key_(builder_api_key)
    , builder_secret_(builder_secret)
    , builder_passphrase_(builder_passphrase)
{
    init();
}

ClobClient::~ClobClient() {
    if (initialized_) {
        shutdown();
    }
}

void ClobClient::init() {
    if (initialized_) {
        LOG_ORDER_WARN("[CLOB] Already initialized");
        return;
    }

    PolyError error;
    std::memset(&error, 0, sizeof(error));

    PolyErrorCode result;

    if (use_builder_) {
        // Use builder mode (gasless transactions)
        result = poly_init_builder(
            clob_url_.c_str(),
            private_key_.c_str(),
            chain_id_,
            builder_api_key_.c_str(),
            builder_secret_.c_str(),
            builder_passphrase_.c_str(),
            &error
        );
    } else {
        // Use normal mode (user pays gas)
        result = poly_init(
            clob_url_.c_str(),
            private_key_.c_str(),
            chain_id_,
            &error
        );
    }

    if (result != POLY_OK) {
        std::string mode = use_builder_ ? "poly_init_builder" : "poly_init";
        std::string error_msg = mode + " failed: " + poly_error_to_string(result);
        if (error.message[0] != '\0') {
            error_msg += " - " + std::string(error.message);
        }
        throw std::runtime_error(error_msg);
    }

    initialized_ = true;
    if (use_builder_) {
        LOG_ORDER_INFO("[CLOB] ✅ Initialized rust-clob-client/ffi in BUILDER mode (GASLESS) - chain_id: {}", chain_id_);
    } else {
        LOG_ORDER_INFO("[CLOB] ✅ Initialized rust-clob-client/ffi in NORMAL mode - chain_id: {}", chain_id_);
    }
}

void ClobClient::shutdown() {
    if (!initialized_) {
        return;
    }

    poly_shutdown();
    initialized_ = false;
    LOG_ORDER_INFO("[CLOB] Shutdown complete");
}

OrderSubmissionResult ClobClient::place_limit_order(
    const std::string& token_id,
    const std::string& side,
    double price,
    double size
) {
    if (!initialized_) {
        return OrderSubmissionResult{false, "Not initialized"};
    }

    // Format price and size to strings
    std::string price_str = format_price(price);
    std::ostringstream size_oss;
    size_oss << std::fixed << std::setprecision(2) << size;  // Max 2 decimal places for size
    std::string size_str = size_oss.str();

    // Convert side to uint8_t
    uint8_t side_val;
    try {
        side_val = side_to_value(side);
    } catch (const std::exception& e) {
        return OrderSubmissionResult{false, e.what()};
    }

    // Call FFI (fire-and-forget)
    PolyError error;
    std::memset(&error, 0, sizeof(error));

    PolyErrorCode result = poly_limit_order(
        token_id.c_str(),
        side_val,
        price_str.c_str(),
        size_str.c_str(),
        &error
    );

    if (result != POLY_OK) {
        std::string error_msg = poly_error_to_string(result);
        if (error.message[0] != '\0') {
            error_msg += ": " + std::string(error.message);
        }
        return OrderSubmissionResult{false, error_msg};
    }

    return OrderSubmissionResult{true, ""};
}

OrderSubmissionResult ClobClient::place_market_order_shares(
    const std::string& token_id,
    const std::string& side,
    double shares
) {
    if (!initialized_) {
        return OrderSubmissionResult{false, "Not initialized"};
    }

    // Format shares to string
    std::ostringstream shares_oss;
    shares_oss << std::fixed << std::setprecision(2) << shares;  // Max 2 decimal places for shares
    std::string shares_str = shares_oss.str();

    // Convert side to uint8_t
    uint8_t side_val;
    try {
        side_val = side_to_value(side);
    } catch (const std::exception& e) {
        return OrderSubmissionResult{false, e.what()};
    }

    // Call FFI (fire-and-forget)
    PolyError error;
    std::memset(&error, 0, sizeof(error));

    PolyErrorCode result = poly_market_order_shares(
        token_id.c_str(),
        side_val,
        shares_str.c_str(),
        &error
    );

    if (result != POLY_OK) {
        std::string error_msg = poly_error_to_string(result);
        if (error.message[0] != '\0') {
            error_msg += ": " + std::string(error.message);
        }
        return OrderSubmissionResult{false, error_msg};
    }

    return OrderSubmissionResult{true, ""};
}

OrderSubmissionResult ClobClient::cancel_order(const std::string& order_id) {
    if (!initialized_) {
        return OrderSubmissionResult{false, "Not initialized"};
    }

    // Call FFI (fire-and-forget)
    PolyError error;
    std::memset(&error, 0, sizeof(error));

    PolyErrorCode result = poly_cancel(
        order_id.c_str(),
        &error
    );

    if (result != POLY_OK) {
        std::string error_msg = poly_error_to_string(result);
        if (error.message[0] != '\0') {
            error_msg += ": " + std::string(error.message);
        }
        return OrderSubmissionResult{false, error_msg};
    }

    return OrderSubmissionResult{true, ""};
}

OrderSubmissionResult ClobClient::cancel_all_orders() {
    if (!initialized_) {
        return OrderSubmissionResult{false, "Not initialized"};
    }

    // Call FFI (fire-and-forget)
    PolyError error;
    std::memset(&error, 0, sizeof(error));

    PolyErrorCode result = poly_cancel_all(&error);

    if (result != POLY_OK) {
        std::string error_msg = poly_error_to_string(result);
        if (error.message[0] != '\0') {
            error_msg += ": " + std::string(error.message);
        }
        return OrderSubmissionResult{false, error_msg};
    }

    return OrderSubmissionResult{true, ""};
}
