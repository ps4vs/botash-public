#!/usr/bin/env python3
"""
Check the exact order format py-clob-client sends
"""

import json
from py_clob_client.client import ClobClient
from py_clob_client.clob_types import OrderArgs

# Load config
with open('config/api_keys.json', 'r') as f:
    config = json.load(f)

# Create client
client = ClobClient(
    host=config['clob_endpoint'],
    chain_id=config['chain_id'],
    key=config['private_key']
)

# Sign an order
token_id = "17595132723881189826434040214971876074343404823923122389803776539118755162985"
order_args = OrderArgs(
    token_id=token_id,
    price=0.5,
    size=1.0,
    side="BUY",
)

signed_order = client.create_order(order_args)

# Show the signed order structure
print("=== Signed Order Structure ===\n")
order_dict = signed_order.dict()
print(json.dumps(order_dict, indent=2))
print()

# Show what gets sent to the API
print("=== Order Request Body (what C++ should send) ===\n")

# The request body format
request_body = {
    "order": order_dict,
    "orderType": "GTC"
}
print(json.dumps(request_body, indent=2))
