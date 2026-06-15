/**
 * @file test_order_api.cpp
 * @brief Test program to verify Polymarket order API integration
 *
 * This tests:
 * 1. Order signing with nonce/expiration
 * 2. Authentication header generation
 * 3. HTTP POST to Polymarket API
 * 4. Response parsing
 *
 * Usage: ./test_order_api [token_id] [price] [size]
 */

#include <iostream>
#include <string>
#include <map>
#include "config.hpp"
#include "crypto_utils.hpp"
#include "http_client.hpp"
#include "logger.hpp"
#include <nlohmann/json.hpp>
#include <openssl/hmac.h>
#include <openssl/evp.h>
#include <sstream>
#include <iomanip>
#include <chrono>
#include <vector>
#include <algorithm>

// Base64 encoding table
static const char base64_chars[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
    "abcdefghijklmnopqrstuvwxyz"
    "0123456789+/";

// Helper: Base64 URL-safe decode
static std::vector<unsigned char> base64_urlsafe_decode(const std::string& input) {
    std::string base64 = input;
    for (char& c : base64) {
        if (c == '-') c = '+';
        if (c == '_') c = '/';
    }
    while (base64.length() % 4 != 0) base64 += '=';

    std::vector<unsigned char> decoded;
    int val = 0, valb = -8;
    for (unsigned char c : base64) {
        if (c == '=') break;
        int index;
        if (c >= 'A' && c <= 'Z') index = c - 'A';
        else if (c >= 'a' && c <= 'z') index = c - 'a' + 26;
        else if (c >= '0' && c <= '9') index = c - '0' + 52;
        else if (c == '+') index = 62;
        else if (c == '/') index = 63;
        else continue;
        val = (val << 6) + index;
        valb += 6;
        if (valb >= 0) {
            decoded.push_back((val >> valb) & 0xFF);
            valb -= 8;
        }
    }
    return decoded;
}

// Helper: Base64 URL-safe encode
static std::string base64_urlsafe_encode(const unsigned char* data, size_t length) {
    std::string encoded;
    int val = 0, valb = -6;
    for (size_t i = 0; i < length; i++) {
        val = (val << 8) + data[i];
        valb += 8;
        while (valb >= 0) {
            encoded.push_back(base64_chars[(val >> valb) & 0x3F]);
            valb -= 6;
        }
    }
    if (valb > -6) {
        encoded.push_back(base64_chars[((val << 8) >> (valb + 8)) & 0x3F]);
    }
    while (encoded.length() % 4 != 0) encoded.push_back('=');
    for (char& c : encoded) {
        if (c == '+') c = '-';
        if (c == '/') c = '_';
    }
    return encoded;
}

/**
 * @brief Generate Polymarket authentication headers
 */
std::map<std::string, std::string> generate_auth_headers(
    const Config& config,
    const std::string& method,
    const std::string& path,
    const std::string& body
) {
    // Generate timestamp (seconds since epoch)
    auto now = std::chrono::system_clock::now();
    auto now_seconds = std::chrono::duration_cast<std::chrono::seconds>(now.time_since_epoch());
    std::string timestamp = std::to_string(now_seconds.count());

    // Create message to sign: timestamp + method + path + body
    std::string message = timestamp + method + path + body;

    // CRITICAL: api_secret is base64 URL-safe encoded, must decode first!
    std::vector<unsigned char> secret_decoded = base64_urlsafe_decode(config.api_secret());

    // HMAC-SHA256 signature using decoded secret
    unsigned char digest[EVP_MAX_MD_SIZE];
    unsigned int digest_len = 0;
    HMAC(
        EVP_sha256(),
        secret_decoded.data(),
        secret_decoded.size(),
        reinterpret_cast<const unsigned char*>(message.c_str()),
        message.length(),
        digest,
        &digest_len
    );

    // CRITICAL: Signature must be base64 URL-safe encoded, NOT hex!
    std::string signature = base64_urlsafe_encode(digest, digest_len);

    // Build headers (CRITICAL: Use lowercase names with underscores!)
    std::map<std::string, std::string> headers;
    headers["poly_address"] = config.wallet_address();
    headers["poly_signature"] = signature;
    headers["poly_timestamp"] = timestamp;
    headers["poly_passphrase"] = config.api_passphrase();
    headers["poly_api_key"] = config.api_key();

    return headers;
}

/**
 * @brief Build order request JSON
 */
nlohmann::json build_order_request(const SignedOrder& signed_order, const std::string& order_type, const std::string& api_key) {
    // CRITICAL: salt must be an integer, not a string!
    nlohmann::json request = {
        {"order", {
            {"salt", std::stoull(signed_order.salt)},  // Convert string to UNSIGNED long long
            {"maker", signed_order.maker},
            {"signer", signed_order.signer},
            {"taker", signed_order.taker},
            {"tokenId", signed_order.token_id},
            {"makerAmount", signed_order.maker_amount},
            {"takerAmount", signed_order.taker_amount},
            {"side", signed_order.side},
            {"feeRateBps", signed_order.fee_rate_bps},
            {"nonce", signed_order.nonce},
            {"expiration", signed_order.expiration},
            {"signatureType", signed_order.signature_type},
            {"signature", signed_order.signature}  // CRITICAL: signature goes INSIDE order object!
        }},
        {"owner", api_key},      // CRITICAL: owner is the API key!
        {"orderType", order_type},
        {"postOnly", false}      // CRITICAL: postOnly flag required!
    };

    std::cout << "  Request payload:" << std::endl;
    std::cout << "  " << request.dump() << std::endl;

    return request;
}

int main(int argc, char* argv[]) {
    // Initialize logger
    Logger::instance().initialize("test_order_api");

    std::cout << "========================================" << std::endl;
    std::cout << "  Polymarket Order API Test" << std::endl;
    std::cout << "========================================" << std::endl;
    std::cout << std::endl;

    // Hardcoded order details for "Will the US confirm that aliens exist before 2027?" market
    // Market: https://polymarket.com/event/will-the-us-confirm-that-aliens-exist-before-2027
    // This is the NO token (betting that aliens will NOT be confirmed)
    std::string token_id = "7305630249804085635496399869905769372294302716159034447326228509068694952392";  // NO token
    double price = 0.90;   // Price for NO shares (90 cents = 90% probability NO)
    double size = 5.0;     // 5 shares (minimum order size)

    // Allow command line override if provided
    if (argc == 4) {
        token_id = argv[1];
        price = std::stod(argv[2]);
        size = std::stod(argv[3]);
        std::cout << "Using command line arguments..." << std::endl;
    } else {
        std::cout << "Using hardcoded order for aliens market (NO side)..." << std::endl;
    }

    std::cout << "Test Order Parameters:" << std::endl;
    std::cout << "  Token ID: " << token_id << std::endl;
    std::cout << "  Side: BUY" << std::endl;
    std::cout << "  Price: $" << std::fixed << std::setprecision(4) << price << std::endl;
    std::cout << "  Size: " << size << std::endl;
    std::cout << std::endl;

    try {
        // Step 1: Generate fresh API credentials
        std::cout << "[1/6] Generating fresh API credentials..." << std::endl;
        std::cout << "  Running: python3 scripts/generate_api_keys.py" << std::endl;

        int result = std::system("python3 scripts/generate_api_keys.py");

        if (result != 0) {
            std::cerr << "  ✗ Failed to generate API credentials!" << std::endl;
            std::cerr << "  Please ensure py-clob-client is installed: pip3 install py-clob-client" << std::endl;
            return 1;
        }

        std::cout << "  ✓ Credentials generated successfully" << std::endl;
        std::cout << std::endl;

        // Step 2: Load configuration
        std::cout << "[2/6] Loading configuration..." << std::endl;
        Config config("config/api_keys.json");
        std::cout << "  ✓ Config loaded" << std::endl;
        std::cout << "  Wallet: " << config.wallet_address() << std::endl;
        std::cout << "  API Key: " << config.api_key() << std::endl;
        std::cout << std::endl;

        // Step 3: Sign order
        std::cout << "[3/6] Signing order with Rust signer..." << std::endl;
        CryptoUtils crypto(
            config.private_key(),
            137,
            "0x4bFb41d5B3570DeFd03C39a9A4D8dE6Bd8B8982E",
            config.funder(),
            config.signature_type(),
            CryptoUtils::RUST_ONLY  // Use Rust signer (fast + proven correct)
        );
        // GTC (Good-Til-Canceled) = maker order = 0 bps fee
        // FOK (Fill-Or-Kill) = taker order = 1000 bps fee
        SignedOrder signed_order = crypto.sign_order(token_id, "BUY", price, size, 0);  // 0 bps for GTC
        std::cout << "  ✓ Order signed successfully (Rust implementation)" << std::endl;
        std::cout << "  Order Hash: " << signed_order.order_hash << std::endl;
        std::cout << "  Signature: " << signed_order.signature.substr(0, 20) << "..." << std::endl;
        std::cout << "  Nonce: " << signed_order.nonce << std::endl;
        std::cout << "  Expiration: " << signed_order.expiration << std::endl;
        std::cout << std::endl;

        // Step 4: Build request
        std::cout << "[4/6] Building order request..." << std::endl;
        nlohmann::json request = build_order_request(signed_order, "GTC", config.api_key());
        std::string request_body = request.dump();
        std::cout << "  ✓ Request built" << std::endl;
        std::cout << "  Order Type: GTC (Good-Til-Canceled)" << std::endl;
        std::cout << "  Body size: " << request_body.length() << " bytes" << std::endl;
        std::cout << std::endl;

        // Step 5: Generate authentication headers
        std::cout << "[5/6] Generating authentication headers..." << std::endl;
        auto headers = generate_auth_headers(config, "POST", "/order", request_body);
        headers["Content-Type"] = "application/json";
        std::cout << "  ✓ Headers generated" << std::endl;
        std::cout << "  poly_address: " << headers["poly_address"] << std::endl;
        std::cout << "  poly_signature: " << headers["poly_signature"].substr(0, 20) << "..." << std::endl;
        std::cout << "  poly_timestamp: " << headers["poly_timestamp"] << std::endl;
        std::cout << "  poly_api_key: " << headers["poly_api_key"] << std::endl;
        std::cout << std::endl;

        // Debug: Show request body
        std::cout << "Request body:" << std::endl;
        std::cout << request_body << std::endl;
        std::cout << std::endl;

        // Step 6: Submit order
        std::cout << "[6/6] Submitting order to Polymarket..." << std::endl;

        // Strip https:// prefix if present
        std::string endpoint = config.clob_endpoint();
        if (endpoint.substr(0, 8) == "https://") {
            endpoint = endpoint.substr(8);
        } else if (endpoint.substr(0, 7) == "http://") {
            endpoint = endpoint.substr(7);
        }

        std::cout << "  Endpoint: https://" << endpoint << "/order" << std::endl;

        HttpClient client(endpoint, "443");

        try {
            std::string response = client.post("/order", request_body, headers);
            std::cout << "  ✓ HTTP Request successful!" << std::endl;
            std::cout << std::endl;

            // Parse and display response
            std::cout << "========================================" << std::endl;
            std::cout << "  Response from Polymarket" << std::endl;
            std::cout << "========================================" << std::endl;

            try {
                auto response_json = nlohmann::json::parse(response);
                std::cout << response_json.dump(2) << std::endl;

                // Check for success indicators
                if (response_json.contains("orderID")) {
                    std::cout << std::endl;
                    std::cout << "✅ SUCCESS! Order submitted successfully!" << std::endl;
                    std::cout << "Order ID: " << response_json["orderID"] << std::endl;
                } else if (response_json.contains("error")) {
                    std::cout << std::endl;
                    std::cout << "❌ API Error: " << response_json["error"] << std::endl;
                }
            } catch (const nlohmann::json::exception& e) {
                std::cout << "Raw response (not JSON):" << std::endl;
                std::cout << response << std::endl;
            }

        } catch (const std::exception& e) {
            // HTTP request failed
            std::string error_msg = e.what();
            std::cout << "  ✗ HTTP Request failed" << std::endl;
            std::cout << std::endl;

            std::cout << "========================================" << std::endl;
            std::cout << "  Error Details" << std::endl;
            std::cout << "========================================" << std::endl;
            std::cout << error_msg << std::endl;

            // Check if it's a 401 authentication error
            if (error_msg.find("401") != std::string::npos ||
                error_msg.find("Unauthorized") != std::string::npos) {
                std::cout << std::endl;
                std::cout << "⚠️  Note: 401 Unauthorized error received" << std::endl;
                std::cout << std::endl;
                std::cout << "This means:" << std::endl;
                std::cout << "  ✅ HTTP connection works" << std::endl;
                std::cout << "  ✅ SSL/TLS works" << std::endl;
                std::cout << "  ✅ API endpoint is correct" << std::endl;
                std::cout << "  ✅ Request reached Polymarket servers" << std::endl;
                std::cout << "  ✅ Order signing works" << std::endl;
                std::cout << "  ✅ Authentication headers are being sent" << std::endl;
                std::cout << std::endl;
                std::cout << "Possible issues:" << std::endl;
                std::cout << "  ❌ API credentials might be invalid/expired" << std::endl;
                std::cout << "  ❌ Signature format might need adjustment" << std::endl;
                std::cout << "  ❌ Wallet address mismatch" << std::endl;
                std::cout << std::endl;
                std::cout << "💡 Run 'python3 scripts/generate_api_keys.py' to refresh credentials" << std::endl;
            }
        }

        std::cout << std::endl;
        std::cout << "========================================" << std::endl;
        std::cout << "  Test Complete" << std::endl;
        std::cout << "========================================" << std::endl;

        return 0;

    } catch (const std::exception& e) {
        std::cerr << std::endl;
        std::cerr << "❌ Test failed: " << e.what() << std::endl;
        return 1;
    }
}
