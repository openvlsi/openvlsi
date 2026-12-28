<h1 align="center">
<img alt="banner" src=".github/banner.png"/>
</h1>

<p align="center">
  <a href="https://docs.openvlsi.org/">
    <img alt="Documentation" src="https://img.shields.io/website?down_message=offline&label=docs&up_color=4d4d4d&up_message=online&url=https%3A%2F%2Fopenvlsi.org%2Fdocs"
  ></a>
  <a href="https://openvlsi.org/">
    <img alt="OpenVLSI website" src="https://img.shields.io/website?down_message=offline&label=openvlsi.org&up_color=ff002b&up_message=online&url=https%3A%2F%2Fopenvlsi.org"
  ></a>
  <a href="https://discord.gg/hvVThBAFQ3">
    <img alt="Discord Server" src="https://img.shields.io/discord/1575746428540682372"
  ></a>
  <a href="https://github.com/openvlsi/openvlsi/blob/main/LICENSE">
    <img alt="MIT License" src="https://img.shields.io/badge/license-MIT-brightgreen"
  ></a>
</p>

OpenVLSI is an open-source, extensible integrated-circuit design environment for
schematic capture, IC layout, analog simulation, analysis, automated layout, and
programmable design workflows.

![screenshot](.github/screenshot_1.png)

Everything operates on one canonical project model in `openvlsilib`: the desktop
application, CLI, package manager, MCP server, Python API, and agents are
interfaces to the same core.

## What it does

- Draw and simulate analog and mixed-signal schematics with ngspice.
- Edit custom layouts, plan devices from schematics, and generate layouts with
  Python.
- Run DRC, LVS, PEX, and export GDSII, OASIS, LEF, and DEF.
- Take SystemVerilog through synthesis and OpenROAD physical design.
- Automate the same operations with the CLI, Python, MCP tools, or agents.

## Requirements

OpenVLSI builds on Linux, macOS, and Windows. Dependencies are resolved through
`pkg-config`.

- C++20 compiler
- [xmake](https://xmake.io/) 3.1+ (build system, see `xmake.lua`)
- Qt 6 (Widgets, Gui, Core, Svg, SvgWidgets) for the `openvlsi` target
- `libngspice`, `tomlplusplus`, `spdlog`, `nlohmann_json`, `simdjson`, OpenSSL,
  zlib, `libcurl`
- Bundled `agentsdk-cpp` submodule for the Agent Client Protocol tab and MCP
  server. Clone with `--recursive`, or run
  `git submodule update --init --recursive` after cloning
- `clang-format` (formatting via `xmake format`), `doctest` sources (bundled
  under `include/doctest`)


Linux (Debian/Ubuntu, from the repository root):

```sh
sudo scripts/install-deps-linux.sh
```

This installs the canonical package list that CI uses (Qt 6 development
packages, the pkg-config libraries, and the `ngspice`/`iverilog` test tools).
Use `--build-only` to skip the test tools or `--print` to list the packages.

macOS:

```sh
brew install qtbase qtsvg libngspice tomlplusplus spdlog nlohmann-json \
    openssl@3 curl zlib simdjson pkgconf
export PKG_CONFIG_PATH="$(brew --prefix qtbase)/lib/pkgconfig:$(brew --prefix qtsvg)/lib/pkgconfig:$(brew --prefix)/lib/pkgconfig:$(brew --prefix openssl@3)/lib/pkgconfig:$(brew --prefix curl)/lib/pkgconfig:$(brew --prefix zlib)/lib/pkgconfig"
```

Windows: use the MSYS2 UCRT64 shell and install the MinGW toolchain, Qt 6,
ngspice, pkgconf, and the libraries listed above. The commands are listed in
[`docs/developer/building.md`](docs/developer/building.md).

## Build

Run the configure preflight first to check xmake, the compiler, pkg-config
modules, and the optional components selected by the environment toggles. It is
read-only; `--strict` exits non-zero when something required is missing:

```sh
scripts/preflight.sh --strict
```

Headless quick start (no OpenROAD/Bazel, no Qt GUI, no Python bindings):

```sh
export OPENVLSI_ENABLE_OPENROAD=0 OPENVLSI_BUILD_GUI=0 OPENVLSI_BUILD_PYTHON=0
xmake f -m debug -y
xmake build -y doctest openvlsi-cli openvlsi-pkg openvlsi-mcp
```

Enable optional components with their environment toggles (the toggles are
read by `xmake.lua` on every invocation, so set them on the build command too).
After configuring, `openvlsi-cli --version`, `openvlsi-mcp --version`, and
`openvlsi-cli doctor` report `build_targets` (`gui`, `python`, `openroad`) for
the optional targets this build has:

- **Qt desktop app** (requires Qt 6):

  ```sh
  OPENVLSI_BUILD_GUI=1 OPENVLSI_ENABLE_OPENROAD=0 xmake f -m debug -y
  OPENVLSI_BUILD_GUI=1 OPENVLSI_ENABLE_OPENROAD=0 xmake build -y openvlsi
  ```

- **Python bindings** (requires Python headers and `nanobind`; see
  [`docs/developer/building.md`](docs/developer/building.md) and the
  release/debug and uv-Python recipes in
  [`docs/user/automation/python.md`](docs/user/automation/python.md)):

  ```sh
  OPENVLSI_BUILD_PYTHON=1 OPENVLSI_ENABLE_OPENROAD=0 xmake f -m debug -y
  OPENVLSI_BUILD_PYTHON=1 OPENVLSI_ENABLE_OPENROAD=0 xmake build -y openvlsipy
  ```

  Pass `OPENVLSI_PYTHON_VERSION`, `OPENVLSI_PYTHON_INCLUDE`,
  `OPENVLSI_PYTHON_LIBDIR`, `OPENVLSI_PYTHON_LIB`, and `NANOBIND_ROOT` to
  `xmake f` and `xmake build` for a non-system Python; `PYTHONPATH` then points
  at `build/<host>/<arch>/debug` (or `release`) plus `python/`.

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

The helper requires `bazelisk` or `bazel` on `PATH`; set
`OPENVLSI_OPENROAD_SRC=/path/to/OpenROAD` to build against an existing source
checkout instead. Otherwise the pinned OpenROAD/OpenSTA source pair is fetched
into `$HOME/.cache/openvlsi/openroad-sdk` on the first helper build. On Windows
and macOS disable the helper with `OPENVLSI_ENABLE_OPENROAD=0`. The
`xmake build-fingerprint` task prints the computed build commit and timestamp,
which stay stable across no-op configures.

See `src/README.md` for the source tree, `docs/developer/building.md` for
platform-specific build details and test instructions, and [`docs/`](docs/) for
the full documentation.

## Project status

Early development. File formats, plugin APIs, and package schemas may break
between versions without migration paths; version stamps are recorded so
breakage is detectable. See the roadmap in `docs/` for the current scope.

## License

MIT. See [LICENSE](LICENSE).
