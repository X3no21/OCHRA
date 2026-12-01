#!/bin/bash
# Generates the Verifier's TLS key and self-signed certificate. The certificate is loaded into the
# Prover firmware at build time; the private key stays on the Verifier's host. Both are gitignored.
#
# Usage: ./generate_verifier_cert.sh [common-name]   (default: ohcra-verifier, see Kconfig.projbuild)
set -euo pipefail

CERTS_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
COMMON_NAME="${1:-ohcra-verifier}"
KEY="$CERTS_DIR/verifier_key.pem"
CERT="$CERTS_DIR/verifier_cert.pem"

if [ -f "$KEY" ] && [ -f "$CERT" ]; then
    echo "The Verifier key and certificate already exist in $CERTS_DIR"
    exit 0
fi

umask 077
openssl req -x509 -newkey ec -pkeyopt ec_paramgen_curve:prime256v1 -nodes \
    -keyout "$KEY" -out "$CERT" -days 3650 \
    -subj "/CN=$COMMON_NAME" -addext "subjectAltName=DNS:$COMMON_NAME" 2> /dev/null
chmod 644 "$CERT"

echo "Generated $CERT (CN=$COMMON_NAME) and $KEY"
