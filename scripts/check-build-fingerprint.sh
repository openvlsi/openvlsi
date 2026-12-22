#!/usr/bin/env bash
# Regression check for the build fingerprint in xmake.lua.
#
# Exercises the real project description with a fractional source mtime (as
# returned by xmake 3.1.3+'s os.mtime), then verifies that:
#   * xmake loads/configure the project without an OPENVLSI_BUILD_TIME override,
#   * the computed OPENVLSI_BUILD_TIME is a UTC ISO-8601 timestamp matching the
#     newest first-party source second, and
#   * two consecutive no-op `xmake f` runs keep the same fingerprint.
#
# Usage: scripts/check-build-fingerprint.sh
# Set XMAKE to point at a specific xmake binary.
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$root"

xmake_bin="${XMAKE:-xmake}"
if ! command -v "$xmake_bin" >/dev/null 2>&1; then
    echo "error: xmake not found on PATH (set XMAKE to override)" >&2
    exit 127
fi

# The check runs headless and must not inherit an explicit override.
unset OPENVLSI_BUILD_TIME
export OPENVLSI_ENABLE_OPENROAD=0
export OPENVLSI_BUILD_GUI=0
export OPENVLSI_BUILD_PYTHON=0

# Save xmake.lua's original timestamp and restore it on exit so local runs do
# not leave the checkout modified.
stamp="$(mktemp)"
restore_stamp() {
    touch -r "$stamp" xmake.lua 2>/dev/null || true
    rm -f "$stamp"
}
trap restore_stamp EXIT
touch -r xmake.lua "$stamp"

now="$(date +%s)"
expected=""
if expected="$(date -u -d "@${now}" +%Y-%m-%dT%H:%M:%SZ 2>/dev/null)"; then
    :
else
    expected="$(date -u -r "${now}" +%Y-%m-%dT%H:%M:%SZ)"
fi

# Give xmake.lua a fractional mtime in the current second. xmake 3.1.2's
# os.mtime returns whole seconds; xmake 3.1.3+ returns mtime + nsec/1e9, which
# Lua's os.date rejects unless xmake.lua truncates it.
if ! touch -m -d "@${now}.750000000" xmake.lua 2>/dev/null; then
    if command -v python3 >/dev/null 2>&1; then
        python3 - "${now}" <<'PY'
import os
import sys

seconds = int(sys.argv[1])
stamp = seconds * 1_000_000_000 + 750_000_000
os.utime("xmake.lua", ns=(stamp, stamp))
PY
    else
        echo "error: cannot set a fractional mtime on xmake.lua (need GNU touch or python3)" >&2
        exit 1
    fi
fi

read_fingerprint() {
    local output fingerprint
    if ! output="$("$xmake_bin" build-fingerprint 2>&1)"; then
        echo "error: xmake build-fingerprint failed:" >&2
        printf '%s\n' "$output" >&2
        return 1
    fi
    fingerprint="$(printf '%s\n' "$output" | sed -n 's/^OPENVLSI_BUILD_TIME=//p' | tail -n 1)"
    if [[ -z "$fingerprint" ]]; then
        echo "error: xmake build-fingerprint did not report OPENVLSI_BUILD_TIME:" >&2
        printf '%s\n' "$output" >&2
        return 1
    fi
    printf '%s\n' "$fingerprint"
}

fingerprint_before="$(read_fingerprint)"

configure_first_log=""
if ! configure_first_log="$("$xmake_bin" f -y -m release 2>&1)"; then
    echo "error: first xmake configure failed:" >&2
    printf '%s\n' "$configure_first_log" >&2
    exit 1
fi
fingerprint_after_first="$(read_fingerprint)"

configure_second_log=""
if ! configure_second_log="$("$xmake_bin" f -y -m release 2>&1)"; then
    echo "error: second xmake configure failed:" >&2
    printf '%s\n' "$configure_second_log" >&2
    exit 1
fi
fingerprint_after_second="$(read_fingerprint)"

iso_pattern='^[0-9]{4}-[0-9]{2}-[0-9]{2}T[0-9]{2}:[0-9]{2}:[0-9]{2}Z$'
if ! [[ "$fingerprint_before" =~ $iso_pattern ]]; then
    echo "error: OPENVLSI_BUILD_TIME '$fingerprint_before' is not a UTC ISO-8601 timestamp" >&2
    exit 1
fi
if [[ "$fingerprint_before" != "$expected" ]]; then
    echo "error: OPENVLSI_BUILD_TIME '$fingerprint_before' does not match the fractional xmake.lua mtime second '$expected'" >&2
    exit 1
fi
if ! [[ "$fingerprint_before" == "$fingerprint_after_first" && "$fingerprint_before" == "$fingerprint_after_second" ]]; then
    echo "error: build fingerprint changed across no-op configures: '$fingerprint_before' -> '$fingerprint_after_first' -> '$fingerprint_after_second'" >&2
    exit 1
fi

echo "build fingerprint check: OK ($fingerprint_before, stable across two no-op configures)"
