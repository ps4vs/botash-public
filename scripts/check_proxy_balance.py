#!/usr/bin/env python3
"""
Check balance in both signing wallet and Polymarket proxy
"""

import json
import os
from py_clob_client.client import ClobClient
from web3 import Web3

def load_config():
    config_path = os.path.join(os.path.dirname(__file__), '..', 'config', 'api_keys.json')
    with open(config_path, 'r') as f:
        return json.load(f)

config = load_config()

print("=" * 70)
print("Balance Check - Signing Wallet vs Polymarket Proxy")
print("=" * 70)
print()

# Initialize client
client = ClobClient(
    host=config['clob_endpoint'],
    chain_id=config['chain_id'],
    key=config['private_key']
)

signing_wallet = client.signer.address()
print(f"Signing Wallet: {signing_wallet}")
print()

# Connect to Polygon
polygon_rpc = "https://polygon-rpc.com"
w3 = Web3(Web3.HTTPProvider(polygon_rpc))

# USDC contract on Polygon
usdc_address = "0x2791Bca1f2de4661ED88A30C99A7a9449Aa84174"
usdc_abi = [
    {
        "constant": True,
        "inputs": [{"name": "_owner", "type": "address"}],
        "name": "balanceOf",
        "outputs": [{"name": "balance", "type": "uint256"}],
        "type": "function"
    },
    {
        "constant": True,
        "inputs": [],
        "name": "decimals",
        "outputs": [{"name": "", "type": "uint8"}],
        "type": "function"
    }
]

usdc_contract = w3.eth.contract(address=Web3.to_checksum_address(usdc_address), abi=usdc_abi)

# Check signing wallet balance
print("Checking USDC balance in signing wallet...")
try:
    balance_wei = usdc_contract.functions.balanceOf(Web3.to_checksum_address(signing_wallet)).call()
    decimals = usdc_contract.functions.decimals().call()
    balance_usdc = balance_wei / (10 ** decimals)
    print(f"  {signing_wallet}")
    print(f"  Balance: ${balance_usdc:.2f} USDC")
    print()
except Exception as e:
    print(f"  Error: {e}")
    print()

# The proxy address you mentioned
proxy_address = "0x7f19a2beda033a3d95f3c6174e94bdc0e862fa09"
print("Checking USDC balance in Polymarket proxy...")
try:
    balance_wei = usdc_contract.functions.balanceOf(Web3.to_checksum_address(proxy_address)).call()
    balance_usdc = balance_wei / (10 ** decimals)
    print(f"  {proxy_address}")
    print(f"  Balance: ${balance_usdc:.2f} USDC")
    print()
except Exception as e:
    print(f"  Error: {e}")
    print()

# Check MATIC balance
print("Checking MATIC balance in signing wallet...")
try:
    matic_balance_wei = w3.eth.get_balance(Web3.to_checksum_address(signing_wallet))
    matic_balance = matic_balance_wei / (10 ** 18)
    print(f"  Balance: {matic_balance:.4f} MATIC")
    print()
except Exception as e:
    print(f"  Error: {e}")
    print()

print("=" * 70)
print("Analysis")
print("=" * 70)
print()
print("Polymarket uses a proxy contract system:")
print()
print("1. You sign orders with your wallet:", signing_wallet)
print("2. Funds are held in a proxy contract:", proxy_address)
print()
print("The proxy contract is controlled by your signing wallet.")
print("When you place orders, they're signed by your wallet but funded from the proxy.")
print()
print("The error 'not enough balance/allowance' likely means:")
print("  - The proxy needs to approve the Polymarket exchange contract")
print("  - Or there's an issue with the proxy setup")
print()
