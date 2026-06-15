#include "config.hpp"
#include <fstream>
#include <stdexcept>
#include <vector>

using json = nlohmann::json;

Config::Config(const std::string& config_path) {
    std::ifstream file(config_path);
    if (!file.is_open()) {
        throw std::runtime_error("Failed to open config file: " + config_path);
    }

    json j;
    try {
        file >> j;
    } catch (const json::parse_error& e) {
        throw std::runtime_error("Failed to parse config file as JSON: " + std::string(e.what()));
    }

    // Validate required fields exist (API credentials are optional and will be auto-generated)
    const std::vector<std::string> required_fields = {
        "wallet_address", "private_key", "clob_endpoint", "chain_id"
    };

    for (const auto& field : required_fields) {
        if (!j.contains(field)) {
            throw std::runtime_error("Missing required field in config: " + field);
        }
    }

    // Validate and extract string fields
    try {
        wallet_address_ = j.at("wallet_address").get<std::string>();
        if (wallet_address_.empty()) {
            throw std::runtime_error("wallet_address cannot be empty");
        }

        private_key_ = j.at("private_key").get<std::string>();
        if (private_key_.empty()) {
            throw std::runtime_error("private_key cannot be empty");
        }

        // API credentials are optional - will be auto-generated if missing
        if (j.contains("api_key")) {
            api_key_ = j.at("api_key").get<std::string>();
        } else {
            api_key_ = "";
        }

        if (j.contains("api_secret")) {
            api_secret_ = j.at("api_secret").get<std::string>();
        } else {
            api_secret_ = "";
        }

        if (j.contains("api_passphrase")) {
            api_passphrase_ = j.at("api_passphrase").get<std::string>();
        } else {
            api_passphrase_ = "";
        }

        clob_endpoint_ = j.at("clob_endpoint").get<std::string>();
        if (clob_endpoint_.empty()) {
            throw std::runtime_error("clob_endpoint cannot be empty");
        }

        chain_id_ = j.at("chain_id").get<int>();
        if (chain_id_ <= 0) {
            throw std::runtime_error("chain_id must be positive");
        }

        // Optional: funder address (defaults to wallet_address if not set)
        if (j.contains("funder") && !j.at("funder").is_null()) {
            funder_ = j.at("funder").get<std::string>();
        } else {
            funder_ = wallet_address_;  // Default to wallet address
        }

        // Optional: signature_type (defaults to 0 = EOA if not set)
        if (j.contains("signature_type") && !j.at("signature_type").is_null()) {
            signature_type_ = j.at("signature_type").get<int>();
        } else {
            signature_type_ = 0;  // Default to EOA
        }

        // Optional: Builder API credentials (for gasless transactions)
        use_builder_ = false;  // Default to normal mode
        if (j.contains("use_builder") && !j.at("use_builder").is_null()) {
            use_builder_ = j.at("use_builder").get<bool>();
        }

        if (use_builder_) {
            // If builder mode is enabled, require builder credentials
            if (!j.contains("builder_api_key") || j.at("builder_api_key").is_null()) {
                throw std::runtime_error("builder_api_key is required when use_builder is true");
            }
            if (!j.contains("builder_secret") || j.at("builder_secret").is_null()) {
                throw std::runtime_error("builder_secret is required when use_builder is true");
            }
            if (!j.contains("builder_passphrase") || j.at("builder_passphrase").is_null()) {
                throw std::runtime_error("builder_passphrase is required when use_builder is true");
            }

            builder_api_key_ = j.at("builder_api_key").get<std::string>();
            builder_secret_ = j.at("builder_secret").get<std::string>();
            builder_passphrase_ = j.at("builder_passphrase").get<std::string>();

            if (builder_api_key_.empty() || builder_secret_.empty() || builder_passphrase_.empty()) {
                throw std::runtime_error("Builder credentials cannot be empty");
            }
        } else {
            builder_api_key_ = "";
            builder_secret_ = "";
            builder_passphrase_ = "";
        }

        // Optional: Data recording settings
        enable_data_recording_ = false;
        if (j.contains("enable_data_recording") && !j.at("enable_data_recording").is_null()) {
            enable_data_recording_ = j.at("enable_data_recording").get<bool>();
        }

        data_recording_path_ = "backtest_data/";
        if (j.contains("data_recording_path") && !j.at("data_recording_path").is_null()) {
            data_recording_path_ = j.at("data_recording_path").get<std::string>();
        }
    } catch (const json::type_error& e) {
        throw std::runtime_error("Type mismatch in config file: " + std::string(e.what()));
    }
}