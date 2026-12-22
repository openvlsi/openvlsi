# OpenVLSI Agent Notes

This repository is OpenVLSI, an extensible IC design environment. The shared C++
core is `openvlsilib`; `openvlsi-cli`, `openvlsi-mcp`, `openvlsi-pkg`, `openvlsi`,
and `openvlsipy` are interfaces to that core.

## Fast build and test loop

```sh
# The checkout needs the bundled agentsdk-cpp submodule.
git submodule update --init --recursive

# Build headless targets without the OpenROAD helper (fast path used by CI).
OPENVLSI_ENABLE_OPENROAD=0 xmake build -y doctest openvlsi-cli openvlsi-pkg openvlsi-mcp

# Tests
xmake run doctest
python3 tests/mcp_tools_smoke.py
PYTHONPATH=python python3 tests/openvlsipy_sim_tests.py
python3 tests/openvlsipy_report_runner_tests.py
python3 tests/procedural_router_test.py
```

- Always set `OPENVLSI_ENABLE_OPENROAD=0` for routine work unless the change
  specifically touches `openroad_sdk`/`openvlsi-openroad`.
- Format C++ with `xmake format`.
- Build outputs live under `build/` (git-ignored); do not commit them.

## Domain work

- Prefer `openvlsi-mcp` tools or `openvlsi-cli` over hand-editing project JSON.
- Read `docs/user/agent-cookbook.md` and `docs/user/openvlsi-mcp.md` before
  schematic/layout/simulation/DRC/LVS/PEX work.
- An OpenVLSI project directory contains `project.ovpro`, `sch/`, `lay/`,
  `sim/`, `scripts/`, and `build/`. Successful `openvlsi-mcp` mutations are
  saved to disk automatically.
