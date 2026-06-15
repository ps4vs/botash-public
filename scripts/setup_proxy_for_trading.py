#!/usr/bin/env python3
"""
Setup Polymarket proxy for API trading
"""

import json
import os
from py_clob_client.client import ClobClient
from py_clob_client.clob_types import BalanceAllowanceParams, AssetType

def load_config():
    config_path = os.path.join(os.path.dirname(__file__), '..', 'config', 'api_keys.json')
    with open(config_path, 'r') as f:
        return json.load(f)

config = load_config()

print("=" * 70)
print("Setup Polymarket Proxy for C++ Trading")
print("=" * 70)
print()

# Initialize client
client_kwargs = {
    'host': config['clob_endpoint'],
    'chain_id': config['chain_id'],
    'key': config['private_key']
}

# Add optional funder and signature_type if present
if 'funder' in config and config['funder']:
    client_kwargs['funder'] = config['funder']
if 'signature_type' in config and config['signature_type']:
    client_kwargs['signature_type'] = config['signature_type']

client = ClobClient(**client_kwargs)

print(f"Wallet: {client.signer.address()}")
print(f"Proxy:  0x7f19a2beda033a3d95f3c6174e94bdc0e862fa09")
print(f"Funds:  $11.74 USDC in proxy")
print()

print("Setting up API credentials...")
creds = client.create_or_derive_api_creds()
client.set_api_creds(creds)
print(f"API Key: {creds.api_key}")
print()

print("Setting up proxy for trading...")
print()

try:
    # This should set up the allowances for the proxy
    print("Step 1: Updating balance allowance...")
    # Pass params with asset_type and signature_type
    params = BalanceAllowanceParams(
        asset_type=AssetType.COLLATERAL,  # USDC collateral
        signature_type=config.get('signature_type', -1)
    )
    client.update_balance_allowance(params)
    print("✅ Balance allowance updated")
    print()

except Exception as e:
    import traceback
    error_str = str(e).lower()

    if "insufficient funds" in error_str or "gas" in error_str:
        print("❌ Error: Not enough MATIC for gas")
        print()
        print("You need MATIC in your SIGNING wallet to approve the proxy:")
        print(f"  Send ~0.1 MATIC to: {client.signer.address()}")
        print(f"  Network: Polygon")
        print()
        print("Why: Even though your USDC is in the proxy, gas fees are paid")
        print("     by the signing wallet when setting up allowances.")
        print()
        print("After adding MATIC, run this script again.")
        exit(1)

    else:
        print(f"❌ Error: {e}")
        print()
        print("Full traceback:")
        traceback.print_exc()
        print()
        exit(1)

print("=" * 70)
print("✅ Setup Complete!")
print("=" * 70)
print()
print("Your proxy is now configured for trading!")
print()
print("Test your C++ order:")
print(f"  ./build/test_order_api 41714828163594932523685164776031962879341560287826777241850122801975469988499 0.50 5.0")
print()
print("This will place:")
print("  • Market: Will Justin Sun meet with Elon Musk in 2026")
print("  • Outcome: YES")
print("  • Price: $0.50")
print("  • Size: 5 shares ($2.50)")
print()
