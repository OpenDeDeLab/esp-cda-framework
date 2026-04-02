#!/usr/bin/env bash

set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"

fail() {
    echo "FAIL: $*" >&2
    exit 1
}

setup_fixture() {
    local fixture_dir="$1"

    mkdir -p "${fixture_dir}/scripts" "${fixture_dir}/bin"

    cp "${ROOT_DIR}/scripts/idf.sh" "${fixture_dir}/scripts/"
    cp "${ROOT_DIR}/scripts/with-idf.sh" "${fixture_dir}/scripts/"
    cp "${ROOT_DIR}/scripts/sync_motor_calibration_config.sh" "${fixture_dir}/scripts/"
    cp "${ROOT_DIR}/scripts/check_motor_calibration_sync.sh" "${fixture_dir}/scripts/"
    chmod +x "${fixture_dir}"/scripts/*.sh

    cat > "${fixture_dir}/sdkconfig.defaults" <<'EOF'
# Generic template defaults without project-specific motor calibration keys
CONFIG_PARTITION_TABLE_CUSTOM=y
EOF

    cat > "${fixture_dir}/sdkconfig" <<'EOF'
# Simulated generated config for a generic template project
CONFIG_PARTITION_TABLE_CUSTOM=y
EOF

    cat > "${fixture_dir}/bin/idf.py" <<'EOF'
#!/usr/bin/env bash
printf 'stub idf.py args:%s\n' "$*"
EOF
    chmod +x "${fixture_dir}/bin/idf.py"

    cat > "${fixture_dir}/export.sh" <<EOF
export PATH="${fixture_dir}/bin:\$PATH"
EOF

    mkdir -p "${fixture_dir}/home/esp/esp-idf"
    cp "${fixture_dir}/export.sh" "${fixture_dir}/home/esp/esp-idf/export.sh"
}

test_idf_wrapper_is_generic() {
    local fixture_dir
    fixture_dir="$(mktemp -d)"
    trap 'rm -rf "${fixture_dir}"' RETURN

    setup_fixture "${fixture_dir}"

    local output
    output="$(
        cd "${fixture_dir}" &&
        IDF_EXPORT_SH="${fixture_dir}/export.sh" ./scripts/idf.sh --version 2>&1
    )"

    [[ "${output}" == *"stub idf.py args:--version"* ]] ||
        fail "idf.sh did not pass through to idf.py in a generic template fixture"
}

test_motor_sync_script_is_safe_when_keys_are_absent() {
    local fixture_dir
    fixture_dir="$(mktemp -d)"
    trap 'rm -rf "${fixture_dir}"' RETURN

    setup_fixture "${fixture_dir}"

    local output
    output="$(
        cd "${fixture_dir}" &&
        ./scripts/sync_motor_calibration_config.sh "${fixture_dir}" 2>&1
    )"

    [[ "${output}" == *"no motor calibration keys declared"* ]] ||
        fail "sync_motor_calibration_config.sh should explain that it skipped generic template configs"
}

test_motor_check_script_is_safe_when_keys_are_absent() {
    local fixture_dir
    fixture_dir="$(mktemp -d)"
    trap 'rm -rf "${fixture_dir}"' RETURN

    setup_fixture "${fixture_dir}"

    local output
    output="$(
        cd "${fixture_dir}" &&
        ./scripts/check_motor_calibration_sync.sh "${fixture_dir}" 2>&1
    )"

    [[ "${output}" == *"no motor calibration keys declared"* ]] ||
        fail "check_motor_calibration_sync.sh should explain that it skipped generic template configs"
}

test_with_idf_discovers_common_export_path() {
    local fixture_dir
    fixture_dir="$(mktemp -d)"
    trap 'rm -rf "${fixture_dir}"' RETURN

    setup_fixture "${fixture_dir}"

    local output
    output="$(
        cd "${fixture_dir}" &&
        HOME="${fixture_dir}/home" ./scripts/with-idf.sh idf.py --version 2>&1
    )"

    [[ "${output}" == *"stub idf.py args:--version"* ]] ||
        fail "with-idf.sh did not discover the standard \$HOME/esp/esp-idf/export.sh layout"
}

test_idf_wrapper_is_generic
test_motor_sync_script_is_safe_when_keys_are_absent
test_motor_check_script_is_safe_when_keys_are_absent
test_with_idf_discovers_common_export_path

echo "script wrapper tests passed"
