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

## Requirements

OpenVLSI builds on Linux, macOS, and Windows. Dependencies are resolved through
`pkg-config`.

- C++20 compiler
- [xmake](https://xmake.io/) 3.1+ (build system, see `xmake.lua`)
- Qt 6 (Widgets, Gui, Core, Svg, SvgWidgets, and WebSockets for the optional UI
  test server) for the `openvlsi` target
- `libngspice`, `tomlplusplus`, `spdlog`, `nlohmann_json`, `simdjson`, OpenSSL,
  zlib, `libcurl`
- Python 3 development files and `nanobind` for the optional `openvlsipy`
  bindings
- Bundled `agentsdk-cpp` submodule for the Agent Client Protocol tab and MCP
  server. Clone with `--recursive`, or run:
  ```sh
  git submodule update --init --recursive
  ```
- `clang-format` (formatting via `xmake format`), `doctest` sources (bundled
  under `include/doctest`)

On Debian/Ubuntu, `scripts/install-deps-linux.sh` installs the dependencies; see
[`docs/developer/building.md`](docs/developer/building.md) for Linux, macOS, and
Windows setup.

## Build

Build the headless targets:

```sh
xmake f -m debug -y --openroad=n --gui=n --python=n
xmake build -y doctest openvlsi-cli openvlsi-pkg openvlsi-mcp
```

Optional targets are cached `xmake f` options: `--gui`, `--python`,
`--openroad`, and `--tracy`. Enable them as needed, for example:

```sh
xmake f -m release -y --gui=y --python=y --openroad=y
xmake build -y doctest openvlsi openvlsi-cli openvlsi-pkg openvlsi-mcp
```

`openvlsi-cli --version`, `openvlsi-mcp --version`, and `openvlsi-cli doctor`
report which optional targets a build includes.

## Test and format

```sh
xmake test           # fast suite (no external tools)
xmake test-external  # simulation checks using iverilog/vvp/ngspice
xmake format
```

## Documentation

User and developer guides live in [`docs/`](docs/); start at
[`docs/index.md`](docs/index.md) or visit <https://docs.openvlsi.org/>. Build
the docs locally with `xmake docs`.

## Status and license

Early development: file formats, plugin APIs, and package schemas may break
between versions without migration paths. MIT licensed — see [LICENSE](LICENSE).
