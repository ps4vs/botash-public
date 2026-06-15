# Plan: Remove Python Dependency from C++ Polymarket Trading Bot

**Author:** Claude Code
**Date:** 2026-01-21
**Status:** Planning
**Objective:** Replace Python-based order signing with native C++ implementation for improved performance, reliability, and deployment simplicity

---

## Table of Contents

1. [Executive Summary](#executive-summary)
2. [Current State Analysis](#current-state-analysis)
3. [Why Remove Python?](#why-remove-python)
4. [Reference Implementation](#reference-implementation)
5. [Technical Architecture](#technical-architecture)
6. [Implementation Plan](#implementation-plan)
7. [Dependencies & Build System](#dependencies--build-system)
8. [Testing Strategy](#testing-strategy)
9. [Migration Path](#migration-path)
10. [Risk Mitigation](#risk-mitigation)
11. [Timeline & Effort Estimation](#timeline--effort-estimation)

---

## Executive Summary

### Problem
The current C++ trading bot relies on Python's `py-clob-client` for EIP-712 order signing, introducing:
- **Latency**: 50-100ms subprocess overhead per order
- **Complexity**: Python environment dependency (virtualenv, packages)
- **Reliability**: Subprocess failures, environment issues
- **Deployment**: Requires both C++ and Python runtime/libraries

### Solution
Implement native C++ EIP-712 signing using proven open-source reference:
- **Reference**: https://github.com/SebastianBoehler/polymarket-cpp-client
- **Libraries**: secp256k1 (ECDSA), ethash (Keccak-256), OpenSSL
- **Performance**: ~1-5ms signing time (20-100x faster)
- **Simplicity**: Single binary, no external dependencies

### Impact
- ✅ **Performance**: Eliminate 50-100ms subprocess latency
- ✅ **Reliability**: Remove subprocess failure points
- ✅ **Deployment**: Single binary deployment
- ✅ **Maintainability**: Pure C++ codebase
- ✅ **Control**: Full visibility into signing process

---

## Current State Analysis

### Python Dependencies

#### 1. **crypto_utils.cpp** (Lines 18-138)
**Function**: `sign_order()`
- **Purpose**: Signs Polymarket orders using EIP-712
- **Implementation**: Calls `python3 scripts/sign_order.py` via `popen()`
- **Latency**: ~50-100ms per call
- **Input**: Order parameters (token_id, side, price, size, nonce, expiration)
- **Output**: JSON with signature, order_hash, and all order fields

```cpp
// Current Python-based implementation
std::string command = "python3 scripts/sign_order.py '" + escaped_json + "'";
std::string output = execute_python_script(command);
SignedOrder signed_order = parse_signed_order(output);
```

#### 2. **order_manager.cpp** (Line 125)
**Usage**: Called during order placement
```cpp
SignedOrder signed_order = crypto_.sign_order(token_id, side_str, price, size);
```

#### 3. **Python Scripts** (scripts/)
- `sign_order.py` - Main signing script
- 21 other Python utility scripts (mostly for testing/setup)

### Python Libraries Used
```python
from py_clob_client.client import ClobClient
from py_clob_client.clob_types import OrderArgs
from eth_account import Account
```

**Key Dependencies:**
- `py-clob-client` (v0.34.5) - Polymarket Python SDK
- `poly-eip712-structs` - EIP-712 struct encoding
- `eth-account` - Ethereum signing
- `eth-utils` - Keccak hashing

---

## Why Remove Python?

### 1. Performance Impact

#### Current Latency Breakdown
```
Total Order Placement Time: ~100-150ms
├─ Python subprocess spawn: ~30-50ms
├─ Python import & init:    ~20-40ms
├─ EIP-712 signing:         ~5-10ms
└─ JSON parsing:            ~5-10ms
```

#### With Native C++
```
Total Order Placement Time: ~30-50ms
├─ EIP-712 signing:         ~1-5ms
├─ Network latency:         ~25-35ms
└─ HTTP overhead:           ~5-10ms

Improvement: 70-100ms saved per order
```

**Impact on Trading:**
- **High-frequency scenarios**: 70-100ms advantage can be critical
- **Arbitrage**: Faster execution = better fills
- **Market making**: Reduced latency = tighter spreads

### 2. Reliability Issues

**Subprocess Failures:**
- Environment issues (missing Python, wrong version)
- Package installation problems
- Python interpreter crashes
- Shell escaping vulnerabilities

**Current Error Rate:**
- Estimated: 0.1-1% subprocess failures
- Impact: Missed trading opportunities

**With Native C++:**
- No subprocess = no subprocess failures
- Direct library calls = predictable behavior
- Better error handling and recovery

### 3. Deployment Complexity

**Current Requirements:**
```bash
# System dependencies
- Python 3.x
- pip
- virtualenv

# Python packages
- py-clob-client==0.34.5
- eth-account
- web3
- requests
- ... (20+ dependencies)

# Environment setup
python3 -m venv venv
source venv/bin/activate
pip install -r requirements.txt
```

**With Native C++:**
```bash
# System dependencies
- libsecp256k1
- libethash
- OpenSSL (already required)

# No environment setup needed
./polybot
```

### 4. Maintainability

**Current Challenges:**
- Multi-language codebase (C++ + Python)
- Version conflicts (Python packages)
- Debugging across language boundaries
- Integration testing complexity

**Benefits of Pure C++:**
- Single language stack
- Unified debugging
- Better IDE support
- Clearer call paths

---

## Reference Implementation

### Source: polymarket-cpp-client

**Repository:** https://github.com/SebastianBoehler/polymarket-cpp-client
**Key Files:**
- `src/order_signer.cpp` - Complete EIP-712 implementation
- `include/order_signer.hpp` - Public API
- `CMakeLists.txt` - Build configuration

### Key Features Implemented

1. **EIP-712 Order Signing**
   - Complete struct encoding
   - Domain separator generation
   - Keccak-256 hashing
   - ECDSA signature (recoverable)

2. **API Authentication**
   - L1 headers (EIP-712 ClobAuth)
   - L2 headers (HMAC-SHA256)
   - API credential management

3. **Order Management**
   - Order creation and validation
   - Neg-risk market detection
   - Automatic exchange address selection

### Implementation Quality

✅ **Production-ready**: Active development, multiple contributors
✅ **Well-tested**: Includes test suite
✅ **Documented**: Clear code comments and examples
✅ **Maintained**: Recent updates (2024-2025)
✅ **Compatible**: Uses same API as py-clob-client

---

## Technical Architecture

### EIP-712 Signing Flow (Detailed)

#### 1. Order Struct Definition

```cpp
// EIP-712 Order struct (matching Polymarket's schema)
struct Order {
    uint256_t salt;          // Random 256-bit value
    address maker;           // 20-byte Ethereum address
    address signer;          // 20-byte Ethereum address
    address taker;           // 20-byte address (0x0 for public orders)
    uint256_t tokenId;       // Token ID (CTF token)
    uint256_t makerAmount;   // Amount in wei (6 decimals for USDC)
    uint256_t takerAmount;   // Amount in wei (6 decimals for CTF tokens)
    uint256_t expiration;    // Unix timestamp (0 = no expiration)
    uint256_t nonce;         // Nonce (0 = no onchain cancellation)
    uint256_t feeRateBps;    // Fee rate in basis points
    uint8_t side;            // 0 = BUY, 1 = SELL
    uint8_t signatureType;   // 0 = EOA, 1 = POLY_PROXY, 2 = POLY_GNOSIS_SAFE
};
```

#### 2. Type Hash Generation

```cpp
// Type encoding string
const char* ORDER_TYPE =
    "Order("
    "uint256 salt,"
    "address maker,"
    "address signer,"
    "address taker,"
    "uint256 tokenId,"
    "uint256 makerAmount,"
    "uint256 takerAmount,"
    "uint256 expiration,"
    "uint256 nonce,"
    "uint256 feeRateBps,"
    "uint8 side,"
    "uint8 signatureType"
    ")";

// Type hash = keccak256(ORDER_TYPE)
bytes32 typeHash = keccak256(ORDER_TYPE);
```

#### 3. Struct Encoding

Each field is encoded to 32 bytes (bytes32):

```cpp
std::vector<uint8_t> encode_order(const Order& order) {
    std::vector<uint8_t> encoded;

    // Each field is 32 bytes, total = 12 fields * 32 = 384 bytes
    encoded.append(encode_uint256(order.salt));          // 32 bytes
    encoded.append(encode_address(order.maker));         // 32 bytes (12 zeros + 20 bytes)
    encoded.append(encode_address(order.signer));        // 32 bytes
    encoded.append(encode_address(order.taker));         // 32 bytes
    encoded.append(encode_uint256(order.tokenId));       // 32 bytes
    encoded.append(encode_uint256(order.makerAmount));   // 32 bytes
    encoded.append(encode_uint256(order.takerAmount));   // 32 bytes
    encoded.append(encode_uint256(order.expiration));    // 32 bytes
    encoded.append(encode_uint256(order.nonce));         // 32 bytes
    encoded.append(encode_uint256(order.feeRateBps));    // 32 bytes
    encoded.append(encode_uint8(order.side));            // 32 bytes (31 zeros + 1 byte)
    encoded.append(encode_uint8(order.signatureType));   // 32 bytes (31 zeros + 1 byte)

    return encoded;  // 384 bytes total
}
```

#### 4. Struct Hash Computation

```cpp
// structHash = keccak256(typeHash || encodedStruct)
bytes32 structHash = keccak256(typeHash + encode_order(order));
```

#### 5. Domain Separator

```cpp
struct EIP712Domain {
    string name = "Polymarket CTF Exchange";
    string version = "1";
    uint256 chainId = 137;  // Polygon
    address verifyingContract;  // Exchange contract address
};

// Domain type string
const char* DOMAIN_TYPE =
    "EIP712Domain("
    "string name,"
    "string version,"
    "uint256 chainId,"
    "address verifyingContract"
    ")";

// Domain hash computation
bytes32 domainHash = keccak256(
    keccak256(DOMAIN_TYPE) +
    keccak256("Polymarket CTF Exchange") +
    keccak256("1") +
    encode_uint256(137) +
    encode_address(verifyingContract)
);
```

#### 6. Final Message Hash

```cpp
// EIP-712 message format: 0x19 0x01 || domainHash || structHash
std::vector<uint8_t> message;
message.push_back(0x19);
message.push_back(0x01);
message.append(domainHash);   // 32 bytes
message.append(structHash);   // 32 bytes

// Final hash to sign (66 bytes -> 32 byte hash)
bytes32 messageHash = keccak256(message);
```

#### 7. ECDSA Signing

```cpp
// Sign with secp256k1
secp256k1_context* ctx = secp256k1_context_create(SECP256K1_CONTEXT_SIGN);

// Convert private key from hex to bytes
uint8_t privkey[32] = parse_hex(private_key);

// Sign with recoverable signature
secp256k1_ecdsa_recoverable_signature sig;
secp256k1_ecdsa_sign_recoverable(ctx, &sig, messageHash, privkey, nullptr, nullptr);

// Serialize to 65 bytes (r: 32, s: 32, v: 1)
uint8_t signature[65];
int recovery_id;
secp256k1_ecdsa_recoverable_signature_serialize_compact(ctx, signature, &recovery_id, &sig);

// Set recovery ID (v = recovery_id + 27 for Ethereum)
signature[64] = recovery_id + 27;

// Return as hex string: "0x" + hex(signature)
return "0x" + to_hex(signature, 65);
```

### Keccak-256 Implementation

**Library:** ethash (Ethereum's official implementation)

```cpp
#include <ethash/keccak.hpp>

bytes32 keccak256(const std::vector<uint8_t>& data) {
    ethash::hash256 hash = ethash::keccak256(data.data(), data.size());
    return bytes32(hash.bytes, hash.bytes + 32);
}

bytes32 keccak256(const std::string& str) {
    return keccak256(std::vector<uint8_t>(str.begin(), str.end()));
}
```

### secp256k1 Integration

**Library:** bitcoin-core/secp256k1

```cpp
// Context creation (do once at startup)
secp256k1_context* ctx = secp256k1_context_create(
    SECP256K1_CONTEXT_SIGN | SECP256K1_CONTEXT_VERIFY
);

// Private key validation
int valid = secp256k1_ec_seckey_verify(ctx, privkey);

// Public key derivation
secp256k1_pubkey pubkey;
secp256k1_ec_pubkey_create(ctx, &pubkey, privkey);

// Address computation
uint8_t pubkey_serialized[65];
size_t len = 65;
secp256k1_ec_pubkey_serialize(ctx, pubkey_serialized, &len, &pubkey, SECP256K1_EC_UNCOMPRESSED);

// Ethereum address = last 20 bytes of keccak256(pubkey[1:65])
bytes32 hash = keccak256(pubkey_serialized + 1, 64);
address addr = bytes20(hash.bytes + 12, hash.bytes + 32);
```

---

## Implementation Plan

### Phase 1: Setup & Dependencies (2-3 hours)

#### 1.1. Install Required Libraries

**On macOS (Homebrew):**
```bash
brew install secp256k1
brew install pkg-config

# ethash will be built from source (FetchContent in CMake)
```

**On Ubuntu/Debian:**
```bash
sudo apt-get install libsecp256k1-dev pkg-config
```

#### 1.2. Update Build System

**Create CMakeLists.txt** (migrate from Makefile):

```cmake
cmake_minimum_required(VERSION 3.16)
project(polybot VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Find packages
find_package(OpenSSL REQUIRED)
find_package(Threads REQUIRED)
find_package(Boost REQUIRED COMPONENTS thread)
find_package(PkgConfig REQUIRED)
pkg_check_modules(SECP256K1 REQUIRED libsecp256k1)

# Include FetchContent for ethash
include(FetchContent)

# Fetch ethash (Keccak-256)
FetchContent_Declare(
    ethash
    GIT_REPOSITORY https://github.com/chfast/ethash.git
    GIT_TAG v1.0.1
)
FetchContent_MakeAvailable(ethash)

# Source files
file(GLOB SOURCES "src/*.cpp")
list(REMOVE_ITEM SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/src/main.cpp")

# Main executable
add_executable(polybot src/main.cpp ${SOURCES})

target_include_directories(polybot PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${SECP256K1_INCLUDE_DIRS}
)

target_link_libraries(polybot PRIVATE
    OpenSSL::SSL
    OpenSSL::Crypto
    Threads::Threads
    Boost::thread
    ethash::keccak
    ${SECP256K1_LIBRARIES}
    fmt
)

# Optimization flags
if(CMAKE_BUILD_TYPE STREQUAL "Release")
    target_compile_options(polybot PRIVATE -O3 -march=native -flto)
endif()
```

**Update Makefile** (temporary, until CMake migration):
```makefile
# Add secp256k1 and ethash
LDFLAGS += -lsecp256k1

# Add ethash include path (will be in build dir after first build)
CXXFLAGS += -I$(BUILD_DIR)/_deps/ethash-src/include
```

### Phase 2: Core Implementation (6-8 hours)

#### 2.1. Create order_signer.hpp

**File:** `include/order_signer.hpp`

```cpp
#pragma once

#include <string>
#include <vector>
#include <cstdint>
#include <array>
#include <nlohmann/json.hpp>

// Forward declarations
typedef struct secp256k1_context_struct secp256k1_context;

/**
 * @brief 256-bit integer (big-endian)
 */
using uint256_t = std::array<uint8_t, 32>;

/**
 * @brief Ethereum address (20 bytes)
 */
using address_t = std::array<uint8_t, 20>;

/**
 * @struct OrderData
 * @brief Input parameters for creating an order
 */
struct OrderData {
    std::string token_id;       // Token ID to trade
    std::string maker;          // Maker address (usually funder/proxy)
    std::string signer;         // Signer address (wallet)
    std::string taker;          // Taker address (0x0 for public)
    uint256_t maker_amount;     // Amount maker provides (in wei)
    uint256_t taker_amount;     // Amount taker provides (in wei)
    uint8_t side;               // 0 = BUY, 1 = SELL
    uint256_t fee_rate_bps;     // Fee rate in basis points
    uint256_t nonce;            // Nonce (0 = default)
    uint256_t expiration;       // Unix timestamp (0 = no expiration)
    uint8_t signature_type;     // 0 = EOA, 1 = POLY_PROXY, 2 = POLY_GNOSIS_SAFE
};

/**
 * @struct SignedOrder
 * @brief Complete signed order ready for submission
 */
struct SignedOrderResult {
    std::string signature;      // 0x-prefixed hex signature (130 chars)
    std::string order_hash;     // 0x-prefixed hex order hash
    uint256_t salt;             // Random salt used
    nlohmann::json to_json() const;  // Convert to API request format
};

/**
 * @class OrderSigner
 * @brief EIP-712 order signing for Polymarket
 *
 * Thread-safe singleton for signing Polymarket orders.
 * Uses secp256k1 for ECDSA signing and ethash for Keccak-256.
 */
class OrderSigner {
public:
    /**
     * @brief Constructor
     * @param private_key Hex-encoded private key (with or without 0x prefix)
     * @param chain_id Chain ID (137 for Polygon mainnet, 80002 for Amoy testnet)
     * @param exchange_address Exchange contract address
     */
    OrderSigner(
        const std::string& private_key,
        int chain_id = 137,
        const std::string& exchange_address = "0x4bFb41d5B3570DeFd03C39a9A4D8dE6Bd8B8982E"
    );

    /**
     * @brief Destructor - cleanup secp256k1 context
     */
    ~OrderSigner();

    // Non-copyable
    OrderSigner(const OrderSigner&) = delete;
    OrderSigner& operator=(const OrderSigner&) = delete;

    /**
     * @brief Get signer's Ethereum address
     * @return 0x-prefixed hex address
     */
    std::string address() const;

    /**
     * @brief Sign an order
     * @param token_id Token ID to trade
     * @param side "BUY" or "SELL"
     * @param price Price (0.0 to 1.0)
     * @param size Size in shares
     * @param nonce Optional nonce (0 = default)
     * @param expiration Optional expiration (0 = no expiration)
     * @return Signed order with signature and order hash
     * @throws std::runtime_error on signing failure
     */
    SignedOrderResult sign_order(
        const std::string& token_id,
        const std::string& side,
        double price,
        double size,
        uint64_t nonce = 0,
        uint64_t expiration = 0
    );

    /**
     * @brief Sign arbitrary hash (for L1 auth headers)
     * @param hash 32-byte hash to sign
     * @return 0x-prefixed hex signature (130 chars)
     */
    std::string sign_hash(const std::array<uint8_t, 32>& hash);

private:
    // Cryptographic context
    secp256k1_context* ctx_;
    std::array<uint8_t, 32> private_key_;
    address_t address_;
    int chain_id_;
    std::string exchange_address_;

    // Domain separator (cached)
    std::array<uint8_t, 32> domain_hash_;

    // EIP-712 type hashes (cached)
    std::array<uint8_t, 32> order_type_hash_;

    // Helper methods
    void init_secp256k1();
    void compute_address();
    void compute_domain_hash();
    void compute_type_hashes();

    // Encoding helpers
    uint256_t encode_uint256(uint64_t value);
    uint256_t encode_uint256_string(const std::string& value);
    address_t parse_address(const std::string& addr);
    std::vector<uint8_t> encode_order_struct(const OrderData& order, const uint256_t& salt);
    std::array<uint8_t, 32> hash_struct(const OrderData& order, const uint256_t& salt);
    std::array<uint8_t, 32> compute_message_hash(const std::array<uint8_t, 32>& struct_hash);

    // Signing
    std::string ecdsa_sign(const std::array<uint8_t, 32>& message_hash);

    // Utility
    uint256_t generate_salt();
    std::string to_hex(const uint8_t* data, size_t len, bool prefix = true);
    std::vector<uint8_t> from_hex(const std::string& hex);
};
```

#### 2.2. Create order_signer.cpp

**File:** `src/order_signer.cpp`

Key sections to implement:

1. **Constructor & Initialization**
   - Parse private key
   - Initialize secp256k1 context
   - Derive Ethereum address
   - Compute domain separator
   - Cache type hashes

2. **Order Amount Calculation**
   - Convert price/size to maker_amount/taker_amount
   - Handle rounding (based on tick size)
   - Convert to wei (6 decimals)

3. **Struct Encoding**
   - Encode each field to 32 bytes
   - Concatenate in correct order
   - Generate struct hash

4. **Message Hash**
   - Combine domain hash + struct hash
   - Add EIP-712 prefix bytes
   - Keccak-256 hash

5. **ECDSA Signing**
   - Sign with secp256k1
   - Generate recoverable signature
   - Format as hex string

**Implementation details in next section...**

### Phase 3: Integration (3-4 hours)

#### 3.1. Update crypto_utils.hpp

Replace Python-based interface with C++ signer:

```cpp
#pragma once

#include "order_signer.hpp"
#include <string>
#include <memory>

/**
 * @class CryptoUtils
 * @brief Crypto utilities for order signing (native C++ implementation)
 */
class CryptoUtils {
public:
    /**
     * @brief Constructor
     * @param private_key Hex private key
     * @param chain_id Chain ID (137 for Polygon)
     * @param exchange_address Exchange contract address
     */
    CryptoUtils(
        const std::string& private_key,
        int chain_id = 137,
        const std::string& exchange_address = "0x4bFb41d5B3570DeFd03C39a9A4D8dE6Bd8B8982E"
    );

    /**
     * @brief Sign an order (native C++ implementation)
     */
    SignedOrder sign_order(
        const std::string& token_id,
        const std::string& side,
        double price,
        double size,
        uint64_t nonce = 0,
        uint64_t expiration = 0
    );

    /**
     * @brief Get signer address
     */
    std::string address() const;

private:
    std::unique_ptr<OrderSigner> signer_;

    // Convert SignedOrderResult to SignedOrder (for backward compatibility)
    SignedOrder convert_to_signed_order(const SignedOrderResult& result);
};
```

#### 3.2. Update crypto_utils.cpp

```cpp
#include "crypto_utils.hpp"
#include "logger.hpp"

CryptoUtils::CryptoUtils(
    const std::string& private_key,
    int chain_id,
    const std::string& exchange_address
) {
    LOG_CRYPTO_INFO("Initializing native C++ order signer...");
    signer_ = std::make_unique<OrderSigner>(private_key, chain_id, exchange_address);
    LOG_CRYPTO_INFO("✅ Signer initialized: {}", signer_->address());
}

SignedOrder CryptoUtils::sign_order(
    const std::string& token_id,
    const std::string& side,
    double price,
    double size,
    uint64_t nonce,
    uint64_t expiration
) {
    LOG_CRYPTO_INFO("Signing order: {} {} @ {:.4f}", side, size, price);

    auto result = signer_->sign_order(token_id, side, price, size, nonce, expiration);

    LOG_CRYPTO_INFO("✅ Order signed: {}...", result.order_hash.substr(0, 16));

    return convert_to_signed_order(result);
}

std::string CryptoUtils::address() const {
    return signer_->address();
}

SignedOrder CryptoUtils::convert_to_signed_order(const SignedOrderResult& result) {
    // Extract fields from result.to_json()
    auto json = result.to_json();

    SignedOrder order;
    order.signature = result.signature;
    order.order_hash = result.order_hash;
    // ... populate other fields from JSON

    return order;
}
```

#### 3.3. Update order_manager.hpp

Add CryptoUtils initialization:

```cpp
class OrderManager {
public:
    OrderManager(
        boost::asio::io_context& ioc,
        HttpClient& http_client,
        const Config& config
    );

    // ... existing methods ...

private:
    CryptoUtils crypto_;  // Update: will be initialized with private key
    // ... other members ...
};
```

#### 3.4. Update order_manager.cpp Constructor

```cpp
OrderManager::OrderManager(
    boost::asio::io_context& ioc,
    HttpClient& http_client,
    const Config& config
)
    : ioc_(ioc)
    , http_client_(http_client)
    , config_(config)
    , crypto_(config.private_key(), config.chain_id(), config.exchange_address())
    , placement_timeout_timer_(ioc)
{
    LOG_ORDER_INFO("✅ OrderManager initialized with native C++ signer");
}
```

### Phase 4: Configuration (1-2 hours)

#### 4.1. Update Config Class

**include/config.hpp:**
```cpp
class Config {
public:
    // ... existing methods ...

    std::string private_key() const { return private_key_; }
    int chain_id() const { return chain_id_; }
    std::string exchange_address() const { return exchange_address_; }

private:
    std::string private_key_;
    int chain_id_;
    std::string exchange_address_;
};
```

#### 4.2. Update config.json

**config/api_keys.json:**
```json
{
    "private_key": "0x...",
    "chain_id": 137,
    "exchange_address": "0x4bFb41d5B3570DeFd03C39a9A4D8dE6Bd8B8982E",
    "api_key": "...",
    "api_secret": "...",
    "api_passphrase": "...",
    "wallet_address": "0x...",
    "clob_endpoint": "https://clob.polymarket.com",
    "ws_endpoint": "wss://ws-subscriptions-clob.polymarket.com/ws/market"
}
```

---

## Dependencies & Build System

### Required Libraries

| Library | Version | Purpose | Installation |
|---------|---------|---------|--------------|
| **secp256k1** | ≥0.4.0 | ECDSA signing | `brew install secp256k1` |
| **ethash** | ≥1.0.0 | Keccak-256 | FetchContent (CMake) |
| **OpenSSL** | ≥1.1 | HMAC, crypto utils | Already installed |
| **Boost** | ≥1.70 | Asio, threading | Already installed |
| **nlohmann/json** | ≥3.10 | JSON parsing | Already installed |
| **spdlog/fmt** | ≥9.0 | Logging | Already installed |

### CMake Configuration (Full)

```cmake
cmake_minimum_required(VERSION 3.16)
project(polybot VERSION 2.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Options
option(BUILD_TESTS "Build test programs" ON)
option(ENABLE_OPTIMIZATIONS "Enable -O3 optimizations" OFF)

# Find system packages
find_package(OpenSSL REQUIRED)
find_package(Threads REQUIRED)
find_package(Boost REQUIRED COMPONENTS thread system)
find_package(PkgConfig REQUIRED)

pkg_check_modules(SECP256K1 REQUIRED libsecp256k1)

# FetchContent for ethash
include(FetchContent)
FetchContent_Declare(
    ethash
    GIT_REPOSITORY https://github.com/chfast/ethash.git
    GIT_TAG v1.0.1
    GIT_SHALLOW TRUE
)
set(ETHASH_BUILD_TESTS OFF CACHE BOOL "Disable ethash tests")
FetchContent_MakeAvailable(ethash)

# Source files
set(SOURCES
    src/order_signer.cpp
    src/crypto_utils.cpp
    src/order_manager.cpp
    src/order_book.cpp
    src/http_client.cpp
    src/websocket_client.cpp
    src/config.cpp
    src/logger.cpp
    src/arbitrage_strategy.cpp
    src/btc_price_tracker.cpp
    src/position_tracker.cpp
)

# Main executable
add_executable(polybot src/main.cpp ${SOURCES})

target_include_directories(polybot PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${SECP256K1_INCLUDE_DIRS}
)

target_link_libraries(polybot PRIVATE
    OpenSSL::SSL
    OpenSSL::Crypto
    Threads::Threads
    Boost::thread
    Boost::system
    ethash::keccak
    ${SECP256K1_LIBRARIES}
    fmt
)

# Compiler warnings
target_compile_options(polybot PRIVATE
    -Wall -Wextra -Wpedantic -Werror
)

# Optimization flags
if(ENABLE_OPTIMIZATIONS OR CMAKE_BUILD_TYPE STREQUAL "Release")
    target_compile_options(polybot PRIVATE
        -O3 -march=native -flto
    )
    set_target_properties(polybot PROPERTIES
        INTERPROCEDURAL_OPTIMIZATION TRUE
    )
endif()

# Test programs
if(BUILD_TESTS)
    add_executable(test_signature
        test_signature.cpp
        ${SOURCES}
    )
    target_include_directories(test_signature PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${SECP256K1_INCLUDE_DIRS}
    )
    target_link_libraries(test_signature PRIVATE
        OpenSSL::SSL
        OpenSSL::Crypto
        Threads::Threads
        Boost::thread
        Boost::system
        ethash::keccak
        ${SECP256K1_LIBRARIES}
        fmt
    )
endif()

# Install rules
install(TARGETS polybot DESTINATION bin)
```

### Build Commands

```bash
# Configure
cmake -B build -DCMAKE_BUILD_TYPE=Release -DENABLE_OPTIMIZATIONS=ON

# Build
cmake --build build -j$(nproc)

# Run
./build/polybot

# Test
./build/test_signature
```

---

## Testing Strategy

### Unit Tests

#### 1. **Test EIP-712 Encoding** (`test_eip712_encoding.cpp`)

Test individual encoding functions:
- `test_encode_uint256()` - Verify uint256 encoding
- `test_encode_address()` - Verify address padding
- `test_keccak256()` - Compare with known hashes
- `test_type_hash()` - Verify Order type hash
- `test_domain_hash()` - Verify domain separator

#### 2. **Test Order Signing** (`test_order_signing.cpp`)

Compare C++ output with Python reference:
```cpp
void test_order_signature() {
    // Known test case from py-clob-client
    OrderSigner signer("0x1234...", 137);

    auto result = signer.sign_order(
        "1234567890",  // token_id
        "BUY",
        0.50,
        10.0
    );

    // Verify signature format
    ASSERT_EQ(result.signature.length(), 132);  // "0x" + 130 hex chars
    ASSERT_TRUE(result.signature.starts_with("0x"));

    // Verify signature is recoverable to correct address
    address recovered = recover_address(result.order_hash, result.signature);
    ASSERT_EQ(recovered, signer.address());
}
```

#### 3. **Integration Test** (`test_sign_and_submit.cpp`)

End-to-end test:
```cpp
void test_real_order_submission() {
    Config config("config/api_keys_test.json");
    OrderSigner signer(config.private_key(), config.chain_id());

    // Sign order
    auto result = signer.sign_order("1234567890", "BUY", 0.50, 1.0);

    // Submit to API (testnet)
    HttpClient client;
    auto response = client.post("/order", result.to_json());

    // Verify acceptance
    ASSERT_TRUE(response.contains("orderID"));
}
```

### Comparison Testing

#### Python vs C++ Output Comparison

**Test script:** `scripts/compare_signatures.sh`

```bash
#!/bin/bash
# Compare Python and C++ signatures for same order

TOKEN_ID="21742633143463906290569050155826241533067272736897614950488156847949938836455"
SIDE="BUY"
PRICE=0.50
SIZE=10.0

echo "=== Testing Order Signing ==="
echo "Token: $TOKEN_ID"
echo "Side: $SIDE"
echo "Price: $PRICE"
echo "Size: $SIZE"
echo

echo "--- Python (py-clob-client) ---"
PYTHON_OUTPUT=$(python3 scripts/sign_order.py "{\"token_id\":\"$TOKEN_ID\",\"side\":\"$SIDE\",\"price\":$PRICE,\"size\":$SIZE}")
echo "$PYTHON_OUTPUT" | jq .

echo
echo "--- C++ (native signer) ---"
CPP_OUTPUT=$(./build/test_signature "$TOKEN_ID" "$SIDE" "$PRICE" "$SIZE")
echo "$CPP_OUTPUT" | jq .

echo
echo "--- Comparison ---"
PYTHON_SIG=$(echo "$PYTHON_OUTPUT" | jq -r .signature)
CPP_SIG=$(echo "$CPP_OUTPUT" | jq -r .signature)

if [ "$PYTHON_SIG" == "$CPP_SIG" ]; then
    echo "✅ SIGNATURES MATCH!"
else
    echo "❌ SIGNATURES DO NOT MATCH"
    echo "Python: $PYTHON_SIG"
    echo "C++:    $CPP_SIG"
    exit 1
fi
```

### Performance Benchmarks

**Benchmark:** `test_performance.cpp`

```cpp
void benchmark_signing() {
    OrderSigner signer("0x...", 137);

    const int NUM_ITERATIONS = 1000;
    auto start = std::chrono::high_resolution_clock::now();

    for (int i = 0; i < NUM_ITERATIONS; i++) {
        signer.sign_order("1234567890", "BUY", 0.50, 10.0);
    }

    auto end = std::chrono::high_resolution_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::microseconds>(end - start);

    double avg_us = duration.count() / static_cast<double>(NUM_ITERATIONS);

    std::cout << "Average signing time: " << avg_us << " μs\n";
    std::cout << "Throughput: " << (1000000.0 / avg_us) << " signs/sec\n";
}
```

**Expected Results:**
- C++ signing: **1-5 ms** (200-1000 signs/sec)
- Python signing: **50-100 ms** (10-20 signs/sec)
- **Speedup: 20-100x**

---

## Migration Path

### Option 1: Direct Replacement (Recommended)

**Timeline:** 1-2 days
**Risk:** Medium
**Approach:** Replace Python completely in one go

**Steps:**
1. Implement C++ signer (Phase 2)
2. Test extensively against Python reference (Phase 3)
3. Once signatures match, swap implementation (Phase 4)
4. Remove Python dependencies (Phase 5)

**Advantages:**
- Clean cutover
- No dual maintenance
- Immediate performance gains

**Disadvantages:**
- Requires thorough testing before deployment
- No fallback during testing

### Option 2: Gradual Migration with Fallback

**Timeline:** 2-3 days
**Risk:** Low
**Approach:** Support both Python and C++, gradually switch

**Implementation:**
```cpp
class CryptoUtils {
public:
    enum SignerType { PYTHON, CPP, AUTO };

    CryptoUtils(SignerType type = AUTO) : signer_type_(type) {
        if (type == CPP || type == AUTO) {
            try {
                cpp_signer_ = std::make_unique<OrderSigner>(...);
                use_cpp_ = true;
            } catch (...) {
                if (type == CPP) throw;
                LOG_WARN("C++ signer failed, falling back to Python");
                use_cpp_ = false;
            }
        }
    }

    SignedOrder sign_order(...) {
        if (use_cpp_) {
            try {
                return sign_order_cpp(...);
            } catch (const std::exception& e) {
                LOG_ERROR("C++ signing failed: {}", e.what());
                if (signer_type_ == CPP) throw;
                LOG_WARN("Falling back to Python signer");
            }
        }
        return sign_order_python(...);
    }

private:
    SignerType signer_type_;
    bool use_cpp_ = false;
    std::unique_ptr<OrderSigner> cpp_signer_;
};
```

**Advantages:**
- Safe fallback during testing
- Can compare outputs in production
- Gradual rollout

**Disadvantages:**
- More complex code
- Temporary technical debt
- Still requires Python during transition

### Option 3: Parallel Validation

**Timeline:** 3-4 days
**Risk:** Lowest
**Approach:** Run both, compare outputs, validate before use

**Implementation:**
```cpp
SignedOrder sign_order_with_validation(...) {
    // Sign with both
    auto cpp_result = sign_order_cpp(...);
    auto python_result = sign_order_python(...);

    // Compare
    if (cpp_result.signature != python_result.signature) {
        LOG_ERROR("SIGNATURE MISMATCH!");
        LOG_ERROR("C++:    {}", cpp_result.signature);
        LOG_ERROR("Python: {}", python_result.signature);

        // Use Python as authoritative during validation phase
        return python_result;
    }

    LOG_INFO("✅ Signatures match, using C++ result");
    return cpp_result;
}
```

**Advantages:**
- Highest confidence
- Catches any implementation bugs
- Production-safe validation

**Disadvantages:**
- 2x signing latency during validation
- Most complex implementation
- Longest timeline

---

## Risk Mitigation

### Technical Risks

#### Risk 1: Incorrect EIP-712 Implementation

**Impact:** HIGH - Invalid signatures = rejected orders
**Probability:** MEDIUM
**Mitigation:**
- Extensive unit tests with known test vectors
- Comparison testing against Python reference
- Gradual rollout with validation (Option 3)
- Code review of cryptographic primitives

#### Risk 2: Library Compatibility Issues

**Impact:** MEDIUM - Build failures, runtime crashes
**Probability:** LOW
**Mitigation:**
- Use well-tested libraries (secp256k1, ethash)
- Version pinning in CMakeLists.txt
- CI/CD with multiple platforms
- Containerized builds for reproducibility

#### Risk 3: Performance Regression

**Impact:** LOW - Unlikely with native C++
**Probability:** VERY LOW
**Mitigation:**
- Benchmark before/after
- Profile critical paths
- Measure end-to-end latency

#### Risk 4: Platform-Specific Bugs

**Impact:** MEDIUM - Fails on some systems
**Probability:** LOW
**Mitigation:**
- Test on macOS and Linux
- Use portable libraries
- Avoid platform-specific optimizations initially

### Operational Risks

#### Risk 1: Deployment Complexity

**Impact:** LOW - Easier deployment actually
**Probability:** LOW
**Mitigation:**
- Document new build process
- Update deployment scripts
- Remove Python installation steps

#### Risk 2: Debugging Difficulty

**Impact:** MEDIUM - Crypto bugs can be obscure
**Probability:** MEDIUM
**Mitigation:**
- Extensive logging in signer
- Comparison testing in production
- Keep Python code for reference

---

## Timeline & Effort Estimation

### Detailed Breakdown

| Phase | Task | Time | Complexity |
|-------|------|------|------------|
| **Phase 1: Setup** | | **3 hours** | Low |
| 1.1 | Install secp256k1 | 0.5h | Low |
| 1.2 | Create CMakeLists.txt | 1.5h | Medium |
| 1.3 | Configure FetchContent for ethash | 0.5h | Low |
| 1.4 | Test build system | 0.5h | Low |
| **Phase 2: Implementation** | | **8 hours** | High |
| 2.1 | Create order_signer.hpp | 1h | Medium |
| 2.2 | Implement encoding helpers | 2h | High |
| 2.3 | Implement EIP-712 hashing | 2h | High |
| 2.4 | Implement ECDSA signing | 2h | High |
| 2.5 | Implement address derivation | 0.5h | Medium |
| 2.6 | Add logging and error handling | 0.5h | Low |
| **Phase 3: Integration** | | **4 hours** | Medium |
| 3.1 | Update crypto_utils.hpp/cpp | 1h | Medium |
| 3.2 | Update order_manager | 1h | Low |
| 3.3 | Update config handling | 1h | Low |
| 3.4 | Integration testing | 1h | Medium |
| **Phase 4: Testing** | | **6 hours** | High |
| 4.1 | Write unit tests | 2h | Medium |
| 4.2 | Create comparison tests | 2h | Medium |
| 4.3 | Run benchmarks | 1h | Low |
| 4.4 | Fix any bugs found | 1h | Variable |
| **Phase 5: Cleanup** | | **2 hours** | Low |
| 5.1 | Remove Python scripts (keep for reference) | 0.5h | Low |
| 5.2 | Update documentation | 1h | Low |
| 5.3 | Update deployment docs | 0.5h | Low |
| **TOTAL** | | **23 hours** | |

### Recommended Schedule

**Day 1 (8 hours):**
- Phase 1: Setup (3h)
- Phase 2: Core implementation start (5h)

**Day 2 (8 hours):**
- Phase 2: Complete implementation (3h)
- Phase 3: Integration (4h)
- Phase 4: Basic testing (1h)

**Day 3 (7 hours):**
- Phase 4: Thorough testing (5h)
- Phase 5: Cleanup & docs (2h)

**Total: 3 days (23 hours effective work)**

---

## Success Criteria

### Must Have (Blocking)

✅ **Functional Correctness**
- [ ] C++ signatures match Python signatures for all test cases
- [ ] Orders successfully submit to Polymarket API
- [ ] Orders successfully fill on testnet
- [ ] No signature validation errors

✅ **Performance**
- [ ] Signing latency < 10ms (vs 50-100ms Python)
- [ ] No regression in overall order placement latency
- [ ] Memory usage stable (no leaks)

✅ **Reliability**
- [ ] Zero crashes in 1000+ order test
- [ ] Proper error handling and logging
- [ ] Clean shutdown (no resource leaks)

### Should Have (Important)

✅ **Code Quality**
- [ ] Code compiles with -Wall -Wextra -Werror
- [ ] Unit tests for all crypto functions
- [ ] Integration tests pass
- [ ] Documentation complete

✅ **Deployment**
- [ ] Single binary deployment
- [ ] No Python dependencies required
- [ ] Build scripts updated
- [ ] Deployment docs updated

### Nice to Have (Optional)

✅ **Optimization**
- [ ] LTO enabled for release builds
- [ ] Signature caching for repeated orders
- [ ] Batch signing support

✅ **Developer Experience**
- [ ] CMake presets for common configs
- [ ] VSCode/CLion integration
- [ ] Comprehensive logging

---

## Appendix

### A. Reference Implementations

1. **polymarket-cpp-client**
   - URL: https://github.com/SebastianBoehler/polymarket-cpp-client
   - Key files: src/order_signer.cpp, include/order_signer.hpp

2. **py-clob-client** (Python reference)
   - Package: py-clob-client==0.34.5
   - Key files: py_order_utils/builders/order_builder.py

3. **EIP-712 Specification**
   - URL: https://eips.ethereum.org/EIPS/eip-712

### B. Library Documentation

1. **secp256k1**
   - Docs: https://github.com/bitcoin-core/secp256k1
   - Key functions: secp256k1_ecdsa_sign_recoverable

2. **ethash (Keccak)**
   - Docs: https://github.com/chfast/ethash
   - Key functions: ethash::keccak256

3. **OpenSSL**
   - Docs: https://www.openssl.org/docs/
   - Key functions: HMAC, EVP_sha256

### C. Test Vectors

**Known Test Case 1:**
```json
{
  "token_id": "21742633143463906290569050155826241533067272736897614950488156847949938836455",
  "side": "BUY",
  "price": 0.50,
  "size": 10.0,
  "expected_signature": "0x...",  // From py-clob-client
  "expected_order_hash": "0x..."
}
```

**EIP-712 Domain:**
```json
{
  "name": "Polymarket CTF Exchange",
  "version": "1",
  "chainId": 137,
  "verifyingContract": "0x4bFb41d5B3570DeFd03C39a9A4D8dE6Bd8B8982E"
}
```

### D. Deployment Checklist

Pre-deployment:
- [ ] All tests passing
- [ ] Benchmarks show improvement
- [ ] Code review completed
- [ ] Documentation updated
- [ ] Config files updated
- [ ] Backup Python code in separate branch

Deployment:
- [ ] Build release binary with optimizations
- [ ] Test on staging environment
- [ ] Monitor first 100 orders closely
- [ ] Compare signatures with Python (if fallback enabled)
- [ ] Verify fills on Polymarket

Post-deployment:
- [ ] Monitor error rates
- [ ] Compare latencies
- [ ] Check memory usage
- [ ] Archive Python code

---

## Conclusion

This plan provides a comprehensive path to removing the Python dependency from the Polymarket C++ trading bot. By leveraging the proven polymarket-cpp-client implementation as a reference, we can achieve:

1. **20-100x performance improvement** in order signing
2. **Simplified deployment** (single binary, no Python)
3. **Increased reliability** (no subprocess failures)
4. **Better maintainability** (pure C++ codebase)

The implementation is estimated at **23 hours** over **3 days**, with thorough testing and validation to ensure correctness.

**Recommended approach:** Start with Option 3 (Parallel Validation) for highest confidence, then switch to C++-only once validated in production.

---

**Next Steps:**
1. Review this plan
2. Set up development environment (Phase 1)
3. Begin core implementation (Phase 2)
4. Iterate with testing and validation

**Questions or concerns?** Review the Risk Mitigation section and adjust the migration strategy as needed.
