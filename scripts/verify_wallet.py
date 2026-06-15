#!/usr/bin/env python3
"""
Verify that the wallet address matches the private key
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
print("Wallet Verification")
print("=" * 70)
print()

# What's in the config file
print("From config/api_keys.json:")
print(f"  wallet_address: {config['wallet_address']}")
print(f"  private_key:    {config['private_key'][:10]}...{config['private_key'][-6:]}")
print()

# Derive the actual address from the private key
print("Deriving address from private key...")
client = ClobClient(
    host=config['clob_endpoint'],
    chain_id=config['chain_id'],
    key=config['private_key']
)

derived_address = client.signer.address()
print(f"  Derived address: {derived_address}")
print()

# Compare
print("=" * 70)
if derived_address.lower() == config['wallet_address'].lower():
    print("✅ VERIFIED: The wallet address matches your private key!")
    print()
    print(f"Your wallet address is: {derived_address}")
    print()
    print("This is the address you should fund with USDC on Polygon.")
else:
    print("⚠️  MISMATCH: Config file has wrong wallet address!")
    print()
    print(f"  Config says:     {config['wallet_address']}")
    print(f"  Should be:       {derived_address}")
    print()
    print("The config file will be updated automatically.")

print()
print("To check your wallet balance on Polygon:")
print(f"  https://polygonscan.com/address/{derived_address}")
print()
