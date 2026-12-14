#!/usr/bin/env bash
# Append the cloud session's proxy CA to the certificate bundles PlatformIO's
# private Python environment uses. No-op outside a cloud session.
set -euo pipefail
CA=/root/.ccr/ca-bundle.crt
[ -f "$CA" ] || { echo "no cloud proxy CA found; nothing to do"; exit 0; }
found=0
for bundle in "$HOME"/.platformio/penv/lib/python*/site-packages/certifi/cacert.pem; do
  [ -f "$bundle" ] || continue
  found=1
  if grep -q "ccr-proxy-ca" "$bundle"; then
    echo "already trusted: $bundle"
  else
    { echo "# ccr-proxy-ca"; cat "$CA"; } >> "$bundle"
    echo "patched: $bundle"
  fi
done
[ "$found" -eq 1 ] || echo "PlatformIO penv not created yet; run a build once, then re-run this script"
