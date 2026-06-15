# Polymarket Arbitrage Bot Makefile
# Author: Trading Bot Project
# Description: Build system for low-latency C++ trading bot

# ============================================================================
# Compiler and Build Configuration
# ============================================================================

CXX := g++
TARGET := polybot
BUILD_DIR := build
SRC_DIR := src
INCLUDE_DIR := include

# Source files (will auto-detect all .cpp files in src/)
SOURCES := $(wildcard $(SRC_DIR)/*.cpp)
OBJECTS := $(patsubst $(SRC_DIR)/%.cpp,$(BUILD_DIR)/%.o,$(SOURCES))

# Backtest sources (all .cpp files in src/backtest/)
BACKTEST_SOURCES := $(wildcard $(SRC_DIR)/backtest/*.cpp)
BACKTEST_OBJECTS := $(patsubst $(SRC_DIR)/backtest/%.cpp,$(BUILD_DIR)/backtest/%.o,$(BACKTEST_SOURCES))

# Data recorder (shared between live and backtest)
DATA_RECORDER_OBJ := $(BUILD_DIR)/data_recorder.o

# Add ethash keccak.c implementation
ETHASH_KECCAK := lib/ethash/lib/keccak/keccak.c
OBJECTS += $(BUILD_DIR)/keccak.o

DEPENDS := $(OBJECTS:.o=.d) $(BACKTEST_OBJECTS:.o=.d) $(DATA_RECORDER_OBJ:.o=.d)

# ============================================================================
# Compiler Flags - Optimized for Low Latency
# ============================================================================

# C++ Standard: Use C++17 for modern features
CXXFLAGS := -std=c++17 -I$(INCLUDE_DIR)

# Warning flags: Be strict to catch potential bugs early
CXXFLAGS += -Wall -Wextra -Wpedantic -Werror

# Common flags for all builds
CXXFLAGS += -MMD -MP  # Generate dependency files

# Debug vs Release configurations
DEBUG_FLAGS := -g -O0 -DDEBUG
RELEASE_FLAGS := -O3 -march=native -DNDEBUG -flto

# Default to debug build
CXXFLAGS += $(DEBUG_FLAGS)

# ============================================================================
# Linker Flags - Link required libraries
# ============================================================================

LDFLAGS :=

# Boost libraries (Beast/Asio are mostly header-only, just need threading)
# Note: boost::system is header-only since Boost 1.69+
LDFLAGS += -lboost_thread

# OpenSSL for HMAC-SHA256 and TLS
LDFLAGS += -lssl -lcrypto

# Threading support
LDFLAGS += -lpthread

# fmt library (required by spdlog)
LDFLAGS += -lfmt

# Crypto libraries for native signing
LDFLAGS += -lsecp256k1

# ethash for Keccak-256 (header-only from lib/)
CXXFLAGS += -I$(PWD)/lib/ethash/include

# Rust CLOB client FFI library (official rust-clob-client/ffi)
RUST_CLOB_LIB := /Users/subhashp/Personal/PolyMarket/rs-clob-client/target/release/libpolymarket_client_sdk.a
RUST_CLOB_LDFLAGS := -L/Users/subhashp/Personal/PolyMarket/rs-clob-client/target/release -lpolymarket_client_sdk -ldl -lm
CXXFLAGS += -I/Users/subhashp/Personal/PolyMarket/rs-clob-client/include

# macOS specific: May need to add Homebrew paths
UNAME_S := $(shell uname -s)
ifeq ($(UNAME_S),Darwin)
    # Homebrew paths on macOS (Apple Silicon)
    HOMEBREW_PREFIX := $(shell brew --prefix 2>/dev/null || echo /usr/local)
    CXXFLAGS += -I$(HOMEBREW_PREFIX)/include
    LDFLAGS += -L$(HOMEBREW_PREFIX)/lib
endif

# ============================================================================
# Build Targets
# ============================================================================

# Default target
.PHONY: all
all: $(BUILD_DIR)/$(TARGET)

# Release build target
.PHONY: release
release: CXXFLAGS := -std=c++17 -I$(INCLUDE_DIR) -Wall -Wextra -Wpedantic -MMD -MP $(RELEASE_FLAGS)
release: clean $(BUILD_DIR)/$(TARGET)
	@echo "✅ Release build complete with optimizations: -O3 -march=native -flto"

# Link the final executable
$(BUILD_DIR)/$(TARGET): $(OBJECTS)
	@echo "🔗 Linking $(TARGET)..."
	@if [ -f "$(RUST_CLOB_LIB)" ]; then \
		echo "   Linking with Rust library..."; \
		$(CXX) $(OBJECTS) -o $@ $(LDFLAGS) $(RUST_CLOB_LDFLAGS); \
	else \
		echo "   Rust library not found, linking without it..."; \
		$(CXX) $(OBJECTS) -o $@ $(LDFLAGS); \
	fi
	@echo "✅ Build complete: $@"

# Compile source files to object files
$(BUILD_DIR)/%.o: $(SRC_DIR)/%.cpp | $(BUILD_DIR)
	@echo "🔨 Compiling $<..."
	$(CXX) $(CXXFLAGS) -c $< -o $@

# Compile ethash keccak.c (C file, use gcc)
$(BUILD_DIR)/keccak.o: $(ETHASH_KECCAK) | $(BUILD_DIR)
	@echo "🔨 Compiling ethash keccak..."
	gcc -std=c99 -I$(PWD)/lib/ethash/include -c $< -o $@

# Create build directory if it doesn't exist
$(BUILD_DIR):
	@mkdir -p $(BUILD_DIR)
	@mkdir -p $(BUILD_DIR)/backtest

# ============================================================================
# Utility Targets
# ============================================================================

# Run the program
.PHONY: run
run: $(BUILD_DIR)/$(TARGET)
	@echo "🚀 Running $(TARGET)..."
	@./$(BUILD_DIR)/$(TARGET)

# ============================================================================
# Backtest Target
# ============================================================================

BACKTEST_TARGET := backtest_runner
BACKTEST_MAIN := backtest_main.cpp
BACKTEST_MAIN_OBJ := $(BUILD_DIR)/backtest_main.o

# Common objects needed for backtest (exclude main.o and Rust FFI-dependent files)
COMMON_OBJECTS := $(filter-out $(BUILD_DIR)/main.o $(BUILD_DIR)/clob_client.o $(BUILD_DIR)/order_manager.o $(BUILD_DIR)/position_tracker.o,$(OBJECTS))

# Build backtest executable
$(BUILD_DIR)/$(BACKTEST_TARGET): $(BACKTEST_MAIN_OBJ) $(BACKTEST_OBJECTS) $(COMMON_OBJECTS)
	@echo "🔗 Linking $(BACKTEST_TARGET)..."
	$(CXX) $(BACKTEST_MAIN_OBJ) $(BACKTEST_OBJECTS) $(COMMON_OBJECTS) -o $@ $(LDFLAGS)
	@echo "✅ Backtest build complete: $@"

# Compile backtest main
$(BUILD_DIR)/backtest_main.o: $(BACKTEST_MAIN) | $(BUILD_DIR)
	@echo "🔨 Compiling $<..."
	$(CXX) $(CXXFLAGS) -c $< -o $@

# Compile backtest source files
$(BUILD_DIR)/backtest/%.o: $(SRC_DIR)/backtest/%.cpp | $(BUILD_DIR)
	@echo "🔨 Compiling $<..."
	$(CXX) $(CXXFLAGS) -c $< -o $@

# Compile data recorder
$(BUILD_DIR)/data_recorder.o: $(SRC_DIR)/data_recorder.cpp | $(BUILD_DIR)
	@echo "🔨 Compiling $<..."
	$(CXX) $(CXXFLAGS) -c $< -o $@

# Build backtest shortcut
.PHONY: backtest
backtest: $(BUILD_DIR)/$(BACKTEST_TARGET)

# ============================================================================
# Test Targets
# ============================================================================

# Build the order API test program
TEST_ORDER_API := test_order_api
TEST_ORDER_API_SRC := test_order_api.cpp
TEST_ORDER_API_OBJ := $(BUILD_DIR)/test_order_api.o

# Required object files for the test (exclude main.o)
TEST_OBJECTS := $(filter-out $(BUILD_DIR)/main.o,$(OBJECTS))

$(BUILD_DIR)/$(TEST_ORDER_API): $(TEST_ORDER_API_OBJ) $(TEST_OBJECTS)
	@echo "🔗 Linking $(TEST_ORDER_API)..."
	@if [ -f "$(RUST_CLOB_LIB)" ]; then \
		$(CXX) $(TEST_ORDER_API_OBJ) $(TEST_OBJECTS) -o $@ $(LDFLAGS) $(RUST_CLOB_LDFLAGS); \
	else \
		$(CXX) $(TEST_ORDER_API_OBJ) $(TEST_OBJECTS) -o $@ $(LDFLAGS); \
	fi
	@echo "✅ Test build complete: $@"

$(BUILD_DIR)/test_order_api.o: test_order_api.cpp | $(BUILD_DIR)
	@echo "🔨 Compiling $<..."
	$(CXX) $(CXXFLAGS) -c $< -o $@

# Build and run the test
.PHONY: test-order-api
test-order-api: $(BUILD_DIR)/$(TEST_ORDER_API)
	@echo "🧪 Running order API test..."
	@./$(BUILD_DIR)/$(TEST_ORDER_API)


# Clean build artifacts
.PHONY: clean
clean:
	@echo "🧹 Cleaning build artifacts..."
	@rm -rf $(BUILD_DIR)
	@echo "✅ Clean complete"

# Show build configuration (useful for debugging Makefile)
.PHONY: info
info:
	@echo "=== Build Configuration ==="
	@echo "CXX:      $(CXX)"
	@echo "CXXFLAGS: $(CXXFLAGS)"
	@echo "LDFLAGS:  $(LDFLAGS)"
	@echo "SOURCES:  $(SOURCES)"
	@echo "OBJECTS:  $(OBJECTS)"
	@echo "TARGET:   $(BUILD_DIR)/$(TARGET)"
	@echo "=========================="

# Install dependencies (macOS)
.PHONY: install-deps-mac
install-deps-mac:
	@echo "📦 Installing dependencies via Homebrew..."
	brew install boost openssl nlohmann-json spdlog
	@echo "✅ Dependencies installed"

# Install dependencies (Ubuntu/Debian)
.PHONY: install-deps-linux
install-deps-linux:
	@echo "📦 Installing dependencies via apt-get..."
	sudo apt-get update
	sudo apt-get install -y libboost-all-dev libssl-dev nlohmann-json3-dev libspdlog-dev
	@echo "✅ Dependencies installed"

# Help target
.PHONY: help
help:
	@echo "Available targets:"
	@echo "  make              - Build debug version (default)"
	@echo "  make release      - Build optimized release version (-O3 -march=native)"
	@echo "  make run          - Build and run the program"
	@echo "  make backtest     - Build backtest executable"
	@echo "  make test-order-api - Build and run order API test"
	@echo "  make clean        - Remove build artifacts"
	@echo "  make info         - Show build configuration"
	@echo "  make install-deps-mac   - Install dependencies (macOS)"
	@echo "  make install-deps-linux - Install dependencies (Ubuntu/Debian)"
	@echo "  make help         - Show this help message"

# ============================================================================
# Advanced: Performance Profiling
# ============================================================================

# Build with profiling enabled
.PHONY: profile
profile: CXXFLAGS += -pg
profile: clean $(BUILD_DIR)/$(TARGET)
	@echo "✅ Profile build complete. Run program, then use 'gprof' to analyze."

# ============================================================================
# Include auto-generated dependencies
# ============================================================================

-include $(DEPENDS)
