# Building and Testing

This page is for developers building OpenVLSI from source. If you only want to use
OpenVLSI, start with the {doc}`/user/start/getting-started` guide instead.

Product intent is in {doc}`/project/vision`; technical contracts are in
{doc}`architecture`. The workspace layout and contribution workflow are in
{doc}`plan`.

## Components

| Target | Description |
| --- | --- |
| `openvlsilib` | Shared C++ core library (domain model, operations, adapters). |
| `openvlsi` | Main Qt 6 desktop EDA application (schematic, layout, simulation, analysis). |
| `openvlsi-cli` | Headless automation CLI over the same `openvlsilib` operations. |
| `openvlsi-pkg` | Package and PDK installation, resolution, verification, and lockfile management. |
| `openvlsi-mcp` | MCP server exposing approved `openvlsilib` operations to external agents. |
| `openvlsipy` | Optional Python bindings (`nanobind`) for project automation, layout building, and PDK PCell generation. |

Key integrations (behind adapter boundaries): Qt 6, Clipper2 geometry,
ngspice (`libngspice`), ALIGN, GDSII/OASIS interchange, TOML packages,
Python scientific stack.

## Prerequisites

OpenVLSI builds on Linux, macOS, and Windows. All C/C++ dependencies are resolved
through `pkg-config`, so the same `xmake.lua` works on every platform. Linux
and macOS use their native package managers; Windows uses the MSYS2 UCRT64
environment.

Common prerequisites:

- C++20 compiler
- [xmake](https://xmake.io/) 3.1+ (build system, see `xmake.lua`)
- `pkg-config` (or `pkgconf`)
- Qt 6 (Widgets, Gui, Core, Svg, SvgWidgets) for the `openvlsi` target
- `libngspice`, `tomlplusplus`, `spdlog`, `nlohmann_json`, `simdjson`, OpenSSL,
  zlib, `libcurl`
- `clang-format` for `xmake format`
- The bundled `agentsdk-cpp` submodule. Clone with `--recursive`, or run
  `git submodule update --init --recursive` after cloning. The SDK is linked
  statically into the OpenVLSI executables.

Set `OPENVLSI_OPENSSL_PREFIX` or `OPENVLSI_NGSPICE_PREFIX` to an installation
prefix whose `include`/`lib` should be used when pkg-config metadata is
unavailable, and `AGENTSDK_CPP_DIR` to point at an `agentsdk-cpp` checkout
outside the submodule location. `scripts/preflight.sh` honors the same
settings.

`clipper2` is installed by xmake from source, so a broken distribution-provided
Clipper2 archive cannot break the link.

### Linux

From the repository root, install the canonical Debian/Ubuntu dependency set
used by CI:

```sh
sudo scripts/install-deps-linux.sh
```

This installs the build dependencies plus the `ngspice` and `iverilog` test
tools. Use `--build-only` to skip the test tools or `--print` to print the
package list.

### macOS

```sh
brew install qtbase qtsvg libngspice tomlplusplus spdlog nlohmann-json \
    openssl@3 curl zlib simdjson pkgconf
export PKG_CONFIG_PATH="$(brew --prefix qtbase)/lib/pkgconfig:$(brew --prefix qtsvg)/lib/pkgconfig:$(brew --prefix)/lib/pkgconfig:$(brew --prefix openssl@3)/lib/pkgconfig:$(brew --prefix curl)/lib/pkgconfig:$(brew --prefix zlib)/lib/pkgconfig"
```

The official Qt macOS SDK is a framework build without `.pc` files. Set
`OPENVLSI_QT_PREFIX` to that SDK (for example
`$HOME/Qt/6.8.3/macos` from `aqtinstall`) and OpenVLSI will link the Qt frameworks
directly.

### Windows (MSYS2 UCRT64)

Install the UCRT64 toolchain and dependencies from an MSYS2 UCRT64 shell:

```sh
pacman -S --needed git pkgconf \
    mingw-w64-ucrt-x86_64-toolchain mingw-w64-ucrt-x86_64-cmake \
    mingw-w64-ucrt-x86_64-ninja mingw-w64-ucrt-x86_64-xmake \
    mingw-w64-ucrt-x86_64-qt6-base mingw-w64-ucrt-x86_64-qt6-svg \
    mingw-w64-ucrt-x86_64-qt6-websockets \
    mingw-w64-ucrt-x86_64-ngspice mingw-w64-ucrt-x86_64-tomlplusplus \
    mingw-w64-ucrt-x86_64-spdlog mingw-w64-ucrt-x86_64-nlohmann-json \
    mingw-w64-ucrt-x86_64-openssl mingw-w64-ucrt-x86_64-zlib \
    mingw-w64-ucrt-x86_64-curl mingw-w64-ucrt-x86_64-simdjson \
    mingw-w64-ucrt-x86_64-nsis mingw-w64-ucrt-x86_64-ntldd
```

Build from the UCRT64 shell with the MinGW target. MSYS targets are treated
as ELF hosts by xmake's packaging code, so configure explicitly:

```sh
xmake f -p mingw -a x86_64 --mingw="$(cygpath -w "$MINGW_PREFIX")" -m release
```

### OpenROAD

OpenROAD's C++ helper is built with Bazel and Bash, so `openvlsi-openroad` is
Linux-only by default. Disable it on other platforms (the rest of OpenVLSI builds
normally):

```sh
OPENVLSI_ENABLE_OPENROAD=0 xmake build openvlsi openvlsi-cli openvlsi-pkg openvlsi-mcp
```

Force it on an unsupported host with `OPENVLSI_ENABLE_OPENROAD=1` only when you
have provided a compatible `openvlsi-openroad` helper yourself.

Optional targets can be disabled with `OPENVLSI_BUILD_GUI=0` and
`OPENVLSI_BUILD_PYTHON=0`. Python bindings additionally accept
`OPENVLSI_PYTHON_VERSION`, `OPENVLSI_PYTHON_INCLUDE`, `OPENVLSI_PYTHON_LIBDIR`,
`OPENVLSI_PYTHON_LIB`, and `NANOBIND_ROOT`. Configure warnings name those
variables when a target is skipped; after configuration, the same decision is
visible at runtime in `openvlsi-cli --version`, the MCP `openvlsi_version` tool,
and the doctor `build.build_targets` object as
`{"gui": bool, "python": bool, "openroad": bool}`.

## Build

Run the configure preflight first. It checks xmake, the C++20 compiler,
pkg-config modules, and the optional components selected by the environment
toggles; it is read-only and `--strict` exits non-zero when something required
is missing.

```sh
scripts/preflight.sh --strict
```

Headless quick start (no OpenROAD/Bazel, no Qt GUI, no Python bindings):

```sh
export OPENVLSI_ENABLE_OPENROAD=0 OPENVLSI_BUILD_GUI=0 OPENVLSI_BUILD_PYTHON=0
xmake f -m debug -y
xmake build -y doctest openvlsi-cli openvlsi-pkg openvlsi-mcp
```

Enable optional components with their environment toggles. `xmake.lua` reads
the toggles on every invocation, so pass them to the build command as well:

- **Qt desktop app** (requires Qt 6):

  ```sh
  OPENVLSI_BUILD_GUI=1 OPENVLSI_ENABLE_OPENROAD=0 xmake f -m debug -y
  OPENVLSI_BUILD_GUI=1 OPENVLSI_ENABLE_OPENROAD=0 xmake build -y openvlsi
  ```

- **Python bindings** (requires Python headers and `nanobind`; configure
  `OPENVLSI_PYTHON_VERSION`, `OPENVLSI_PYTHON_INCLUDE`,
  `OPENVLSI_PYTHON_LIBDIR`, `OPENVLSI_PYTHON_LIB`, and `NANOBIND_ROOT` as
  needed):

  ```sh
  OPENVLSI_BUILD_PYTHON=1 OPENVLSI_ENABLE_OPENROAD=0 xmake f -m debug -y
  OPENVLSI_BUILD_PYTHON=1 OPENVLSI_ENABLE_OPENROAD=0 xmake build -y openvlsipy
  ```

- **OpenROAD helper** (requires `bazelisk` or `bazel`; enabled by default on
  Linux):

  ```sh
  OPENVLSI_ENABLE_OPENROAD=1 xmake f -m debug -y
  OPENVLSI_ENABLE_OPENROAD=1 xmake build -y openvlsi-openroad
  ```

Full-feature release build (Linux, with Qt 6 and the OpenROAD helper). The
headless quick start above exports the toggles for the rest of the shell, so
clear them first (or use a fresh shell):

```sh
unset OPENVLSI_ENABLE_OPENROAD OPENVLSI_BUILD_GUI OPENVLSI_BUILD_PYTHON
xmake f -m release -y
xmake build -y doctest openvlsi openvlsi-cli openvlsi-pkg openvlsi-mcp
```

The default build timestamp comes from the newest first-party source file mtime
truncated to whole seconds, so xmake 3.1.2 and 3.1.3+ compute the same value and
no-op configures keep the same fingerprint. `xmake build-fingerprint` prints the
computed commit and timestamp. For a reproducible build fingerprint, configure
with the git revision and an explicit timestamp:

```sh
OPENVLSI_BUILD_COMMIT="$(git rev-parse --short HEAD)" \
OPENVLSI_BUILD_TIME="$(date -u +%Y-%m-%dT%H:%M:%SZ)" \
xmake f -m release -y
```

After installing a new build, restart any long-lived `openvlsi-mcp` process. The
server keeps the code it loaded at process start. `openvlsi-cli --version` and the
MCP `openvlsi_version` tool print the commit, build time, executable path,
`build_targets`, and feature flags.

On Linux, building `openvlsi`, `openvlsi-cli`, or `openvlsi-mcp` also builds the required
`openvlsi-openroad` helper when it is missing. To build it on its own:

```sh
xmake build -y openvlsi-openroad
```

Force a helper rebuild with `xmake build -r openvlsi-openroad`.

## Package

XPack is included in `xmake.lua`. The generated package contains the GUI, CLI,
package manager, MCP server, symbols, and runtime assets:

```sh
# Linux
xmake pack -f targz,zip

# macOS
xmake pack -f zip

# Windows (from MSYS2 UCRT64; NSIS must be installed)
xmake pack -f nsis,zip
```

The Windows packaging step runs `windeployqt`, copies the MinGW/MSYS2 runtime
DLLs and ngspice code models, and writes an NSIS installer. The macOS step
creates `OpenVLSI.app` and deploys Qt frameworks; install `dylibbundler` to bundle
non-Qt libraries as well.

The `.github/workflows/release.yml` workflow builds Linux x86_64, macOS
arm64 and x86_64, and Windows x86_64 packages. Pushing a `v*` tag publishes the
resulting archives and Windows installer to the GitHub release. The macOS
x86_64 package also runs on Apple Silicon through Rosetta 2.

Build the desktop app (requires Qt 6; see the Qt GUI commands above):

```sh
OPENVLSI_BUILD_GUI=1 OPENVLSI_ENABLE_OPENROAD=0 xmake build -y openvlsi
```

Build the optional Python bindings (pass the Python/nanobind variables to
both `xmake f` and `xmake build`; use the `debug` output directory for a debug
build):

```sh
OPENVLSI_BUILD_PYTHON=1 OPENVLSI_ENABLE_OPENROAD=0 xmake f -m debug -y
OPENVLSI_BUILD_PYTHON=1 OPENVLSI_ENABLE_OPENROAD=0 xmake build -y openvlsipy
export OPENVLSI_BUILD_DIR="$PWD/build/linux/x86_64/debug"   # or .../release
export PYTHONPATH="$OPENVLSI_BUILD_DIR:$PWD/python"
python3 -c "import openvlsipy; print(openvlsipy.new_project('demo').name)"
```

See {doc}`/user/automation/python` for the release/debug recipes, the uv/venv Python
environment variables (`OPENVLSI_PYTHON_VERSION`, `OPENVLSI_PYTHON_INCLUDE`,
`OPENVLSI_PYTHON_LIBDIR`, `OPENVLSI_PYTHON_LIB`, `NANOBIND_ROOT`), the embedded
RPATH, and the layout builder and PDK PCell runtime.

Simulation PDKs are provided by OpenVLSI packages under `~/.openvlsi/packages` (or
`OPENVLSI_PACKAGE_ROOT`); Volare, CIEL, `PDK_ROOT`, and `PDK` are not used.
OSDI-based packages need a one-time local build:

```sh
openvlsi-cli pdk-build ihp-sg13g2
```

Verify the package before simulating with:

```sh
openvlsi-cli pdk-info ihp-sg13g2 --probe
```

See {doc}`/user/shared/packages` for installing and selecting packages, and
{doc}`packages` for the package format and PDK authoring contracts.

## Test

Run the fast suite (doctest plus the headless Python smoke tests; no external
tools, optional PDK packages, or compiled Python bindings required):

```sh
xmake test
```

`xmake run doctest` runs only the doctest target. On a host with `iverilog`, `vvp`, and `ngspice`, run the external-tool simulation
sections:

```sh
xmake test-external
```

External-tool tests stay registered and report `SKIP: ...` lines when a
required tool, PDK package, or optional package repository is missing, so the
doctest and MCP smoke outputs show exactly which coverage was skipped.

Python test scripts discover the build directory from `OPENVLSI_BUILD_DIR`
when set, otherwise from `build/<host>/<arch>/{release,debug}` (preferring
release). Tests that need the compiled bindings report `SKIP: ...` when
`openvlsipy` is not built; build it with `xmake build -y openvlsipy` and run the
full Python/MCP suite with:

```sh
xmake test-python
```

Pure-Python suites can also be run directly, for example:

```sh
python3 tests/openvlsipy_sim_tests.py
python3 tests/openvlsipy_report_runner_tests.py
python3 tests/procedural_composition_test.py
python3 tests/procedural_router_test.py
```

Documentation parity is checked by `tests/docs_parity_test.py`, which also runs
as part of `xmake test` and as a CI step after the build:

```sh
python3 tests/docs_parity_test.py
```

It compares `openvlsi-cli --help` and `docs/user/automation/cli.md` against the commands
dispatched by `src/openvlsi-cli/main.cpp`, spawns `openvlsi-mcp` to compare
`tools/list` with `docs/user/automation/mcp.md` and the capability matrix MCP
column, and resolves the `openvlsipy.*` and binding-class names documented in
`docs/user/automation/python.md` and the matrix Python column against the built module
(or `src/openvlsipy/module.cpp` and `python/openvlsipy_*.py` when the optional
bindings are not built). When binaries are not built the affected checks print
`SKIP:` lines and fall back to source parsing. Internal aliases such as the
`version` command and external executables or package helpers live in
`tests/docs_parity_allowlist.json` with a reason per entry; unused entries fail
the test. When you add or rename a CLI command, MCP tool, or Python export,
update `docs/developer/capabilities.md` and the matching page in `docs/user/`
in the same change.

Format first-party C++ sources:

```sh
xmake format
```

### OpenROAD helper argument contract and opt-in smoke

The doctest suite compiles `openroad_sdk/src/worker_args.cpp` and verifies the
`openvlsi-openroad` stage argument parser together with a core-to-worker round
trip of the arguments built by `implementationOpenRoadStageArguments` for every
stage (pins, macros, die/core areas, layer policy, CTS, routing, and final
outputs). This stays in the default fast suite and does not need the OpenROAD
SDK or Bazel. Relative helper options resolve against `--run-dir`; unknown
stages or options, missing values, malformed numbers, invalid pin sides, and
unsupported macro orientations are rejected with exit code 2.

Hosted CI keeps running only the fast suite (`OPENVLSI_ENABLE_OPENROAD=0`). The
real helper is exercised by an opt-in manual (or nightly) gate:

```sh
scripts/build-openvlsi-openroad.sh      # or set OPENVLSI_OPENROAD_HELPER
python3 tests/openroad_sdk_smoke.py
python3 tests/openroad_sdk_smoke.py --with-macros   # include fixed-macro scenario
```

The script writes a small self-contained fixture (tech/cell LEF, Liberty,
netlist) into a temporary directory, runs the `floorplan` and `placement`
stages with a nonzero/negative die origin, and checks:

- `def/2_floorplan.def` places configured pins on the requested sides in the
  configured order (ascending y for left/right, ascending x for top/bottom),
  and still places unconfigured pins;
- `def/3_place.def` retains the floorplan pin locations;
- with `--with-macros`, a configured macro is `FIXED` at the requested
  location and orientation in both DEFs;
- an unknown configured pin (and, with `--with-macros`, an unknown macro) makes
  `floorplan` exit non-zero and name the offending pin/macro in the error.

The script exits with status 2 and prints build instructions when no helper is
found. Downloading and building the pinned OpenROAD SDK is intentionally not
part of the default CI cost; record the result of this gate when running it.

## Build the documentation

Install the docs dependencies and build the site from the repository root:

```sh
python3 -m pip install -r docs/requirements.txt
sphinx-build -b html docs docs/_build -W --keep-going
```

or via xmake:

```sh
xmake docs
```

The API reference for procedural layouts is generated with Sphinx autodoc from
`assets/layout/procedural_runner.py`. See {doc}`/user/shared/procedural-layout` for the
published page and {doc}`plan` for the documentation structure.

## Next steps

- {doc}`architecture` — domain model, interfaces, and subsystem contracts.
- {doc}`capabilities` — Core / GUI / CLI / MCP / Python capability parity.
- {doc}`packages` — package format, device libraries, and PDK integration.
- {doc}`plan` — how the documentation is organized.
