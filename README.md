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
- [xmake](https://xmake.io/) 3.1+
- Qt 6 Widgets, Gui, Core, Svg, and SvgWidgets for the desktop application
- `libngspice`, `toml++`, `spdlog`, `nlohmann_json`, OpenSSL, zlib
- The bundled `agentsdk-cpp` submodule:

```sh
git submodule update --init --recursive
```

Linux (Debian/Ubuntu):

```sh
sudo apt-get install -y build-essential cmake ninja-build pkg-config \
    qt6-base-dev qt6-svg-dev libngspice0-dev libtomlplusplus-dev \
    libssl-dev zlib1g-dev libcurl4-openssl-dev
```

macOS:

```sh
brew install qtbase qtsvg libngspice tomlplusplus spdlog nlohmann-json \
    openssl@3 curl zlib simdjson pkgconf
export PKG_CONFIG_PATH="$(brew --prefix qtbase)/lib/pkgconfig:$(brew --prefix qtsvg)/lib/pkgconfig:$(brew --prefix)/lib/pkgconfig:$(brew --prefix openssl@3)/lib/pkgconfig:$(brew --prefix curl)/lib/pkgconfig:$(brew --prefix zlib)/lib/pkgconfig"
```

Windows builds use the MSYS2 UCRT64 shell; the package list and shell setup are
in `docs/developer/building.md`.

## Build

Build the headless tools:

```sh
xmake build openvlsi-cli openvlsi-pkg openvlsi-mcp
```

Build the desktop application:

```sh
xmake build openvlsi
```

Run it with:

```sh
xmake run openvlsi
```

On Linux, the OpenROAD helper for the physical-design flow is built
automatically and its SDK is fetched into
`$HOME/.cache/openvlsi/openroad-sdk`. Disable it on platforms without the helper:

```sh
OPENVLSI_ENABLE_OPENROAD=0 xmake build openvlsi openvlsi-cli openvlsi-pkg openvlsi-mcp
```

See `src/README.md` for the source tree and `docs/developer/building.md` for
platform-specific build details.

## Project status

Early development. File formats, plugin APIs, and package schemas may break
between versions without migration paths; version stamps are recorded so
breakage is detectable. See the roadmap in `docs/` for the current scope.

## License

MIT. See [LICENSE](LICENSE).
