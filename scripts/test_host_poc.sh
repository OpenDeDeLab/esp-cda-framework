#!/usr/bin/env bash

set -euo pipefail

if ! command -v ruby >/dev/null 2>&1; then
    echo "ruby is required by idf_component_mock (CMock generation)"
    exit 1
fi

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
WITH_IDF="${SCRIPT_DIR}/with-idf.sh"
HOST_POC_DIR="${SCRIPT_DIR}/../tests/host_poc"
HOST_POC_BUILD_DIR="${HOST_POC_BUILD_DIR:-build-linux}"

pushd "${HOST_POC_DIR}" >/dev/null

"${WITH_IDF}" idf.py -B "${HOST_POC_BUILD_DIR}" --preview set-target linux >/dev/null || { echo "set-target failed"; exit 1; }
"${WITH_IDF}" idf.py -B "${HOST_POC_BUILD_DIR}" --preview build || { echo "build failed"; exit 1; }

HOST_POC_BUILD_DIR="${HOST_POC_BUILD_DIR}" python3 - <<'PY'
import os
import subprocess
import sys

build_dir = os.environ["HOST_POC_BUILD_DIR"]
proc = subprocess.Popen(
    [f"./{build_dir}/host_poc.elf"],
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
