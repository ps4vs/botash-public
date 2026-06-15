#!/usr/bin/env python3
"""
Approve Polymarket contract to spend USDC
"""

import json
import os
from web3 import Web3

def load_config():
    config_path = os.path.join(os.path.dirname(__file__), '..', 'config', 'api_keys.json')
    with open(config_path, 'r') as f:
        return json.load(f)

config = load_config()

print("=" * 70)
print("Approve USDC for Polymarket Trading")
print("=" * 70)
print()

# Connect to Polygon
polygon_rpc = "https://polygon-rpc.com"
w3 = Web3(Web3.HTTPProvider(polygon_rpc))

# Setup account
from eth_account import Account
account = Account.from_key(config['private_key'])

print(f"Wallet: {account.address}")
print()

# USDC contract on Polygon
usdc_address = "0x2791Bca1f2de4661ED88A30C99A7a9449Aa84174"

# Polymarket CTF Exchange contract (the one that needs approval)
polymarket_exchange = "0x4bFb41d5B3570DeFd03C39a9A4D8dE6Bd8B8982E"

# ERC20 approve ABI
approve_abi = [{
    "constant": False,
    "inputs": [
        {"name": "_spender", "type": "address"},
        {"name": "_value", "type": "uint256"}
    ],
    "name": "approve",
    "outputs": [{"name": "", "type": "bool"}],
    "type": "function"
}]

usdc_contract = w3.eth.contract(
    address=Web3.to_checksum_address(usdc_address),
    abi=approve_abi
)

# Approve unlimited amount (max uint256)
max_approval = 2**256 - 1

print("Approving Polymarket Exchange to spend USDC...")
print(f"  USDC Contract: {usdc_address}")
print(f"  Exchange Contract: {polymarket_exchange}")
print(f"  Amount: Unlimited")
print()

try:
    # Build transaction
    nonce = w3.eth.get_transaction_count(account.address)

    txn = usdc_contract.functions.approve(
        Web3.to_checksum_address(polymarket_exchange),
        max_approval
    ).build_transaction({
        'from': account.address,
        'nonce': nonce,
        'gas': 100000,
        'gasPrice': w3.eth.gas_price
    })

    # Sign transaction
    signed_txn = account.sign_transaction(txn)

    # Send transaction
    tx_hash = w3.eth.send_raw_transaction(signed_txn.raw_transaction)

    print("✅ Approval transaction sent!")
    print(f"   Transaction hash: {tx_hash.hex()}")
    print(f"   Check status: https://polygonscan.com/tx/{tx_hash.hex()}")
    print()
    print("Waiting for confirmation (~30 seconds)...")
    print()

    # Wait for receipt
    receipt = w3.eth.wait_for_transaction_receipt(tx_hash, timeout=120)

    if receipt['status'] == 1:
        print("=" * 70)
        print("🎉 APPROVAL SUCCESSFUL!")
        print("=" * 70)
        print()
        print("Your C++ bot is now ready to trade!")
        print()
        print("Place your first order:")
        print("  ./build/test_order_api 41714828163594932523685164776031962879341560287826777241850122801975469988499 0.50 5.0")
        print()
    else:
        print("❌ Transaction failed")
        print(f"   Receipt: {receipt}")

except Exception as e:
    print(f"❌ Error: {e}")
    print()

    error_str = str(e).lower()
    if "insufficient funds" in error_str or "gas" in error_str:
        print("Not enough MATIC/POL for gas fees")
        print("You may need to add more MATIC to your wallet")
    else:
        print("Check that you have:")
        print("  • USDC in your wallet")
        print("  • MATIC/POL for gas")
        print("  • Connected to Polygon network")

print()
