#!/usr/bin/env bash
set -euo pipefail
project="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
port="${DIPPER_PROJECT_ROOT:-$project/source/dipper-xnu}"
cd "$port"
python3 tools/prepare/prepare.py --prepare
