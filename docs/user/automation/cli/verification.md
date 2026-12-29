# Verification commands

Compare layouts and schematics with LVS, run DRC decks, and extract PEX netlists. Return to {doc}`/user/automation/cli` for the command index.

## Commands

```sh
openvlsi-cli lvs <project> <schematic> <layout>
openvlsi-cli lvs-auto <project> <layout>
openvlsi-cli pex <project> <layout> [schematic-name]
openvlsi-cli drc <project> <layout> [--no-flatten] [--output <dir>] [--suite <name>] \
  [--top-cell <name>] [--timeout <seconds>]
```

## LVS

`lvs` compares a schematic against a layout and prints the LVS report as JSON.
The schematic may be drawn, text SPICE, or a structural SystemVerilog source
cell. Parsed SPICE subcircuits and `.include`/`.lib` files are flattened
recursively with parameter defaults applied. Gate-level SystemVerilog module
instances and primitives are compared device by device; behavioral RTL is
rejected instead of being compared as ports only. `lvs-auto` infers the
schematic from planned-device links, then prefers a `<layout>_lvs`,
`<layout>_dut`, or `<layout>_layout` cell before a plain name match, so a
testbench named after the block does not hide its DUT view.
Both commands exit with status `0` for a match and `1` when the report contains
errors or warnings. The comparison covers device presence, reference names,
device types, shared device parameters including parameters missing from the
layout, net topology, and top-level ports. The report also contains `devices`,
`nets`, and `ports` correspondence arrays with match methods (`linked`, `name`,
`topology`), typed object references, layout bounds, parameter comparisons, and
per-terminal net mappings. Mismatches include `schematic_ref`, `layout_ref`,
`hint`, and up to three candidate objects to make debugging easier.
Device matching expands `m=` multiplicity and falls back to topology when names
change. Port results include direction and net status. The JSON report includes
`summary`, `ports_matched`, and the `missing-port`, `extra-port`,
`port-direction`, and `port-net` mismatch categories.

## DRC

`drc` exports the layout to a temporary GDS and runs the DRC deck declared by
the layout's PDK package. A package `technology/drc.json` can select a KLayout
deck or a gdscheck process; SKY130 resolves the SkyWater KLayout deck from
`$PDK_ROOT`, `$SKY130_ROOT`, or Volare. `--engine klayout|gdscheck` and
`--deck <path>` override the package deck, and `--suite` selects a named deck
variant when the package declares one. The work directory defaults to
`build/drc/<layout>/` and contains `layout.gds`, `drc.lyrdb`, and `drc.log`.
The JSON result reports `engine`, `deck`, `suite`, and normalized violations.
The command exits with status `1` when the report cannot be produced, when the
deck process times out, crashes, or exits nonzero without a clean report, or
when the report contains error-severity violations. A truncated report database
is rejected; warnings alone keep status `0`.

## PEX

`pex` extracts placed device-library instances, PDK-rule polygon devices, and
first-order per-net resistance and capacitance from layout geometry, then
creates or updates a text SPICE schematic in the project hierarchy. Net
resistance is an effective value from a series/parallel conductor graph;
parallel wires and via arrays at one location combine instead of adding in
series. Capacitance remains a lumped area/perimeter estimate to ground. Polygon
device rules come from the installed package's `technology/extraction.json`.
When no layout devices are recognized it falls back to the inferred source
schematic device netlist. The report JSON includes the layout and schematic ids,
per-net area, perimeter, resistance, capacitance, extracted devices, and the
complete generated SPICE source. An optional third argument overrides the
generated cell name.
