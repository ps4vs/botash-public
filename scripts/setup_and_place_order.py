#!/usr/bin/env python3
"""
Setup wallet and place order on Polymarket
"""

import json
import os
from py_clob_client.client import ClobClient
from py_clob_client.clob_types import OrderArgs
from py_clob_client.order_builder.constants import BUY

def load_config():
    config_path = os.path.join(os.path.dirname(__file__), '..', 'config', 'api_keys.json')
    with open(config_path, 'r') as f:
        return json.load(f)

config = load_config()

print("=" * 70)
print("Polymarket Order Setup & Placement")
print("=" * 70)
print()

# Initialize client
print("Initializing client...")
client = ClobClient(
    host=config['clob_endpoint'],
    chain_id=config['chain_id'],
    key=config['private_key']
)
print(f"Wallet: {client.signer.address()}")
print()

# Derive and set credentials
print("Setting up API credentials...")
creds = client.create_or_derive_api_creds()
client.set_api_creds(creds)
print(f"API Key: {creds.api_key}")
print()

# Check USDC balance
print("Checking USDC balance...")
try:
    balance = client.get_balance()
    print(f"USDC Balance: ${balance}")

    if float(balance) < 5:
        print()
        print("⚠️  WARNING: Insufficient USDC balance!")
        print(f"   Current: ${balance}")
        print(f"   Required: $5.00 (for 5 shares at $0.50 + fees)")
        print()
        print("To fund your wallet:")
        print(f"   1. Send USDC to: {client.signer.address()}")
        print(f"   2. Network: Polygon (Chain ID 137)")
        print(f"   3. Token: USDC (0x2791Bca1f2de4661ED88A30C99A7a9449Aa84174)")
        print()
        response = input("Do you want to continue anyway? (yes/no): ")
        if response.lower() != 'yes':
            print("Aborted.")
            exit(0)
except Exception as e:
    print(f"Could not check balance: {e}")
    print("Continuing anyway...")

print()

# Check and set allowance
print("Checking Polymarket contract allowance...")
try:
    # Check current allowance
    allowance = client.get_allowance()
    print(f"Current allowance: ${allowance}")

    if float(allowance) < 1000:
        print("Setting unlimited allowance for Polymarket contract...")
        print("(This is a one-time blockchain transaction)")

        tx_hash = client.set_allowance()
        print(f"✅ Allowance set! Transaction hash: {tx_hash}")
        print()
    else:
        print("✅ Sufficient allowance already set")
        print()
except Exception as e:
    print(f"Error setting allowance: {e}")
    print("This may require MATIC for gas fees on Polygon")
    print()
    response = input("Continue without setting allowance? (yes/no): ")
    if response.lower() != 'yes':
        print("Aborted.")
        exit(0)
    print()

# Create order
print("=" * 70)
print("Creating Order")
print("=" * 70)
print()

# Market: Will Justin Sun meet with Elon Musk in 2026
token_id = "41714828163594932523685164776031962879341560287826777241850122801975469988499"  # Yes token
price = 0.50
size = 5.0

print(f"Market: Will Justin Sun meet with Elon Musk in 2026")
print(f"Outcome: YES")
print(f"Price: ${price}")
print(f"Size: {size} shares")
print(f"Total cost: ${price * size} (plus fees)")
print()

# Create and sign order
print("Signing order...")
order_args = OrderArgs(
    token_id=token_id,
    price=price,
    size=size,
    side=BUY
)

signed_order = client.create_order(order_args)
print(f"✅ Order signed")
print(f"   Order hash: {signed_order.order.hash_struct().hex()}")
print()

# Submit order
print("Submitting order to Polymarket...")
try:
    result = client.post_order(signed_order, "GTC")
    print("=" * 70)
    print("🎉 ORDER PLACED SUCCESSFULLY!")
    print("=" * 70)
    print()
    print(json.dumps(result, indent=2))
    print()

    if 'orderID' in result:
        print(f"Order ID: {result['orderID']}")
        print()
        print("You can track your order at:")
        print(f"https://polymarket.com/activity")

except Exception as e:
    print("=" * 70)
    print("❌ ORDER SUBMISSION FAILED")
    print("=" * 70)
    print()
    print(f"Error: {e}")
    print()

    error_str = str(e)

    if "not enough balance" in error_str.lower():
        print("Reason: Insufficient USDC balance")
        print()
        print("Solutions:")
        print(f"  1. Send USDC to: {client.signer.address()}")
        print(f"     Network: Polygon")
        print(f"     Amount: At least $5 USDC (plus some extra for fees)")
        print()
        print("  2. You can bridge USDC to Polygon at:")
        print("     - https://wallet.polygon.technology/bridge")
        print("     - https://app.uniswap.org/ (using cross-chain swap)")

    elif "allowance" in error_str.lower():
        print("Reason: Polymarket contract not approved")
        print()
        print("Solution:")
        print("  Run: client.set_allowance()")

    elif "orderbook" in error_str.lower():
        print("Reason: Market/orderbook not active")
        print()
        print("Note: This usually means the market doesn't exist or is closed")

    else:
        print("This may be due to:")
        print("  - Insufficient balance")
        print("  - Missing allowance")
        print("  - Network issues")
        print("  - Market temporarily unavailable")
