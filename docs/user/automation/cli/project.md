# Project, packages, and diagnostics

Project lifecycle, trust, recovery, environment diagnostics, and PDK setup commands. Return to {doc}`/user/automation/cli` for the command index.

## Commands

```sh
openvlsi-cli project-create <folder|project.ovpro> [name]
openvlsi-cli project-info [folder|project.ovpro]
openvlsi-cli project-validate <folder|project.ovpro>
openvlsi-cli project-trust <folder|project.ovpro> <pdk|package> [trusted|untrusted]
openvlsi-cli project-repair <folder|project.ovpro>
openvlsi-cli project-undo <folder|project.ovpro>
openvlsi-cli project-redo <folder|project.ovpro>
openvlsi-cli batch <project> <json-file|-> [--dry-run]
openvlsi-cli doctor [project] [--probe] [--text] [--strict] [--require <capability>]
openvlsi-cli pdk-info [pdk] [--probe]
```

### Project lifecycle

`project-create` initializes `project.ovpro`, `sch/`, `lay/`, `sim/`,
`scripts/`, `build/`, `.gitignore`, and `AGENTS.md`. The generated `AGENTS.md`
guidance block is refreshed between its `OpenVLSI generated guidance` markers
when the project is saved; text outside the markers is preserved. `project-info`
can omit the path: OpenVLSI uses `OPENVLSI_PROJECT` or searches the current
directory and its parents for a single `project.ovpro`.

### Batch operations

`batch <project> <json-file|-> [--dry-run]` applies a JSON array of
`{"op": "...", "args": {...}}` operations (or an object with `label` and
`operations`) to an in-memory candidate copy. If any step fails, nothing is
saved and the result reports `rolled_back: true`. Supported operations cover
schematic, layout, and simulation create/update/remove, net/instance editing,
schematic wrapping, and layout device bindings. A successful non-dry-run batch
saves the project and pushes an undo checkpoint under `build/.checkpoints/`;
`project-undo` and `project-redo` swap those cross-process snapshots.

### Recovery and repair

`project-repair` performs an exclusive, non-destructive salvage under
`.openvlsi/recovery/<timestamp>/`: the original project file, sidecars, artwork,
and scripts are copied to the backup directory before a repaired project is
atomically saved. `skipped_files` lists rejected sidecars and
`adopted_files` lists valid files outside the inventory that were kept in memory.

Reading a project with recovery enabled (`project_open(recover=true)` in MCP,
`Project::load` with `recover=true`) skips malformed sidecars in memory without
moving or deleting files; invalid entries are reported in `skipped_files` and
valid out-of-inventory sidecars in `adopted_files`. Use repair when a
hand-edited or partially written `sch/`, `lay/`, `impl/`, or `sim/` file
prevents normal loading. Strict load errors include the repair/recovery hint
instead of requiring the user to guess.

`openvlsi-mcp --project <path> --recover` uses the same non-destructive salvage at
MCP startup. Without `--recover`, a malformed startup project leaves the server
running in a degraded state so `project_repair` and `project_open(recover=true)`
remain callable.

### Build information

`openvlsi-cli --version` prints the build fingerprint as JSON, including the git
commit, build time, executable path, `build_targets` (`gui`, `python`,
`openroad` booleans for the optional targets configured into this build), and
feature flags. `openvlsi-cli doctor` includes the same `build_targets` object
under `build` and prints a `Build targets:` line with `--text`.

### Project trust

`project-trust` stores the package name in `project.ovpro` so procedural
layouts in that project may execute the package's device generators without
setting `OPENVLSI_ALLOW_PACKAGE_CODE`. Pass `untrusted` to remove the entry.

### Save safety

Project metadata and sidecar writes are atomic and guarded by a project lock
and revision check. A CLI process that loaded an older revision fails with
`project.changed` instead of overwriting a newer save from another process.

### Diagnostics

`doctor [project] [--probe] [--text] [--strict] [--require <capability>]`
reports external tools, capability readiness, Python, ngspice, installed PDKs,
simulation model files, and Liberty timing libraries. `tools` lists ngspice
(executable and shared library), the Python interpreter, the report runner,
iverilog, vvp, yosys, klayout, openvlsi-openroad, and openroad with
`found`/`path`/`version`/`purpose`/`capabilities`. `capabilities` maps each
capability (`simulation_spice`, `simulation_digital`, `simulation_mixed`,
`implementation_openroad`, `implementation_synthesis`, `layout_gds`,
`implementation_python`) to `{ready, missing}`; `warnings`, `blocked_reasons`,
and a readable `summary` explain what is missing. `report_runner` is null when
the script is unavailable and `report_runner_available` is the matching
boolean. `ok` keeps its existing meaning: the Python interpreter, report
runner, and either the ngspice executable or shared library are available.
`pdks_ready` means at least one installed PDK is ready; `all_pdks_ready` means
every installed PDK is ready. Passing a project makes `doctor` fail when a PDK
used by the project is not simulation-ready (the hint is added to `warnings`
and `blocked_reasons`). `--probe` additionally runs a minimal transistor load
check. `--text` prints the readable summary instead of JSON. `--strict` exits
non-zero when any capability is blocked, and `--require <capability>` (repeatable)
exits non-zero when that capability is blocked or unknown. With `--require`, only
the requested capabilities govern the exit status (so a missing optional tool
elsewhere does not fail the gate); otherwise `doctor` exits `1` when `ok` is
false, and `--strict` additionally requires every capability to be ready.
`pdk-info` returns the recommended `.lib` line, sections, OSDI and
package/OpenVAF status, plus implementation readiness (`implementation_ready`,
`implementation_engine`, `implementation_stack`, `implementation_missing`);
its `--probe` flag runs the same simulation check.

## PDK setup

`openvlsi-cli doctor [project]` reports external tools/capabilities and installed
PDK packages, including whether each PDK is simulation-ready; `--strict` and
`--require <capability>` turn blocked capabilities into a non-zero exit status. `openvlsi-cli pdk-info <pdk> --probe` shows the exact package
model directory, section names, OSDI/OpenVAF status, recommended setup lines,
example device names, and runs a minimal transistor load check.

Simulation PDKs come from OpenVLSI packages only. Volare, CIEL, `PDK_ROOT`, `PDK`,
and global `~/.spiceinit` files are not used. Install a PDK package with
`openvlsi-pkg`; if it uses Verilog-A models, build the OSDI cache once:

```sh
openvlsi-cli pdk-build ihp-sg13g2
```

### PDK model layouts

PDKs use different ngspice layouts: IHP has `models/cornerMOSlv.lib`, Sky130 has
`sky130.lib.spice` at the ngspice root, and GF180 has `.ngspice` files at the
root. The probe handles all three:

- Sky130: `.option scale=1u` and `.lib ".../sky130.lib.spice" tt`; devices such
  as `sky130_fd_pr__nfet_01v8`.
- GF180: `.include ".../design.ngspice"` then
  `.lib ".../sm141064.ngspice" typical`; devices such as `nfet_03v3`.
- IHP SG13G2: `.lib ".../cornerMOSlv.lib" mos_tt`; devices such as
  `sg13_lv_nmos`. Do not `.include` `cornerMOSlv.lib`; its internal `.LIB`
  sections must be selected by a `.lib` call. PSP devices also need the
  package's OSDI models; `pdk-build` compiles them and OpenVLSI loads them
  explicitly for each simulation.

If `doctor` reports `pdk_ready: false`, install or build the OpenVLSI PDK package
before trying to simulate a transistor-level circuit.
