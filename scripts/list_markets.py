#!/usr/bin/env python3
"""
List available markets using py-clob-client
"""

import json
import os
from py_clob_client.client import ClobClient

def load_config():
    config_path = os.path.join(os.path.dirname(__file__), '..', 'config', 'api_keys.json')
    with open(config_path, 'r') as f:
        return json.load(f)

config = load_config()

# Initialize client
client = ClobClient(
    host=config['clob_endpoint'],
    chain_id=config['chain_id'],
    key=config['private_key']
)

print("Fetching markets from CLOB...")
print()

try:
    # Get markets (this might not work without proper endpoint)
    # Try to get sampling markets
    markets = client.get_sampling_markets()

    if markets:
        print(f"Found {len(markets)} sampling markets")
        for i, market in enumerate(markets[:5], 1):
            print(f"\nMarket {i}:")
            print(json.dumps(market, indent=2))
    else:
        print("No markets returned")

except Exception as e:
    print(f"Error fetching markets: {e}")
    print()
    print("Note: This is expected. Polymarket may not have public market listing endpoints.")
    print("To test orders, you need to:")
    print("1. Visit polymarket.com")
    print("2. Find an active market")
    print("3. Get the token_id from the market page or API")
