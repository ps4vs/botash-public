#!/usr/bin/env python3
"""
Test submitting an actual order via py-clob-client
This will show us the exact request format and any errors
"""

import json
import os
from py_clob_client.client import ClobClient
from py_clob_client.clob_types import OrderArgs
from py_clob_client.order_builder.constants import BUY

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

# Derive API credentials
print("Deriving API credentials...")
creds = client.create_or_derive_api_creds()
print(f"API Key: {creds.api_key}")
print()

# Set API credentials on the client
print("Setting API credentials on client...")
client.set_api_creds(creds)
print()

# Create and sign order
token_id = "17595132723881189826434040214971876074343404823923122389803776539118755162985"
price = 0.50
size = 1.0

print("Creating order...")
order_args = OrderArgs(
    token_id=token_id,
    price=price,
    size=size,
    side=BUY
)

signed_order = client.create_order(order_args)
print(f"Order signed:")
print(json.dumps(signed_order.dict(), indent=2))
print()

# Try to submit the order
print("Submitting order to Polymarket...")
try:
    result = client.post_order(signed_order, "GTC")
    print("✅ Order submitted successfully!")
    print(json.dumps(result, indent=2))
except Exception as e:
    print(f"❌ Order submission failed: {e}")
    print(f"Error type: {type(e).__name__}")

    # Try to get more details from the exception
    if hasattr(e, 'response'):
        print(f"Response status: {e.response.status_code}")
        print(f"Response body: {e.response.text}")
