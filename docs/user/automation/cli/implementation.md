# Implementation commands

Manage RTL-to-GDS implementation runs, OpenROAD/Yosys stages, generated artifacts, GDS export, and digital device import. Return to {doc}`/user/automation/cli` for the command index.

## Commands

`implementation-*` commands manage RTL-to-GDS runs. A run stores its configured
top module, PDK, stack, RTL sources, constraints, and physical policy in
`impl/*.ovimpl`; generated configuration and stage scripts are written under
`build/impl/<run>/`.

```sh
openvlsi-cli implementation-create <project> <name> --top <module> --pdk <pdk> \
  [--stack <stack>] [--source <file>]... [--source-cell <cell>]... \
  [--sdc <file>] [--std-cell-lib <name>] [--corner <corner>] \
  [--utilization <value>] [--aspect-ratio <value>] \
  [--placement-density <value>] [--threads <n>] [--backend <name>] \
  [--die-area x,y,w,h] [--core-area x,y,w,h] [--site <name>] \
  [--io-horizontal-layers <a,b>] [--io-vertical-layers <a,b>] \
  [--macro cell,x,y[,orientation]]... [--clear-macros] [--pin <pin>,<side>]... [--clear-pins] \
  [--timing-driven] [--routability-driven] [--no-cts] \
  [--cts-root-buffer <cell>] [--cts-buffers <a,b>] \
  [--routing-min-layer <layer>] [--routing-max-layer <layer>] [--no-antenna-repair] \
  [--seed <n>] [--timeout <seconds>]
openvlsi-cli implementation-update <project> <run> [--from <stage>] [implementation options]
openvlsi-cli implementation-list <project>
openvlsi-cli implementation-status <project> <run>
openvlsi-cli implementation-top-level-pins <project> <run>
openvlsi-cli implementation-prepare <project> <run>
openvlsi-cli implementation-run <project> <run> [--from <stage>] [--to <stage>] [--timeout <seconds>] [--verbose]
openvlsi-cli implementation-map <project> <run> [--output <path>] [--verbose]
openvlsi-cli implementation-log <project> <run> [--stage <stage>] [--tail <lines>]
openvlsi-cli implementation-cancel <project> <run>
openvlsi-cli implementation-import <project> <run> [--layout-name <name>] [--replace]
openvlsi-cli implementation-export-gds <project> <run> [--output <path>]
openvlsi-cli implementation-toolchain
openvlsi-cli implementation-delete <project> <run> [--purge] [--dry-run]
```

## Run configuration

`implementation-create` resolves the package default stack when `--stack` is
omitted. `--source-cell` refers to an existing SystemVerilog source cell in the
project; `--source` refers to an external Verilog/SystemVerilog file.
`--utilization` is a fraction of the core area (`0.5` means 50%).
`--die-area` and `--core-area` take `x,y,width,height` in database units;
## Floorplan inputs: macros and pins

`--macro cell,x,y[,orientation]` places an instance of a macro cell at fixed
coordinates in database units and may be repeated; `--clear-macros` removes all
configured macro placements. Macro options append in command-line order, which
is significant because floorplan fixes macros in configuration order. When
both `--clear-macros` and `--macro` are provided, existing placements are
cleared first regardless of option order, then the supplied macros are appended
in option order. The optional orientation defaults to `r0` and accepts `r0`,
`r90`, `r180`, `r270`, `mx`, `my`, `mx90`, or `my90` case-insensitively (the
stored value is kept as entered). Empty cell names, duplicate macro cells, and
unsupported orientations are rejected with diagnostic code
`implementation.macro`. During floorplan the native OpenROAD
backend fixes each macro instance at the requested location (DEF status
`FIXED`) after pin placement, in configuration order; placement and later
stages retain the fixed macro. `scripts/01-floorplan.tcl` emits `place_macro`
commands with canonical OpenROAD orientation names and `-exact` so OpenROAD
places each macro at the requested location and orientation without snapping.
The native backend does not run OpenROAD's Tcl core-bounds (MPL 34) or overlap
(MPL 41) validation, so the Tcl script is an artifact for inspection and manual
runs rather than strict parity with the native engine. A configured cell that
is not a macro instance in the top module fails floorplan with an error naming
the cell. `--pin` assigns a top-level pin to a side
(`left`, `right`, `top`, or `bottom`) and may be repeated. CLI pin options
merge into the run: `--clear-pins` removes all configured pin placements first,
then each `--pin` updates an existing pin's side in place (keeping its position
within that side) or appends a new pin; repeated `--pin` options for the same
pin are last-wins. Pin placements are stored in the run's `pins` array and
guide IO pin placement during floorplan. Stored placements are canonicalized
to side order `left`, `right`, `top`, `bottom`, keeping the supplied order
within each side: order within a side is the placement order and is
significant, while cross-side option order does not matter. When both
`--clear-pins` and `--pin` are provided, existing placements are cleared before
the supplied pins are applied, regardless of option order. Empty pin names,
invalid sides, and duplicate stored pins are rejected with the
`implementation.pin` diagnostic. Pin and macro placements are floorplan inputs,
so when updating an existing run pass `--from floorplan` (or an earlier stage)
if any pin or macro placement changed. `implementation-update` edits an existing
run and invalidates `--from` (default `elaboration`) and every later stage. 

## Generated files

Run `implementation-prepare` to inspect the resolved platform, copied RTL, and
generated scripts without executing an external tool. The preparation
generates:

- `scripts/00-synth.ys` for Yosys synthesis;
- `scripts/01-techmap.ys` for technology mapping (`implementation-map`);
- `scripts/01-floorplan.tcl`;
- `scripts/02-place.tcl`;
- `scripts/03-cts.tcl`;
- `scripts/04-route.tcl`;
- `scripts/05-final.tcl`.

## Running stages

`implementation-run` executes Yosys synthesis and then runs every physical
stage through the required `openvlsi-openroad` helper (next to `openvlsi-cli`, or set
through `OPENVLSI_OPENROAD_HELPER`), which uses the OpenROAD C++ APIs instead of
generated Tcl. The Tcl stage scripts are still written for inspection, but they
are not executed. The same helper provides read-only ODB tooling (`openvlsi-openroad
odb-info`, `openvlsi-openroad odb-preview`) and native heat-map CSV export
(`openvlsi-openroad heatmap --kind placement|routing|power|pin|rudy|irdrop`). It is
built with `xmake build openvlsi-openroad` (also pulled in by `openvlsi`, `openvlsi-cli`, and
`openvlsi-mcp` on Linux and macOS) from the pinned OpenROAD/OpenSTA revisions; use
`scripts/build-openvlsi-openroad.sh --sdk-install <prefix>` for an SDK install. See
`openroad_sdk/README.md`. The helper is enabled by default on Linux and macOS; the
pinned upstream does not support native Windows builds, so Windows builds default
to `--openroad=n`, which leaves the physical implementation commands unavailable
but keeps schematics, layout editing, simulation, packages, and MCP fully
functional. A compatible Windows helper can be supplied with
`OPENVLSI_OPENROAD_HELPER`. Yosys synthesis is technology-independent and writes
the generic `synth/1_synth.v` netlist. `implementation-map` then maps it to the platform
standard cells with `dfflibmap`/`abc`, writes `synth/2_tech_map.v`, records
`logs/01-techmap.log` and `scripts/01-techmap.ys`, and copies the result to
`--output` when provided. Floorplan consumes `synth/2_tech_map.v`; if the mapped
netlist is missing when the floorplan stage starts, `implementation-run` maps it
automatically after a successful synthesis, so a full run does not require a
separate manual export. Re-running synthesis deletes the
stale mapped netlist. When Graphviz (`dot`) is available, Yosys also writes
`reports/elaboration.svg` and `reports/synthesis.svg`. Each stage records
start/finish timestamps, status, merged log, artifact paths, and OpenROAD
`-metrics` JSON. Yosys statistics are stored as
`synth.cells`, `synth.wires`, `synth.chip_area_um2`, and related keys. A failed stage
keeps the preceding ODB checkpoint intact, and rerunning from a stage resets
only that stage and the stages after it.

## GDS export

After `final`, OpenVLSI attempts to stream `def/6_final.def` plus the platform
standard-cell GDS decks to `final/6_final.gds` with KLayout. Package stacks can
declare a merged `gds` file and a `layer_map` that maps LEF/DEF layer names to
the PDK's real GDS numbers; OpenROAD-flow-scripts platform fallbacks discover
`gds/*.gds` automatically. If the map is omitted, KLayout assigns sequential
numbers to DEF layers instead of the PDK numbering. If KLayout or standard-cell
GDS decks are missing, the final stage still succeeds and records a warning. Use
`implementation-export-gds` to rerun or redirect the export explicitly.

## Logs and cancellation

`--from` defaults to `synthesis`, `--to` defaults to `final`, and `--timeout`
sets the per-stage timeout. HDL runs may start at `elaboration`; when Graphviz
is available that stage writes `reports/elaboration.svg`. Ctrl-C cancels the
child process group and records the stage as cancelled. From another terminal, `implementation-cancel` reads the
PID recorded under `build/impl/<run>/run.pid` and sends SIGTERM after checking
that the process is OpenROAD or Yosys.

`implementation-log` prints the bounded merged log for one stage; `--tail` keeps
only the last N lines.

## Importing a digital device

`implementation-import` looks for a final GDS/OASIS stream
(`final/6_final.gds`, `.gdsii`, `.oas`, or `.oasis`) and flattens it into a
read-only **digital device** cell. When the run has a DEF checkpoint, its
top-level pins and pin nets are copied onto the device so layouts can place and
route to them. The device appears under Layout > Devices > Digital; create a
layout and place instances of it. No top-level layout is created. Missing
streams are an error; run `implementation-export-gds` or complete the final
stage first. `--layout-name` names the device and `--replace` updates the
previously imported device instead of creating another cell. The JSON response
reports the imported shape, port, net, and instance counts plus any pin
extraction warnings.

## Toolchain and top-level pins

`implementation-toolchain` reports the resolved `openroad`, `yosys`, and
`klayout` executables. Set `OPENVLSI_OPENROAD`, `OPENVLSI_YOSYS`, or `OPENVLSI_KLAYOUT` to
override discovery.

`implementation-top-level-pins <project> <run>` prints the run's resolved
top-level pin names as `{"ok": true, "pins": ["clk", "bus[0]", "bus[1]",
"done"], "error": ""}` without modifying or saving the project. Pin names come
from the mapped netlist when present, otherwise prepared RTL under
`build/impl/<run>/rtl`, otherwise the configured `--source` files, otherwise
`--source-cell` SystemVerilog text. Multi-bit ports are flattened to `name[0]`,
`name[1]`, ... in declaration order. When no source can be read or parsed,
`ok` is `false`, `pins` is empty, and `error` explains why; an unknown run is
an argument error.

## OpenROAD-flow-scripts defaults

When a package declares `[pdk.implementation.orfs]`, OpenVLSI resolves missing LEF,
Liberty, site, IO-layer, routing, and OpenRCX rule defaults from
`OPENROAD_FLOW_SCRIPTS`/`OPENVLSI_OPENROAD_FLOW_SCRIPTS`. The helper falls back to
`$HOME/repositories/OpenROAD-flow-scripts` for local development.
