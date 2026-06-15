#!/usr/bin/env python3
"""
Test if API credentials actually work with py-clob-client
"""

import json
from py_clob_client.client import ClobClient
from py_clob_client.clob_types import ApiCreds

def main():
    # Load config
    with open('config/api_keys.json', 'r') as f:
        config = json.load(f)

    print("========================================")
    print("  Testing API Credentials")
    print("========================================\n")

    # Create client with credentials
    creds = ApiCreds(
        api_key=config['api_key'],
        api_secret=config['api_secret'],
        api_passphrase=config['api_passphrase']
    )

    client = ClobClient(
        host=config['clob_endpoint'],
        chain_id=config['chain_id'],
        key=config['private_key'],
        creds=creds
    )

    print(f"Wallet: {config['wallet_address']}")
    print(f"API Key: {config['api_key']}")
    print()

    # Test 1: Get API keys (requires auth)
    print("[Test 1] Getting API keys...")
    try:
        keys = client.get_api_keys()
        print(f"✅ Success! Found {len(keys)} API keys")
        for key in keys:
            print(f"  - {key}")
    except Exception as e:
        print(f"❌ Failed: {e}\n")

    # Test 2: Get balance (requires auth)
    print("[Test 2] Getting balance...")
    try:
        balance = client.get_balance_allowance()
        print(f"✅ Success! Balance: {balance}")
    except Exception as e:
        print(f"❌ Failed: {e}\n")

    # Test 3: Get open orders (requires auth)
    print("[Test 3] Getting open orders...")
    try:
        orders = client.get_orders()
        print(f"✅ Success! Found {len(orders)} orders")
    except Exception as e:
        print(f"❌ Failed: {e}\n")

if __name__ == '__main__':
    main()
