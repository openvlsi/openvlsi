# Source layout

`src/` contains the shared core library and the executables and bindings that
expose it. Product logic belongs in `openvlsilib`; the interfaces are thin
frontends over the same project and operation model.

```text
src/
├── openvlsilib/     shared C++ core: project model, operations, adapters
├── openvlsi/        Qt 6 desktop application
├── openvlsi-cli/    headless CLI entry point
├── openvlsi-pkg/    package and PDK manager
├── openvlsi-mcp/    MCP server
└── openvlsipy/      nanobind Python bindings
```

Public C++ headers live under `include/openvlsilib/` and mirror the core
translation units. The desktop application keeps its private headers beside its
sources; see [`openvlsi/README.md`](openvlsi/README.md) for the UI module map.

## Core library

`openvlsilib/` is the canonical implementation used by every target.

| Area | Main translation units |
| --- | --- |
| Project lifecycle and shared operations | `core.cpp`, `operations.cpp`, `platform.cpp`, `process.cpp` |
| Geometry, connectivity, and layout | `geometry.cpp`, `connectivity.cpp`, `routing.cpp`, `layout_library.cpp`, `procedural_layout.cpp` |
| Schematics, symbols, and HDL | `symbols.cpp`, `spice.cpp`, `hdl.cpp`, `mixed_signal.cpp`, `mixed_sim.cpp` |
| Simulation and waveform analysis | `simulation.cpp`, `simulation_store.cpp`, `simulation_report.cpp`, `measure.cpp`, `waveform.cpp`, `vcd.cpp` |
| Verification and extraction | `drc.cpp`, `lvs.cpp`, `pex.cpp`, `extraction.cpp`, `verification.cpp` |
| Packages, PDKs, plugins, agents | `packages.cpp`, `pdk.cpp`, `plugins.cpp`, `agent_api.cpp` |
| RTL-to-GDS implementation | `implementation.cpp`, `implementation_import.cpp`, `implementation_openroad.cpp` |
| Exchange formats | `interchange.cpp` |

## Entry points

| Target | Source | Role |
| --- | --- | --- |
| `openvlsi` | `openvlsi/main.cpp` | Desktop application process and Qt setup. |
| `openvlsi-cli` | `openvlsi-cli/main.cpp` | Command-line automation over core operations. |
| `openvlsi-pkg` | `openvlsi-pkg/main.cpp` | Package repository, installation, and lockfile commands. |
| `openvlsi-mcp` | `openvlsi-mcp/main.cpp` | MCP server for external agents. |
| `openvlsipy` | `openvlsipy/module.cpp` | Python bindings to the core and layout builder. |

## Related directories

| Directory | Contents |
| --- | --- |
| `include/openvlsilib/` | Public core headers. |
| `include/doctest/` | Bundled doctest header used by the C++ tests. |
| `assets/` | Runtime icons, layout runner, simulation report runner, and application assets. |
| `python/` | Python helper modules for simulation and PDK PCells. |
| `symbols/` | Built-in schematic symbol artwork and TOML sidecars. |
| `tests/` | C++ doctest suites, Python tests, and headless UI tests. |
| `scripts/` | Build and runtime bundling scripts. |
| `third_party/` | Vendored submodules, including `agentsdk-cpp`. |
| `docs/` | Sphinx documentation sources. |

## Conventions

- Keep domain logic in `openvlsilib`; executable entry points only parse input
  and call core operations.
- Put reusable declarations in `include/openvlsilib`; keep application-private
  types in the owning `src/` directory.
- Add tests under `tests/` with names that match the module or subsystem.
- Build output is written under `build/<host>/<arch>/<mode>`.
