#pragma once

#include <string>
#include <nlohmann/json.hpp>

/**
 * @brief Configuration loader for Polymarket bot
 *
 * Loads API keys and settings from a JSON file.
 * Uses RAII pattern - throws exception if file is invalid.
 */
class Config {
private:
    std::string wallet_address_;
    std::string private_key_;
    std::string api_key_;
    std::string api_secret_;
    std::string api_passphrase_;
    std::string clob_endpoint_;
    int chain_id_;
    std::string funder_;
    int signature_type_;

    // Builder API credentials (for gasless transactions)
    std::string builder_api_key_;
    std::string builder_secret_;
    std::string builder_passphrase_;
    bool use_builder_;

    // Data recording for backtesting
    bool enable_data_recording_;
    std::string data_recording_path_;

public:
    explicit Config(const std::string& config_path);

    const std::string& wallet_address() const { return wallet_address_; }
    const std::string& private_key() const { return private_key_; }
    const std::string& api_key() const { return api_key_; }
    const std::string& api_secret() const { return api_secret_; }
    const std::string& api_passphrase() const { return api_passphrase_; }
    const std::string& clob_endpoint() const { return clob_endpoint_; }
    int chain_id() const { return chain_id_; }
    const std::string& funder() const { return funder_; }
    int signature_type() const { return signature_type_; }

    // Builder API getters
    const std::string& builder_api_key() const { return builder_api_key_; }
    const std::string& builder_secret() const { return builder_secret_; }
    const std::string& builder_passphrase() const { return builder_passphrase_; }
    bool use_builder() const { return use_builder_; }

    // Data recording getters
    bool enable_data_recording() const { return enable_data_recording_; }
    const std::string& data_recording_path() const { return data_recording_path_; }

    /**
     * @brief Set API credentials (for in-memory storage after generation)
     * @param key API key
     * @param secret API secret
     * @param passphrase API passphrase
     */
    void set_api_credentials(
        const std::string& key,
        const std::string& secret,
        const std::string& passphrase
    ) {
        api_key_ = key;
        api_secret_ = secret;
        api_passphrase_ = passphrase;
    }
};