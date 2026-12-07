#!/usr/bin/env bash
# Local macOS: ./BUILD_MAC.sh arm64 | ./BUILD_MAC.sh x86_64
set -euo pipefail
cd "$(dirname "$0")"
exec bash scripts/build_mac.sh "${1:-$(uname -m)}"
