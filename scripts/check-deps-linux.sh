#!/usr/bin/env bash
# Lightweight drift check for the canonical Linux dependency list.
#
# Ensures README.md, docs/developer/building.md, and the GitHub workflows point
# at scripts/install-deps-linux.sh instead of duplicating apt package lists, and
# that scripts/preflight.sh derives its package hints from the same script.
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$root"

fail=0

require_contains() {
    local file="$1" needle="$2" description="$3"
    if [[ ! -f "$file" ]]; then
        echo "error: missing file: $file ($description)" >&2
        fail=1
        return
    fi
    if ! grep -Fq -- "$needle" "$file"; then
        echo "error: $file must reference '$needle' ($description)" >&2
        fail=1
    fi
}

require_absent_pattern() {
    local file="$1" pattern="$2" description="$3"
    if [[ ! -f "$file" ]]; then
        return
    fi
    if grep -Eq -- "$pattern" "$file"; then
        echo "error: $file contains a hard-coded dependency list ($description):" >&2
        grep -En -- "$pattern" "$file" >&2 || true
        fail=1
    fi
}

# The package list lives in scripts/install-deps-linux.sh only.
install_script="scripts/install-deps-linux.sh"
if [[ ! -x "$install_script" ]]; then
    echo "error: $install_script must exist and be executable" >&2
    fail=1
fi

require_contains README.md "$install_script" "Linux dependency installation"
require_contains docs/developer/building.md "$install_script" "Linux dependency installation"
require_contains .github/workflows/ci.yml "$install_script" "CI Linux dependency installation"
require_contains .github/workflows/release.yml "$install_script" "release Linux dependency installation"

# Mirrors of the apt package names outside the canonical script drift silently;
# reject them in docs and workflows.
apt_package_pattern='libspdlog-dev|libtomlplusplus-dev|nlohmann-json3-dev|libsimdjson-dev|libngspice0-dev|qt6-base-dev|qt6-svg-dev|libcurl4-openssl-dev'
require_absent_pattern README.md "$apt_package_pattern" "use scripts/install-deps-linux.sh"
require_absent_pattern docs/developer/building.md "$apt_package_pattern" "use scripts/install-deps-linux.sh"
require_absent_pattern .github/workflows/ci.yml 'apt-get (install|update)' "let scripts/install-deps-linux.sh run apt-get"
require_absent_pattern .github/workflows/release.yml 'apt-get (install|update)' "let scripts/install-deps-linux.sh run apt-get"

# preflight.sh stays in sync by asking the canonical script for package hints.
require_contains scripts/preflight.sh "$install_script" "shared dependency list"
require_contains scripts/preflight.sh "--package-for" "package hints derived from install-deps-linux.sh"

if [[ "$fail" -ne 0 ]]; then
    echo "dependency list drift check: FAILED" >&2
    exit 1
fi
echo "dependency list drift check: OK"
