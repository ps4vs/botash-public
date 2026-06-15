#!/usr/bin/env python3
"""
Find an active Polymarket market with liquidity
"""

import json
import requests

# Get active markets from Polymarket
print("Fetching active markets from Polymarket...")
print()

# Use the Polymarket Gamma API to get active markets
response = requests.get("https://gamma-api.polymarket.com/markets?active=true&closed=false&limit=10")

if response.status_code != 200:
    print(f"Failed to fetch markets: {response.status_code}")
    print(response.text)
    exit(1)

markets = response.json()

print(f"Found {len(markets)} active markets")
print()

# Display first few markets with their token IDs
for i, market in enumerate(markets[:5], 1):
    print(f"Market {i}: {market.get('question', 'Unknown')}")
    print(f"  Market ID: {market.get('id', 'Unknown')}")
    print(f"  Active: {market.get('active', False)}")
    print(f"  Closed: {market.get('closed', False)}")

    # Get tokens (outcomes)
    tokens = market.get('tokens', [])
    if tokens:
        print(f"  Tokens:")
        for token in tokens:
            token_id = token.get('token_id', 'Unknown')
            outcome = token.get('outcome', 'Unknown')
            print(f"    - {outcome}: {token_id}")
    print()

# Get the first market's first token for testing
if markets and markets[0].get('tokens'):
    test_token = markets[0]['tokens'][0]
    test_token_id = test_token.get('token_id')
    test_outcome = test_token.get('outcome')

    print("=" * 60)
    print("SUGGESTED TEST TOKEN:")
    print(f"Market: {markets[0].get('question')}")
    print(f"Outcome: {test_outcome}")
    print(f"Token ID: {test_token_id}")
    print("=" * 60)
