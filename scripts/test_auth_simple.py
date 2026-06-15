#!/usr/bin/env python3
"""
Simple test to understand py-clob-client authentication
"""

import json
import hmac
import hashlib
import base64
import time

def main():
    # Load config
    with open('config/api_keys.json', 'r') as f:
        config = json.load(f)

    api_secret = config['api_secret']

    print("=== Testing Base64 Decoding ===\n")
    print(f"API Secret: {api_secret}")
    print(f"Length: {len(api_secret)}")
    print()

    # Test different base64 decoding approaches
    print("1. Standard base64.b64decode:")
    try:
        decoded = base64.b64decode(api_secret)
        print(f"   ✅ Success! Decoded length: {len(decoded)}")
        print(f"   Hex: {decoded.hex()[:40]}...")
    except Exception as e:
        print(f"   ❌ Failed: {e}")

    print()
    print("2. base64.urlsafe_b64decode:")
    try:
        decoded = base64.urlsafe_b64decode(api_secret)
        print(f"   ✅ Success! Decoded length: {len(decoded)}")
        print(f"   Hex: {decoded.hex()[:40]}...")
    except Exception as e:
        print(f"   ❌ Failed: {e}")

    print()
    print("3. Check actual source code from py-clob-client:")
    from py_clob_client.headers.headers import build_hmac_signature
    import inspect

    print("   Source code:")
    source = inspect.getsource(build_hmac_signature)
    for line in source.split('\n')[0:15]:
        print(f"   {line}")

    print()
    print("=== Testing Signature Generation ===\n")

    # Test parameters
    timestamp = int(time.time())
    method = "POST"
    path = "/order"
    body = '{"test":"data"}'

    print(f"Parameters:")
    print(f"  timestamp: {timestamp}")
    print(f"  method: {method}")
    print(f"  path: {path}")
    print(f"  body: {body}")
    print()

    # Use py-clob-client's actual function
    signature = build_hmac_signature(api_secret, timestamp, method, path, body)
    print(f"Signature from py-clob-client: {signature}")
    print()

    # Show what C++ needs to do
    print("=== Instructions for C++ ===")
    print("1. Decode api_secret using base64 URL-safe decode")
    print("2. Create message: str(timestamp) + method + path + body")
    print("3. HMAC-SHA256(decoded_secret, message)")
    print("4. Base64 URL-safe encode the digest")

if __name__ == '__main__':
    main()
