#!/usr/bin/env python3
"""
Show the exact request format py-clob-client uses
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

# Derive and set credentials
creds = client.create_or_derive_api_creds()
client.set_api_creds(creds)

# Create order
token_id = "17595132723881189826434040214971876074343404823923122389803776539118755162985"
order_args = OrderArgs(
    token_id=token_id,
    price=0.50,
    size=1.0,
    side=BUY
)

signed_order = client.create_order(order_args)

# Build the request body that would be sent
request_body = {
    "order": signed_order.dict(),
    "owner": creds.api_key,
    "orderType": "GTC",
    "postOnly": False
}

print("=" * 70)
print("REQUEST BODY that py-clob-client sends:")
print("=" * 70)
print(json.dumps(request_body, indent=2))
print()

# Also show it as a single line (how it's actually sent)
print("=" * 70)
print("SINGLE LINE (as sent in HTTP body):")
print("=" * 70)
print(json.dumps(request_body))
print()

# Show order hash
order_hash = '0x' + signed_order.order.hash_struct().hex()
print("=" * 70)
print(f"Order Hash: {order_hash}")
print("=" * 70)
