#!/usr/bin/env python3
"""
Test different OrderArgs configurations to understand what works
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

token_id = "17595132723881189826434040214971876074343404823923122389803776539118755162985"
price = 0.50
size = 1.0

print("Testing different OrderArgs configurations:")
print()

# Test 1: No nonce/expiration (default parameters)
print("Test 1: No nonce/expiration parameters")
try:
    order_args = OrderArgs(
        token_id=token_id,
        price=price,
        size=size,
        side=BUY
    )
    signed_order = client.create_order(order_args)
    print("  ✅ SUCCESS!")
    print(f"  Nonce: {signed_order.nonce}")
    print(f"  Expiration: {signed_order.expiration}")
except Exception as e:
    print(f"  ❌ FAILED: {e}")

print()

# Test 2: Explicit None
print("Test 2: nonce=None, expiration=None")
try:
    order_args = OrderArgs(
        token_id=token_id,
        price=price,
        size=size,
        side=BUY,
        nonce=None,
        expiration=None
    )
    signed_order = client.create_order(order_args)
    print("  ✅ SUCCESS!")
    print(f"  Nonce: {signed_order.nonce}")
    print(f"  Expiration: {signed_order.expiration}")
except Exception as e:
    print(f"  ❌ FAILED: {e}")

print()

# Test 3: Explicit 0
print("Test 3: nonce=0, expiration=0")
try:
    order_args = OrderArgs(
        token_id=token_id,
        price=price,
        size=size,
        side=BUY,
        nonce=0,
        expiration=0
    )
    signed_order = client.create_order(order_args)
    print("  ✅ SUCCESS!")
    print(f"  Nonce: {signed_order.nonce}")
    print(f"  Expiration: {signed_order.expiration}")
except Exception as e:
    print(f"  ❌ FAILED: {e}")
