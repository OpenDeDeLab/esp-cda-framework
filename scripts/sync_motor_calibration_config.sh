#!/usr/bin/env bash

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="${1:-$(cd "${SCRIPT_DIR}/.." && pwd)}"

has_motor_calibration_keys() {
    local defaults_file="$1"
    grep -qE '^CONFIG_HAL_ESP32_MOTOR[1-4]_(DIRECTION_INVERT|ENCODER_SIGN_INVERT)(=| is not set)' "${defaults_file}" 2>/dev/null
}

replace_or_append_key() {
    local config_file="$1"
    local expected_line="$2"
    local key="$3"
    local tmp_file

    tmp_file="$(mktemp)"
    awk -v expected="${expected_line}" -v key="${key}" '
        BEGIN { replaced = 0 }
        $0 ~ "^" key "(=| is not set)" || $0 ~ "^# " key " is not set" {
            if (!replaced) {
                print expected
                replaced = 1
            }
            next
        }
        { print }
        END {
            if (!replaced) {
                print expected
            }
        }
    ' "${config_file}" > "${tmp_file}"
    mv "${tmp_file}" "${config_file}"
}

sync_key() {
    local config_file="$1"
    local defaults_file="$2"
    local key="$3"
    local expected_line

    expected_line="$(grep -E "^${key}(=| is not set)" "${defaults_file}" || true)"
    if [[ -z "${expected_line}" ]]; then
        echo "missing expected key ${key} in ${defaults_file}" >&2
        return 1
    fi
    replace_or_append_key "${config_file}" "${expected_line}" "${key}"
}

sync_pair() {
    local config_file="$1"
    local defaults_file="$2"

    if ! has_motor_calibration_keys "${defaults_file}"; then
        echo "no motor calibration keys declared in ${defaults_file}; nothing to sync"
        return 0
    fi

    if [[ ! -f "${config_file}" ]]; then
        echo "skip missing ${config_file}"
        return 0
    fi

    for motor in 1 2 3 4; do
        sync_key "${config_file}" "${defaults_file}" "CONFIG_HAL_ESP32_MOTOR${motor}_DIRECTION_INVERT"
        sync_key "${config_file}" "${defaults_file}" "CONFIG_HAL_ESP32_MOTOR${motor}_ENCODER_SIGN_INVERT"
    done
    echo "synced ${config_file}"
}

sync_pair "${ROOT_DIR}/sdkconfig" "${ROOT_DIR}/sdkconfig.defaults"

for defaults_file in "${ROOT_DIR}"/tests/*/sdkconfig.defaults; do
    if [[ ! -f "${defaults_file}" ]]; then
        continue
    fi

    test_dir="$(dirname "${defaults_file}")"
    sync_pair "${test_dir}/sdkconfig" "${defaults_file}"
done
