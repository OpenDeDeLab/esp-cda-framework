#!/usr/bin/env bash

set -euo pipefail

if ! command -v idf.py >/dev/null 2>&1; then
    echo "idf.py not found in PATH"
    exit 1
fi

if ! command -v ruby >/dev/null 2>&1; then
    echo "ruby is required by idf_component_mock (CMock generation)"
    exit 1
fi

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
HOST_POC_DIR="${SCRIPT_DIR}/../tests/host_poc"

pushd "${HOST_POC_DIR}" >/dev/null

idf.py --preview set-target linux >/dev/null || { echo "set-target failed"; exit 1; }
idf.py --preview build || { echo "build failed"; exit 1; }

python3 - <<'PY'
import subprocess
import sys

proc = subprocess.Popen(
    ["./build/host_poc.elf"],
    stdin=subprocess.PIPE,
    stdout=subprocess.PIPE,
    stderr=subprocess.STDOUT,
    text=True,
)

try:
    output, _ = proc.communicate("*\n", timeout=10)
except subprocess.TimeoutExpired:
    proc.kill()
    output, _ = proc.communicate()

print(output, end="")
if "0 Failures" not in output:
    sys.exit(1)
PY

popd >/dev/null

echo "host_poc tests passed"
