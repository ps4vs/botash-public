#!/bin/bash
# Test Polymarket order API with curl

# Load config
API_KEY=$(jq -r '.api_key' config/api_keys.json)
API_SECRET=$(jq -r '.api_secret' config/api_keys.json)
API_PASSPHRASE=$(jq -r '.api_passphrase' config/api_keys.json)
WALLET_ADDRESS=$(jq -r '.wallet_address' config/api_keys.json)

# Generate timestamp
TIMESTAMP=$(date +%s)

# Create a signed order using Python
echo "Signing order..."
ORDER_JSON=$(python3 scripts/sign_order.py '{"price":0.5,"side":"BUY","size":1.0,"token_id":"17595132723881189826434040214971876074343404823923122389803776539118755162985"}')

# Extract signature from signed order
SIGNATURE=$(echo "$ORDER_JSON" | jq -r '.signature')

echo "Order signed: $SIGNATURE"
echo

# Build request body
REQUEST_BODY=$(cat <<EOF
{
  "order": $ORDER_JSON,
  "owner": "$API_KEY",
  "orderType": "GTC",
  "postOnly": false
}
EOF
)

echo "Request body:"
echo "$REQUEST_BODY" | jq .
echo

# Create message to sign for authentication
METHOD="POST"
PATH="/order"
MESSAGE="${TIMESTAMP}${METHOD}${PATH}${REQUEST_BODY}"

# Decode API secret (base64 URL-safe) and sign with HMAC-SHA256
# Then encode result as base64 URL-safe
POLY_SIGNATURE=$(python3 -c "
import base64
import hmac
import hashlib

# Decode secret
secret_b64 = '$API_SECRET'
secret_b64 = secret_b64.replace('-', '+').replace('_', '/')
while len(secret_b64) % 4 != 0:
    secret_b64 += '='
secret = base64.b64decode(secret_b64)

# Create HMAC
message = '$MESSAGE'.encode('utf-8')
signature = hmac.new(secret, message, hashlib.sha256).digest()

# Encode as base64 URL-safe
sig_b64 = base64.b64encode(signature).decode('utf-8')
sig_b64 = sig_b64.replace('+', '-').replace('/', '_')
print(sig_b64)
")

echo "Authentication:"
echo "  poly_address: $WALLET_ADDRESS"
echo "  poly_signature: ${POLY_SIGNATURE:0:20}..."
echo "  poly_timestamp: $TIMESTAMP"
echo "  poly_api_key: $API_KEY"
echo

# Make request
echo "Sending request to Polymarket..."
curl -X POST "https://clob.polymarket.com/order" \
  -H "Content-Type: application/json" \
  -H "accept: */*" \
  -H "user-agent: py_clob_client" \
  -H "poly_address: $WALLET_ADDRESS" \
  -H "poly_signature: $POLY_SIGNATURE" \
  -H "poly_timestamp: $TIMESTAMP" \
  -H "poly_api_key: $API_KEY" \
  -H "poly_passphrase: $API_PASSPHRASE" \
  -d "$REQUEST_BODY" \
  -v
