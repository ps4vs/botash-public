#!/usr/bin/env python3
"""
One-time wallet setup for C++ trading bot
Checks balance and sets Polymarket contract allowance
"""

import json
import os
from py_clob_client.client import ClobClient

def load_config():
    config_path = os.path.join(os.path.dirname(__file__), '..', 'config', 'api_keys.json')
    with open(config_path, 'r') as f:
        return json.load(f)

config = load_config()

print("=" * 70)
print("Wallet Setup for C++ Trading Bot")
print("=" * 70)
print()

# Initialize client
client = ClobClient(
    host=config['clob_endpoint'],
    chain_id=config['chain_id'],
    key=config['private_key']
)

wallet_address = client.signer.address()
print(f"Wallet Address: {wallet_address}")
print()

# Check USDC balance
print("Checking USDC balance...")
try:
    balance = client.get_balance()
    print(f"  Current Balance: ${balance} USDC")

    if float(balance) < 10:
        print()
        print("⚠️  You need to fund your wallet with USDC on Polygon")
        print()
        print("How to fund:")
        print(f"  1. Send USDC to: {wallet_address}")
        print(f"  2. Network: Polygon (Chain ID 137)")
        print(f"  3. USDC Contract: 0x2791Bca1f2de4661ED88A30C99A7a9449Aa84174")
        print()
        print("Options to get USDC on Polygon:")
        print("  • Bridge from Ethereum: https://wallet.polygon.technology/bridge")
        print("  • Buy on Polygon DEX: https://app.uniswap.org/")
        print("  • Transfer from exchange (Coinbase, Binance, etc.)")
        print()
except Exception as e:
    print(f"  Error checking balance: {e}")

print()

# Check allowance
print("Checking Polymarket allowance...")
try:
    allowance = client.get_allowance()
    print(f"  Current Allowance: ${allowance}")

    if float(allowance) < 1000:
        print()
        print("Setting unlimited allowance for Polymarket...")
        print("(One-time transaction, requires MATIC for gas)")
        print()

        # This will prompt for confirmation
        tx_hash = client.set_allowance()
        print()
        print(f"✅ Allowance set successfully!")
        print(f"   Transaction: {tx_hash}")
        print()
    else:
        print(f"  ✅ Allowance already set (sufficient)")
        print()

except Exception as e:
    print(f"  Error: {e}")
    print()
    print("Note: You need MATIC on Polygon for gas fees")
    print("      Get some from a faucet or bridge from Ethereum")
    print()

print("=" * 70)
print("Setup Status")
print("=" * 70)
print()

# Final status check
try:
    balance = float(client.get_balance())
    allowance = float(client.get_allowance())

    if balance >= 10 and allowance >= 1000:
        print("✅ Wallet is ready for C++ trading!")
        print()
        print("You can now use your C++ code to place orders:")
        print(f"  ./build/test_order_api <token_id> <price> <size>")
        print()
        print("Example:")
        print(f"  ./build/test_order_api 41714828163594932523685164776031962879341560287826777241850122801975469988499 0.50 5.0")
    else:
        print("⚠️  Wallet setup incomplete:")
        if balance < 10:
            print(f"   • Fund wallet with at least $10 USDC (current: ${balance})")
        if allowance < 1000:
            print(f"   • Set Polymarket allowance (current: ${allowance})")
        print()
        print("Run this script again after funding the wallet.")

except Exception as e:
    print(f"Could not verify setup: {e}")

print()
