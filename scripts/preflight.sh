#!/usr/bin/env bash
# Build-time configure preflight for OpenVLSI.
#
# Checks the toolchain and dependencies that xmake.lua resolves before
# `xmake f` / `xmake build`, and prints install hints for anything missing.
# The script is read-only: it probes commands, pkg-config metadata, and
# directories without changing the system.
#
# Runtime tools (ngspice/iverilog/yosys/klayout and the openvlsi-openroad
# executable) are reported by `openvlsi-cli doctor`; this script only checks
# build-time inputs.
#
# Usage:
#   scripts/preflight.sh [--strict]
#
# Options:
#   --strict   Exit non-zero when a dependency required by the selected
#              configuration is missing (default: report and exit 0).
#   -h, --help Show this help.
#
# Environment (mirrors xmake.lua):
#   OPENVLSI_ENABLE_OPENROAD   Build the OpenROAD helper (default: on for Linux,
#                              off elsewhere). Needs bazelisk or bazel.
#   OPENVLSI_BUILD_GUI         Build the Qt 6 GUI (default: on). Needs Qt6
#                              Widgets/Svg/SvgWidgets via pkg-config or
#                              OPENVLSI_QT_PREFIX frameworks.
#   OPENVLSI_BUILD_PYTHON      Build Python bindings (default: auto-enabled
#                              when Python headers and nanobind are present).
#   OPENVLSI_PYTHON_VERSION, OPENVLSI_PYTHON_INCLUDE, OPENVLSI_PYTHON_LIBDIR,
#   OPENVLSI_PYTHON_LIB, NANOBIND_ROOT, OPENVLSI_QT_PREFIX, OPENVLSI_PKG_CONFIG_DIR,
#   OPENVLSI_OPENSSL_PREFIX, OPENVLSI_NGSPICE_PREFIX, AGENTSDK_CPP_DIR,
#   PKG_CONFIG_PATH, PKG_CONFIG, CXX
set -u

script_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
root="$(cd "$script_dir/.." && pwd)"
install_deps="$script_dir/install-deps-linux.sh"

strict=0
while [[ $# -gt 0 ]]; do
    case "$1" in
        --strict)
            strict=1
            shift
            ;;
        -h|--help)
            awk 'NR > 1 && /^#/ { sub(/^# ?/, ""); print; next } NR > 1 { exit }' "${BASH_SOURCE[0]}"
            exit 0
            ;;
        *)
            echo "error: unknown option: $1 (try --help)" >&2
            exit 2
            ;;
    esac
done

missing_required=0

report_ok() {
    printf '[ ok ] %s\n' "$*"
}

report_info() {
    printf '[info] %s\n' "$*"
}

report_warn() {
    printf '[warn] %s\n' "$*"
}

report_missing() {
    printf '[missing] %s\n' "$*"
    missing_required=$((missing_required + 1))
}

# Reads a boolean environment toggle the same way env_bool() in xmake.lua does.
# Returns success when enabled, failure when disabled.
bool_env() {
    local name="$1" default="$2" raw lower
    raw="${!name-}"
    if [[ -z "$raw" ]]; then
        [[ "$default" == "1" ]]
        return
    fi
    lower="$(printf '%s' "$raw" | tr '[:upper:]' '[:lower:]')"
    case "$lower" in
        0|false|off|no) return 1 ;;
        *) return 0 ;;
    esac
}

bool_value() {
    local lower
    lower="$(printf '%s' "$1" | tr '[:upper:]' '[:lower:]')"
    case "$lower" in
        0|false|off|no) return 1 ;;
        *) return 0 ;;
    esac
}

pkg_config_install_hint() {
    local module="$1" package=""
    if [[ -x "$install_deps" ]]; then
        package="$("$install_deps" --package-for "$module" 2>/dev/null || true)"
    fi
    if [[ -n "$package" ]]; then
        if command -v apt-get >/dev/null 2>&1; then
            printf 'sudo apt-get install -y %s (or sudo scripts/install-deps-linux.sh)' "$package"
        else
            printf 'Debian/Ubuntu package %s; see docs/developer/building.md' "$package"
        fi
    else
        printf 'see docs/developer/building.md for platform packages'
    fi
}

echo "OpenVLSI configure preflight"
echo "repository: $root"
echo

# ---------------------------------------------------------------------------
# xmake
# ---------------------------------------------------------------------------
xmake_bin="${XMAKE:-xmake}"
if command -v "$xmake_bin" >/dev/null 2>&1; then
    xmake_first_line="$("$xmake_bin" --version 2>/dev/null | head -n 1 || true)"
    xmake_version="$(printf '%s\n' "$xmake_first_line" | grep -Eo '[0-9]+\.[0-9]+(\.[0-9]+)?' | head -n 1 || true)"
    if [[ -z "$xmake_version" ]]; then
        report_warn "xmake found (${xmake_first_line:-no version output}) but the version could not be parsed; need 3.1+"
    else
        xmake_major="${xmake_version%%.*}"
        xmake_rest="${xmake_version#*.}"
        xmake_minor="${xmake_rest%%.*}"
        if (( xmake_major > 3 || (xmake_major == 3 && xmake_minor >= 1) )); then
            report_ok "xmake ${xmake_version} (need 3.1+)"
        else
            report_missing "xmake ${xmake_version} is too old (need 3.1+): https://xmake.io/#/getting_started"
        fi
    fi
else
    report_missing "xmake not found on PATH (need 3.1+): https://xmake.io/#/getting_started"
fi

# ---------------------------------------------------------------------------
# C++20 compiler
# ---------------------------------------------------------------------------
cxx="${CXX:-}"
if [[ -z "$cxx" ]]; then
    for candidate in c++ g++ clang++; do
        if command -v "$candidate" >/dev/null 2>&1; then
            cxx="$candidate"
            break
        fi
    done
fi
if [[ -z "$cxx" ]] || ! command -v "$cxx" >/dev/null 2>&1; then
    report_missing "C++20 compiler not found (set CXX or install build-essential)"
else
    cxx_version="$("$cxx" --version 2>/dev/null | head -n 1 || true)"
    if printf 'int main() { return 0; }\n' | "$cxx" -std=c++20 -x c++ -fsyntax-only - >/dev/null 2>&1; then
        report_ok "C++20 compiler: ${cxx}${cxx_version:+: ${cxx_version}}"
    else
        report_missing "compiler ${cxx} did not accept -std=c++20; install a C++20-capable compiler (Linux: sudo apt-get install -y build-essential)"
    fi
fi

# ---------------------------------------------------------------------------
# agentsdk-cpp location (mirrors xmake.lua): AGENTSDK_CPP_DIR, the bundled
# submodule, then a ../agentsdk-cpp sibling checkout. simdjson and libcurl are
# only required when agentsdk-cpp is present.
# ---------------------------------------------------------------------------
agentsdk_dir="${AGENTSDK_CPP_DIR:-}"
if [[ -z "$agentsdk_dir" || ! -d "$agentsdk_dir" ]]; then
    if [[ -d "$root/third_party/agentsdk-cpp" ]]; then
        agentsdk_dir="$root/third_party/agentsdk-cpp"
    elif [[ -d "$root/../agentsdk-cpp" ]]; then
        agentsdk_dir="$(cd "$root/../agentsdk-cpp" && pwd)"
    else
        agentsdk_dir=""
    fi
fi
has_agentsdk=0
if [[ -n "$agentsdk_dir" && -d "$agentsdk_dir/src/agentsdk" ]]; then
    has_agentsdk=1
fi

# ---------------------------------------------------------------------------
# pkg-config modules (build-time libraries)
# ---------------------------------------------------------------------------
pkg_config_bin="${PKG_CONFIG:-pkg-config}"
if [[ -n "${OPENVLSI_PKG_CONFIG_DIR:-}" ]]; then
    export PKG_CONFIG_PATH="${OPENVLSI_PKG_CONFIG_DIR}${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}"
fi

pkg_module_exists() {
    "$pkg_config_bin" --exists "$1" >/dev/null 2>&1
}

if ! command -v "$pkg_config_bin" >/dev/null 2>&1; then
    report_missing "pkg-config not found (set PKG_CONFIG or install pkg-config; Linux: sudo apt-get install -y pkg-config)"
else
    # Accepts a primary pkg-config module name and aliases in xmake.lua lookup
    # order; reports and install hints always use the primary name.
    pkg_check_module() {
        local primary="$1" module module_version
        shift
        for module in "$primary" "$@"; do
            if pkg_module_exists "$module"; then
                module_version="$("$pkg_config_bin" --modversion "$module" 2>/dev/null || true)"
                report_ok "pkg-config module: ${module}${module_version:+ (${module_version})}"
                return 0
            fi
        done
        report_missing "pkg-config module: ${primary} — install: $(pkg_config_install_hint "$primary")"
        return 1
    }

    # xmake.lua looks up tomlplusplus first (Debian/Ubuntu ship
    # tomlplusplus.pc) and falls back to the toml++ package name.
    pkg_check_module tomlplusplus 'toml++'
    pkg_check_module spdlog
    pkg_check_module nlohmann_json

    # simdjson and libcurl are only resolved when agentsdk-cpp is present.
    if [[ "$has_agentsdk" == "1" ]]; then
        pkg_check_module simdjson
        pkg_check_module libcurl
    else
        report_info "pkg-config modules simdjson and libcurl not required (agentsdk-cpp not present)"
    fi

    # OpenSSL: pkg-config module, or the OPENVLSI_OPENSSL_PREFIX fallback.
    if pkg_module_exists openssl; then
        module_version="$("$pkg_config_bin" --modversion openssl 2>/dev/null || true)"
        report_ok "pkg-config module: openssl${module_version:+ (${module_version})}"
    elif [[ -n "${OPENVLSI_OPENSSL_PREFIX:-}" && -d "${OPENVLSI_OPENSSL_PREFIX}" ]]; then
        report_ok "OpenSSL from OPENVLSI_OPENSSL_PREFIX=${OPENVLSI_OPENSSL_PREFIX} (no pkg-config openssl)"
    else
        report_missing "pkg-config module: openssl (or OPENVLSI_OPENSSL_PREFIX) — install: $(pkg_config_install_hint openssl)"
    fi

    pkg_check_module zlib

    # ngspice: pkg-config ngspice or libngspice, or an include/ngspice/sharedspice.h
    # prefix from OPENVLSI_NGSPICE_PREFIX (or the platform defaults xmake.lua scans).
    if pkg_module_exists ngspice || pkg_module_exists libngspice; then
        ngspice_module="ngspice"
        pkg_module_exists ngspice || ngspice_module="libngspice"
        module_version="$("$pkg_config_bin" --modversion "$ngspice_module" 2>/dev/null || true)"
        report_ok "pkg-config module: ${ngspice_module}${module_version:+ (${module_version})}"
    else
        ngspice_found=0
        ngspice_candidates=()
        if [[ -n "${OPENVLSI_NGSPICE_PREFIX:-}" ]]; then
            ngspice_candidates+=("$OPENVLSI_NGSPICE_PREFIX")
        fi
        if [[ -n "${MINGW_PREFIX:-}" ]]; then
            ngspice_candidates+=("$MINGW_PREFIX")
        fi
        if [[ -n "${MSYSTEM_PREFIX:-}" ]]; then
            ngspice_candidates+=("$MSYSTEM_PREFIX")
        fi
        ngspice_candidates+=(/opt/homebrew/opt/libngspice /usr/local/opt/libngspice /opt/homebrew /usr/local)
        for prefix in "${ngspice_candidates[@]}"; do
            if [[ -f "$prefix/include/ngspice/sharedspice.h" ]]; then
                report_ok "ngspice headers: $prefix (include/ngspice/sharedspice.h fallback)"
                ngspice_found=1
                break
            fi
        done
        if [[ "$ngspice_found" == "0" ]]; then
            report_missing "pkg-config module: ngspice or libngspice (or OPENVLSI_NGSPICE_PREFIX) — install: $(pkg_config_install_hint libngspice)"
        fi
    fi
fi

# ---------------------------------------------------------------------------
# Qt 6 GUI (optional target, enabled by default)
# ---------------------------------------------------------------------------
if bool_env OPENVLSI_BUILD_GUI 1; then
    qt_found=0
    if [[ -n "${OPENVLSI_QT_PREFIX:-}" ]]; then
        qt_framework_dir="$OPENVLSI_QT_PREFIX/lib"
        qt_complete=1
        for framework in QtCore QtGui QtWidgets QtSvg QtSvgWidgets; do
            if [[ ! -d "$qt_framework_dir/$framework.framework/Headers" ]]; then
                qt_complete=0
            fi
        done
        if [[ "$qt_complete" == "1" ]]; then
            report_ok "Qt 6 frameworks in $qt_framework_dir (OPENVLSI_QT_PREFIX)"
            qt_found=1
        fi
    fi
    if [[ "$qt_found" == "0" ]]; then
        if ! command -v "$pkg_config_bin" >/dev/null 2>&1; then
            report_missing "Qt 6 GUI enabled but pkg-config is unavailable to locate Qt6Widgets, Qt6Svg, and Qt6SvgWidgets — install pkg-config and Qt 6, or set OPENVLSI_BUILD_GUI=0"
        else
            for module in Qt6Widgets Qt6Svg Qt6SvgWidgets; do
                if pkg_module_exists "$module"; then
                    module_version="$("$pkg_config_bin" --modversion "$module" 2>/dev/null || true)"
                    report_ok "Qt 6 pkg-config module: ${module}${module_version:+ (${module_version})}"
                else
                    report_missing "Qt 6 pkg-config module: ${module} — install: $(pkg_config_install_hint "$module") (or build headless with OPENVLSI_BUILD_GUI=0)"
                fi
            done
        fi
    fi
else
    report_info "Qt 6 GUI target disabled (OPENVLSI_BUILD_GUI=${OPENVLSI_BUILD_GUI:-0})"
fi

# ---------------------------------------------------------------------------
# Python bindings (optional target: auto-enabled, on, or off)
# ---------------------------------------------------------------------------
python_raw="${OPENVLSI_BUILD_PYTHON-}"
python_mode="auto"
if [[ -n "$python_raw" ]]; then
    if bool_value "$python_raw"; then
        python_mode="on"
    else
        python_mode="off"
    fi
fi
if [[ "$python_mode" == "off" ]]; then
    report_info "Python bindings disabled (OPENVLSI_BUILD_PYTHON=${python_raw})"
else
    python_version="${OPENVLSI_PYTHON_VERSION:-3.14}"
    python_include="${OPENVLSI_PYTHON_INCLUDE:-/usr/include/python${python_version}}"
    nanobind_root="${NANOBIND_ROOT:-/usr/lib/python${python_version}/site-packages/nanobind}"
    python_issues=""
    if [[ ! -d "$python_include" ]]; then
        python_issues="Python headers not found at '${python_include}' (install python3-dev or set OPENVLSI_PYTHON_VERSION / OPENVLSI_PYTHON_INCLUDE)"
    fi
    if [[ ! -d "$nanobind_root/include" || ! -d "$nanobind_root/src" ]]; then
        nanobind_issue="nanobind sources not found under '${nanobind_root}' (pip install nanobind or set NANOBIND_ROOT)"
        if [[ -n "$python_issues" ]]; then
            python_issues="${python_issues} | ${nanobind_issue}"
        else
            python_issues="$nanobind_issue"
        fi
    fi
    if [[ -z "$python_issues" ]]; then
        if [[ "$python_mode" == "on" ]]; then
            report_ok "Python bindings: headers ${python_include}, nanobind ${nanobind_root}"
        else
            report_ok "Python bindings available (auto-enabled): headers ${python_include}, nanobind ${nanobind_root}"
        fi
    elif [[ "$python_mode" == "on" ]]; then
        report_missing "Python bindings requested (OPENVLSI_BUILD_PYTHON=${python_raw}): ${python_issues}"
    else
        report_info "Python bindings will be skipped (auto): ${python_issues}; set OPENVLSI_BUILD_PYTHON=0 to silence this"
    fi
fi

# ---------------------------------------------------------------------------
# OpenROAD helper (Linux default) and bundled agent SDK submodule
# ---------------------------------------------------------------------------
openroad_default=0
if [[ "$(uname -s)" == "Linux" ]]; then
    openroad_default=1
fi
if bool_env OPENVLSI_ENABLE_OPENROAD "$openroad_default"; then
    bazel_found=""
    for candidate in bazelisk bazel; do
        if command -v "$candidate" >/dev/null 2>&1; then
            bazel_found="$candidate"
            break
        fi
    done
    if [[ -n "$bazel_found" ]]; then
        report_ok "OpenROAD helper build tool: ${bazel_found} ($(command -v "$bazel_found"))"
    else
        report_missing "bazelisk or bazel not found on PATH for building openvlsi-openroad — install bazelisk (https://github.com/bazelbuild/bazelisk/releases) or disable the helper with OPENVLSI_ENABLE_OPENROAD=0"
    fi
else
    report_info "OpenROAD helper disabled (OPENVLSI_ENABLE_OPENROAD=${OPENVLSI_ENABLE_OPENROAD:-0})"
fi

if [[ "$has_agentsdk" == "1" ]]; then
    report_ok "agentsdk-cpp: $agentsdk_dir"
elif [[ -n "$agentsdk_dir" ]]; then
    report_warn "agentsdk-cpp at $agentsdk_dir is incomplete (missing src/agentsdk); the Agent Client Protocol integration is omitted"
else
    report_warn "agentsdk-cpp not found: run 'git submodule update --init --recursive' (or set AGENTSDK_CPP_DIR); the Agent Client Protocol integration is omitted without it"
fi

echo
if [[ "$missing_required" -eq 0 ]]; then
    echo "preflight: all required checks passed."
    exit 0
fi
if [[ "$strict" -eq 1 ]]; then
    echo "preflight: ${missing_required} required check(s) failed (--strict)." >&2
    exit 1
fi
echo "preflight: ${missing_required} required check(s) missing; install the packages listed above, then rerun or use --strict to fail."
exit 0
