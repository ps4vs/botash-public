#pragma once
#include "polymarket_ffi.h"
#include <string>
#include <memory>

// Helper: Convert PolyErrorCode to string
inline std::string poly_error_to_string(PolyErrorCode code) {
    switch (code) {
        case POLY_OK: return "Success";
        case POLY_ERR_INVALID_PARAM: return "Invalid parameter";
        case POLY_ERR_AUTH_FAILED: return "Authentication failed";
        case POLY_ERR_NETWORK: return "Network error";
        case POLY_ERR_NOT_INITIALIZED: return "Not initialized";
        case POLY_ERR_ALREADY_INITIALIZED: return "Already initialized";
        case POLY_ERR_RUNTIME: return "Runtime error";
        default: return "Unknown error";
    }
}

struct OrderSubmissionResult {
    bool success;
    std::string error_msg;
    // Note: No order_id - arrives via WebSocket PLACEMENT
};

class ClobClient {
public:
    ClobClient(const std::string& clob_url, const std::string& private_key, uint64_t chain_id);
    ClobClient(const std::string& clob_url, const std::string& private_key, uint64_t chain_id,
               const std::string& builder_api_key, const std::string& builder_secret,
               const std::string& builder_passphrase);
    ~ClobClient();

    void init();
    void shutdown();

    OrderSubmissionResult place_limit_order(const std::string& token_id, const std::string& side, double price, double size);
    OrderSubmissionResult place_market_order_shares(const std::string& token_id, const std::string& side, double shares);
    OrderSubmissionResult cancel_order(const std::string& order_id);
    OrderSubmissionResult cancel_all_orders();

    bool is_builder_mode() const { return use_builder_; }

private:
    std::string clob_url_;
    std::string private_key_;
    uint64_t chain_id_;
    bool initialized_;

    // Builder mode support
    bool use_builder_;
    std::string builder_api_key_;
    std::string builder_secret_;
    std::string builder_passphrase_;

    std::string format_price(double price) const;
    uint8_t side_to_value(const std::string& side) const;
};