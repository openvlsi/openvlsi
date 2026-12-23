#!/usr/bin/env bash
# Canonical Debian/Ubuntu dependency list for OpenVLSI builds and tests.
#
# README.md, docs/developer/building.md, and the GitHub workflows reference or
# invoke this script so the Linux package list lives in one place.
#
# Usage:
#   scripts/install-deps-linux.sh               install build packages + test tools
#   scripts/install-deps-linux.sh --build-only  install build packages only
#   scripts/install-deps-linux.sh --print       print all packages (one line)
#   scripts/install-deps-linux.sh --print-build print build packages (one line)
#   scripts/install-deps-linux.sh --print-test  print test tool packages (one line)
#   scripts/install-deps-linux.sh --package-for <pkg-config-module>
#                                               print the package providing a
#                                               pkg-config module (used by
#                                               scripts/preflight.sh for hints)
set -euo pipefail

# Packages needed to configure and build openvlsilib and its interfaces.
build_packages=(
    build-essential
    cmake
    ninja-build
    pkg-config
    git
    qt6-base-dev
    qt6-svg-dev
    qt6-websockets-dev
    libngspice0-dev
    libtomlplusplus-dev
    libspdlog-dev
    nlohmann-json3-dev
    libsimdjson-dev
    libssl-dev
    zlib1g-dev
    libcurl4-openssl-dev
)

# Optional executable test tools needed to run the full C++/Python test suites.
test_tool_packages=(
    ngspice
    iverilog
)

usage() {
    cat <<'EOF'
Usage: scripts/install-deps-linux.sh [options]

Installs the canonical Debian/Ubuntu build dependencies with apt-get. Run as
root or with sudo available (the script prefixes apt-get with sudo when needed).

Options:
  --build-only              Install build packages without the ngspice/iverilog
                            test tools.
  --print                   Print all packages on one line.
  --print-build             Print build packages on one line.
  --print-test              Print test tool packages on one line.
  --package-for <module>    Print the package that provides a pkg-config module.
  -h, --help                Show this help.

For macOS and Windows see docs/developer/building.md.
EOF
}

package_for() {
    case "$1" in
        toml++|tomlplusplus)
            printf '%s\n' "libtomlplusplus-dev"
            ;;
        spdlog)
            printf '%s\n' "libspdlog-dev"
            ;;
        nlohmann_json)
            printf '%s\n' "nlohmann-json3-dev"
            ;;
        simdjson)
            printf '%s\n' "libsimdjson-dev"
            ;;
        openssl)
            printf '%s\n' "libssl-dev"
            ;;
        zlib)
            printf '%s\n' "zlib1g-dev"
            ;;
        libcurl|curl)
            printf '%s\n' "libcurl4-openssl-dev"
            ;;
        ngspice|libngspice)
            printf '%s\n' "libngspice0-dev"
            ;;
        Qt6Widgets|Qt6Gui|Qt6Core)
            printf '%s\n' "qt6-base-dev"
            ;;
        Qt6Svg|Qt6SvgWidgets)
            printf '%s\n' "qt6-svg-dev"
            ;;
        Qt6WebSockets)
            printf '%s\n' "qt6-websockets-dev"
            ;;
        *)
            return 1
            ;;
    esac
}

build_only=0
while [[ $# -gt 0 ]]; do
    case "$1" in
        --build-only)
            build_only=1
            shift
            ;;
        --print)
            printf '%s\n' "${build_packages[*]} ${test_tool_packages[*]}"
            exit 0
            ;;
        --print-build)
            printf '%s\n' "${build_packages[*]}"
            exit 0
            ;;
        --print-test)
            printf '%s\n' "${test_tool_packages[*]}"
            exit 0
            ;;
        --package-for)
            if [[ $# -lt 2 ]]; then
                echo "error: --package-for requires a pkg-config module name" >&2
                exit 2
            fi
            if package_for "$2"; then
                exit 0
            fi
            exit 1
            ;;
        -h|--help)
            usage
            exit 0
            ;;
        *)
            echo "error: unknown option: $1" >&2
            usage >&2
            exit 2
            ;;
    esac
done

if ! command -v apt-get >/dev/null 2>&1; then
    echo "error: apt-get not found; this script installs Debian/Ubuntu packages." >&2
    echo "See docs/developer/building.md for macOS and Windows dependencies." >&2
    exit 1
fi

packages=("${build_packages[@]}")
if [[ "$build_only" -eq 0 ]]; then
    packages+=("${test_tool_packages[@]}")
fi

apt_runner=()
if [[ "${EUID:-$(id -u)}" -ne 0 ]]; then
    apt_runner=(sudo)
fi

"${apt_runner[@]}" apt-get update
"${apt_runner[@]}" apt-get install -y --no-install-recommends "${packages[@]}"
