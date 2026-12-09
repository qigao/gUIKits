#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
exec slate build --targets ned ned_embed "$@"
