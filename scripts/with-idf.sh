#!/usr/bin/env bash

set -euo pipefail

IDF_PYTHON_ENV_PATH="${IDF_PYTHON_ENV_PATH:-}"

discover_export_sh() {
    local candidate

    if [ -n "${IDF_EXPORT_SH:-}" ] && [ -f "${IDF_EXPORT_SH}" ]; then
        printf '%s\n' "${IDF_EXPORT_SH}"
        return 0
    fi

    for candidate in \
        "${HOME}/esp/esp-idf/export.sh" \
        "${HOME}"/esp/*/esp-idf/export.sh; do
        if [ -f "${candidate}" ]; then
            printf '%s\n' "${candidate}"
            return 0
        fi
    done

    return 1
}

if [ -z "${IDF_PYTHON_ENV_PATH}" ]; then
    for candidate in "$HOME"/.espressif/python_env/idf5.4_py3*_env; do
        if [ -x "${candidate}/bin/python" ]; then
            IDF_PYTHON_ENV_PATH="${candidate}"
            break
        fi
    done
fi

if [ -n "${IDF_PYTHON_ENV_PATH}" ] && [ -d "${IDF_PYTHON_ENV_PATH}/bin" ]; then
    export IDF_PYTHON_ENV_PATH
    export PATH="${IDF_PYTHON_ENV_PATH}/bin:${PATH}"
fi

IDF_EXPORT_SH="$(discover_export_sh || true)"

if [ -z "${IDF_EXPORT_SH}" ] || [ ! -f "${IDF_EXPORT_SH}" ]; then
    echo "ESP-IDF export.sh not found: ${IDF_EXPORT_SH}" >&2
    exit 1
fi

if [ "$#" -eq 0 ]; then
    echo "usage: $0 <command> [args...]" >&2
    exit 1
fi

# shellcheck disable=SC1090
. "${IDF_EXPORT_SH}" >/dev/null 2>&1

exec "$@"
