# OpenVLSI Agent Notes

This repository is OpenVLSI, an extensible IC design environment. The shared C++
core is `openvlsilib`; `openvlsi-cli`, `openvlsi-mcp`, `openvlsi-pkg`, `openvlsi`,
and `openvlsipy` are interfaces to that core.

## Fast build and test loop

```sh
# The checkout needs the bundled agentsdk-cpp submodule.
git submodule update --init --recursive

# Build headless targets without OpenROAD, the Qt GUI, or Python bindings
# (fast path for routine work). Run scripts/preflight.sh if configure fails.
export OPENVLSI_ENABLE_OPENROAD=0 OPENVLSI_BUILD_GUI=0 OPENVLSI_BUILD_PYTHON=0
xmake f -m debug -y
xmake build -y doctest openvlsi-cli openvlsi-pkg openvlsi-mcp

# Tests (fast suite: doctest + headless Python smoke, no external tools)
xmake run doctest
python3 tests/mcp_tools_smoke.py --suite fast
python3 tests/docs_parity_test.py
python3 tests/openvlsipy_sim_tests.py
python3 tests/openvlsipy_report_runner_tests.py
python3 tests/procedural_composition_test.py
python3 tests/procedural_router_test.py

# With iverilog/vvp/ngspice installed
python3 tests/mcp_tools_smoke.py --suite external
```

`xmake test` runs the same fast suite in one command. Test scripts find
the build directory from `OPENVLSI_BUILD_DIR` or
`build/<host>/<arch>/{release,debug}`; missing external tools are reported as
`SKIP:` lines.

- For routine work disable the optional components with
  `OPENVLSI_ENABLE_OPENROAD=0 OPENVLSI_BUILD_GUI=0 OPENVLSI_BUILD_PYTHON=0`
  unless the change specifically touches `openroad_sdk`/`openvlsi-openroad`,
  the Qt GUI, or the Python bindings.
- Format C++ with `xmake format`.
- Adding or renaming a CLI command, MCP tool, or openvlsipy export requires
  updating `docs/developer/capabilities.md` and the matching `docs/user/` page
  in the same change; `tests/docs_parity_test.py` (run by `xmake test` and CI)
  fails on undocumented surfaces or stale documented names. Internal aliases
  and external references go in `tests/docs_parity_allowlist.json` with a
  reason.
- Build outputs live under `build/` (git-ignored); do not commit them.

## Domain work

- Prefer `openvlsi-mcp` tools or `openvlsi-cli` over hand-editing project JSON.
- Read `docs/user/automation/agent-cookbook.md` and `docs/user/automation/mcp.md` before
  schematic/layout/simulation/DRC/LVS/PEX work.
- An OpenVLSI project directory contains `project.ovpro`, `sch/`, `lay/`,
  `sim/`, `scripts/`, and `build/`. Successful `openvlsi-mcp` mutations are
  saved to disk automatically.
