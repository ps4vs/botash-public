#!/usr/bin/env python3
"""
Sign Polymarket orders using EIP-712
Called from C++ to generate order signatures

Usage:
    python3 sign_order.py <order_json>

Returns JSON:
    {
        "signature": "0x...",
        "order_hash": "0x..."
    }
"""

import json
import sys
import os
from py_clob_client.client import ClobClient
from py_clob_client.clob_types import OrderArgs, OrderType
from py_clob_client.order_builder.constants import BUY, SELL

def load_config():
    """Load API configuration"""
    config_path = os.path.join(os.path.dirname(__file__), '..', 'config', 'api_keys.json')
    with open(config_path, 'r') as f:
        return json.load(f)

def sign_order(order_params):
    """
    Sign an order using py-clob-client

    Args:
        order_params: dict with keys:
            - token_id: str
            - side: "BUY" or "SELL"
            - price: float
            - size: float
            - nonce: int (optional)
            - expiration: int (optional, unix timestamp)

    Returns:
        dict with signature and order_hash
    """
    config = load_config()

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

    # Parse order parameters
    token_id = order_params['token_id']
    side = BUY if order_params['side'] == 'BUY' else SELL
    price = float(order_params['price'])
    size = float(order_params['size'])

    # Optional parameters
    nonce = order_params.get('nonce')
    expiration = order_params.get('expiration')
    salt = order_params.get('salt')  # Fixed salt for testing

    # Create order args - only include nonce/expiration/salt if explicitly provided
    kwargs = {
        'token_id': token_id,
        'price': price,
        'size': size,
        'side': side
    }

    if nonce is not None:
        kwargs['nonce'] = nonce
    if expiration is not None:
        kwargs['expiration'] = expiration
    if salt is not None:
        kwargs['salt'] = int(salt)  # Convert to int if provided

    order_args = OrderArgs(**kwargs)

    # Create and sign order
    signed_order = client.create_order(order_args)

    # Get the order dict
    order_dict = signed_order.dict()

    # Compute order hash from the order struct
    order_hash = '0x' + signed_order.order.hash_struct().hex()

    # Add order_hash to the result
    order_dict['order_hash'] = order_hash

    return order_dict

def main():
    try:
        # Read order parameters from command line
        if len(sys.argv) != 2:
            print(json.dumps({
                'error': 'Usage: sign_order.py <order_json>'
            }))
            sys.exit(1)

        order_json = sys.argv[1]
        order_params = json.loads(order_json)

        # Sign order
        result = sign_order(order_params)

        # Output result as JSON
        print(json.dumps(result))

    except Exception as e:
        # Print full traceback to stderr for debugging
        import traceback
        traceback.print_exc()

        # Return error as JSON
        print(json.dumps({
            'error': str(e),
            'type': type(e).__name__
        }))
        sys.exit(1)

if __name__ == '__main__':
    main()
