#!/usr/bin/env python3
"""
Withdraw USDC from Polymarket proxy to signing wallet for API trading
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
print("Withdraw USDC from Proxy for API Trading")
print("=" * 70)
print()

# Initialize client
client = ClobClient(
    host=config['clob_endpoint'],
    chain_id=config['chain_id'],
    key=config['private_key']
)

signing_wallet = client.signer.address()
print(f"Signing Wallet: {signing_wallet}")
print(f"Proxy Address:  0x7f19a2beda033a3d95f3c6174e94bdc0e862fa09")
print()
print("Current status:")
print("  Proxy has:         $11.74 USDC")
print("  Signing wallet has: $0.00 USDC")
print()
print("For API trading, USDC needs to be in your signing wallet.")
print()

# Set API creds
creds = client.create_or_derive_api_creds()
client.set_api_creds(creds)

# Amount to withdraw (in USDC, as a string)
withdraw_amount = "11.74"

print(f"Withdrawing ${withdraw_amount} USDC from proxy to signing wallet...")
print("(This requires a blockchain transaction)")
print()

try:
    # Withdraw from proxy to main wallet
    tx_hash = client.withdraw(withdraw_amount)

    print("=" * 70)
    print("✅ Withdrawal Successful!")
    print("=" * 70)
    print()
    print(f"Transaction hash: {tx_hash}")
    print(f"Check status: https://polygonscan.com/tx/{tx_hash}")
    print()
    print("Wait for confirmation (~30 seconds), then check balance:")
    print(f"  https://polygonscan.com/address/{signing_wallet}")
    print()
    print("Once confirmed, test your C++ order:")
    print(f"  ./build/test_order_api 41714828163594932523685164776031962879341560287826777241850122801975469988499 0.50 5.0")
    print()

except Exception as e:
    print(f"❌ Error: {e}")
    print()

    error_str = str(e).lower()

    if "insufficient funds" in error_str or "gas" in error_str:
        print("Not enough MATIC for gas fees")
        print(f"  Current MATIC: 0.1 POL")
        print("  This should be enough, wait a moment and try again")

    elif "withdraw" in error_str or "not found" in error_str:
        print("The withdraw method may not be available")
        print()
        print("Alternative: Deposit fresh USDC directly to your signing wallet:")
        print(f"  Address: {signing_wallet}")
        print(f"  Network: Polygon")
        print(f"  Token: USDC")
        print()
        print("This will let you use the API while keeping your $11.74 on the website")

    else:
        print("Try checking the py-clob-client documentation for withdrawal")

print()
