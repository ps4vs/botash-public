#!/usr/bin/env python3
"""
Test authentication signature generation
Compare py-clob-client's signature with our C++ implementation
"""

import json
import hmac
import hashlib
import base64
import time
from py_clob_client.client import ClobClient

def generate_signature_python(secret: str, timestamp: str, method: str, path: str, body: str, use_base64: bool = True):
    """Generate HMAC-SHA256 signature matching Polymarket's requirements"""
    if use_base64:
        # Try base64 decoding with padding fix
        # Add padding if needed
        missing_padding = len(secret) % 4
        if missing_padding:
            secret += '=' * (4 - missing_padding)
        secret_bytes = base64.b64decode(secret)
    else:
        # Use secret as-is (UTF-8 encoded)
        secret_bytes = secret.encode('utf-8')

    # Create message: timestamp + method + path + body
    message = timestamp + method + path + body

    # HMAC-SHA256
    signature = hmac.new(
        secret_bytes,
        message.encode('utf-8'),
        hashlib.sha256
    ).hexdigest()

    return signature

def main():
    # Load config
    with open('config/api_keys.json', 'r') as f:
        config = json.load(f)

    api_secret = config['api_secret']
    api_key = config['api_key']
    api_passphrase = config['api_passphrase']
    wallet_address = config['wallet_address']

    print("=== Testing Authentication Signature ===\n")
    print(f"API Key: {api_key}")
    print(f"API Secret: {api_secret[:20]}...")
    print(f"Wallet Address: {wallet_address}\n")

    # Test parameters
    timestamp = str(int(time.time()))
    method = "POST"
    path = "/order"
    body = '{"test":"data"}'

    print(f"Test Parameters:")
    print(f"  Timestamp: {timestamp}")
    print(f"  Method: {method}")
    print(f"  Path: {path}")
    print(f"  Body: {body}\n")

    # Generate signature both ways
    print("Testing signature generation:\n")

    try:
        signature_b64 = generate_signature_python(api_secret, timestamp, method, path, body, use_base64=True)
        print(f"✅ With base64 decoding: {signature_b64}")
    except Exception as e:
        print(f"❌ With base64 decoding: {e}")
        signature_b64 = None

    try:
        signature_plain = generate_signature_python(api_secret, timestamp, method, path, body, use_base64=False)
        print(f"✅ Without base64 (UTF-8): {signature_plain}")
    except Exception as e:
        print(f"❌ Without base64: {e}")
        signature_plain = None

    print("\n=== Instructions for C++ ===")
    print("Try BOTH approaches:")
    print("1. WITH base64: Base64 decode api_secret, then HMAC-SHA256")
    print("2. WITHOUT base64: Use api_secret as UTF-8 bytes, then HMAC-SHA256")

    # Test with actual API
    print("\n=== Testing with Polymarket API ===")
    try:
        from py_clob_client.clob_types import ApiCreds

        # Create client with existing credentials
        creds = ApiCreds(
            api_key=api_key,
            api_secret=api_secret,
            api_passphrase=api_passphrase
        )

        client = ClobClient(
            host=config['clob_endpoint'],
            chain_id=config['chain_id'],
            key=config['private_key'],
            creds=creds
        )

        # Try to get balance (requires authentication)
        print("Calling get_balance_allowance()...")
        balance = client.get_balance_allowance()
        print(f"✅ Success! Balance: {balance}")

    except Exception as e:
        print(f"❌ Failed: {e}")
        import traceback
        traceback.print_exc()

if __name__ == '__main__':
    main()
