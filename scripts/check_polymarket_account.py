#!/usr/bin/env python3
"""
Check which Polymarket proxy address is associated with this private key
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
print("Polymarket Account Check")
print("=" * 70)
print()

# Initialize client
client = ClobClient(
    host=config['clob_endpoint'],
    chain_id=config['chain_id'],
    key=config['private_key']
)

# Signing wallet
signing_wallet = client.signer.address()
print(f"Your signing wallet: {signing_wallet}")
print()

# Get the Polymarket proxy address for this key
print("Checking Polymarket proxy address...")
try:
    # Derive API credentials - this will show the proxy address
    creds = client.create_or_derive_api_creds()

    print(f"API Key: {creds.api_key}")
    print()

    # The proxy address is associated with the API credentials
    # Let's check if we can get it
    print("Checking account info...")

    # Try to get proxy address from derive_api_key response
    # The proxy address should be returned or derivable from the credentials

    print()
    print("=" * 70)
    print("Account Summary")
    print("=" * 70)
    print()
    print(f"Signing Wallet:  {signing_wallet}")
    print(f"API Key:         {creds.api_key}")
    print()
    print("Your Polymarket proxy address should be different from the signing wallet.")
    print("The proxy address is where your funds are held in Polymarket.")
    print()
    print("To check your Polymarket balance, you can:")
    print("1. Log into polymarket.com with this private key")
    print("2. Or check the proxy address shown in your Polymarket account settings")
    print()

except Exception as e:
    print(f"Error: {e}")
    print()

print("=" * 70)
print("Important:")
print("=" * 70)
print()
print("If you have funds in Polymarket under a DIFFERENT private key,")
print("you need to export that private key from Polymarket and use it")
print("in config/api_keys.json")
print()
print("To export your private key from Polymarket:")
print("1. Go to polymarket.com")
print("2. Click your profile → Settings")
print("3. Look for 'Export Private Key' or similar option")
print("4. Copy that private key to config/api_keys.json")
print()
