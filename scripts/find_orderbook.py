#!/usr/bin/env python3
"""
Find markets with active orderbooks using CLOB API
"""

import json
import requests

print("Fetching active markets from Gamma API...")

# Get markets
response = requests.get("https://gamma-api.polymarket.com/markets?active=true&closed=false&limit=5")
markets = response.json()

print(f"Found {len(markets)} markets")
print()

# For each market, get the condition_id and fetch tokens
for market in markets[:3]:
    market_id = market.get('id')
    question = market.get('question', 'Unknown')
    condition_id = market.get('condition_id')

    print(f"Market: {question}")
    print(f"  Condition ID: {condition_id}")

    if not condition_id:
        print("  No condition_id, skipping...")
        print()
        continue

    # Get market details to find token IDs
    detail_url = f"https://gamma-api.polymarket.com/markets/{market_id}"
    detail_response = requests.get(detail_url)

    if detail_response.status_code == 200:
        detail = detail_response.json()
        tokens = detail.get('tokens', [])

        if tokens:
            for token in tokens:
                token_id = token.get('token_id')
                outcome = token.get('outcome')
                winner = token.get('winner', False)

                if token_id:
                    print(f"  Token: {outcome}")
                    print(f"    Token ID: {token_id}")

                    # Check if orderbook exists
                    book_url = f"https://clob.polymarket.com/book?token_id={token_id}"
                    book_response = requests.get(book_url)

                    if book_response.status_code == 200:
                        book = book_response.json()
                        bids = book.get('bids', [])
                        asks = book.get('asks', [])

                        if bids or asks:
                            print(f"    ✅ Orderbook exists! ({len(bids)} bids, {len(asks)} asks)")
                            print()
                            print("=" * 70)
                            print("VALID TOKEN FOR TESTING:")
                            print(f"Market: {question}")
                            print(f"Outcome: {outcome}")
                            print(f"Token ID: {token_id}")
                            print("=" * 70)
                            exit(0)
                        else:
                            print(f"    ❌ No liquidity")
                    else:
                        print(f"    ❌ Orderbook not found")
        else:
            print("  No tokens found")
    else:
        print(f"  Failed to get details: {detail_response.status_code}")

    print()

print("No markets with active orderbooks found in the sample")
