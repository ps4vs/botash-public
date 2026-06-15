#!/usr/bin/env python3
"""
Intercept and display the exact HTTP request py-clob-client makes
"""

import json
import os
from py_clob_client.client import ClobClient
from py_clob_client.clob_types import OrderArgs
from py_clob_client.order_builder.constants import BUY
import requests
from unittest.mock import patch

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

# Set credentials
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

# Monkey patch requests.post to capture the request
original_post = requests.Session.post

def capture_post(self, url, **kwargs):
    print("=" * 70)
    print("HTTP POST REQUEST")
    print("=" * 70)
    print(f"URL: {url}")
    print()
    print("Headers:")
    for key, value in kwargs.get('headers', {}).items():
        # Truncate long values
        if len(str(value)) > 60:
            print(f"  {key}: {str(value)[:60]}...")
        else:
            print(f"  {key}: {value}")
    print()
    print("Body:")
    body = kwargs.get('json') or kwargs.get('data')
    if isinstance(body, dict):
        print(json.dumps(body, indent=2))
    else:
        print(body)
    print("=" * 70)

    # Call original
    return original_post(self, url, **kwargs)

with patch.object(requests.Session, 'post', capture_post):
    try:
        result = client.post_order(signed_order, "GTC")
        print("✅ Order submitted successfully!")
    except Exception as e:
        print(f"\n❌ Order submission failed: {e}")
