# Schematic commands

Create, edit, wire, import, and validate drawn schematics, text SPICE cells, and SystemVerilog source cells. Return to {doc}`/user/automation/cli` for the command index.

## Commands

```sh
openvlsi-cli schematic-add-cell <project> <name> [pdk]
openvlsi-cli schematic-add-text <project> <name> [pdk] [spice-file]
openvlsi-cli schematic-add-text <project> <name> --pdk <pdk> --file <spice-file>
openvlsi-cli schematic-add-sv <project> <name> [pdk] [source-file]
openvlsi-cli schematic-set-text <project> <cell> [--kind text|systemverilog] [--source-path <path>] [--convert] <file|->
openvlsi-cli schematic-list <project>
openvlsi-cli schematic-info <project> <cell>
openvlsi-cli schematic-remove <project> <cell> [--dry-run] [--cascade]
openvlsi-cli schematic-add-symbol <project> <cell> <name> [source-cell] [--blank]
openvlsi-cli schematic-add-pin <project> <cell> <symbol> <name> [x] [y] [direction]
openvlsi-cli schematic-add-instance <project> <cell> <symbol> <name> <x> <y> [orientation]
openvlsi-cli schematic-add-component <project> <cell> <type> [name] [x] [y] [param=value ...]
openvlsi-cli schematic-list-symbols [pdk] [query]
openvlsi-cli schematic-add-circuit <project> <cell> <json-file|->
openvlsi-cli schematic-set-parameter <project> <cell> <instance> <name> <value>
openvlsi-cli schematic-set-cell-parameter <project> <cell> <name> <value>
openvlsi-cli schematic-remove-cell-parameter <project> <cell> <name>
openvlsi-cli schematic-add-net <project> <cell> <name> <pin> <pin> ... [--merge]
openvlsi-cli schematic-update-net <project> <cell> <net> [--name <name>] [--add <pin>]... [--remove <pin>]...
openvlsi-cli schematic-remove-net <project> <cell> <net>
openvlsi-cli schematic-merge-nets <project> <cell> <source-net> <target-net>
openvlsi-cli schematic-update-instance <project> <cell> <instance> [--x <x>] [--y <y>] [--orientation <orientation>]
openvlsi-cli schematic-remove-instances <project> <cell> <instance> ...
openvlsi-cli schematic-wrap <project> <cell> <instance> <instance> ... [--name <name>]
openvlsi-cli schematic-validate <project> <cell>
openvlsi-cli schematic-import-spice <project> <name> [--pdk <pdk>] [--mode text|drawn|auto] <file|->
openvlsi-cli schematic-hdl-ports <project> <cell>
openvlsi-cli schematic-add-hdl-instance <project> <cell> <source-cell> <name> <x> <y> [--flatten-buses]
openvlsi-cli schematic-add-spice-instance <project> <cell> <source-cell> <name> <x> <y>
openvlsi-cli schematic-validate-hierarchy <project> <cell>
openvlsi-cli schematic-netlist <project> <cell>   # includes the subcircuit port order
```

## References and nets

Cells, symbols, pins, and instances may be referenced by name or id. Pins can
use the `<instance>.<pin>` or `<symbol>.<pin>` form. `schematic-add-pin` adds a
pin to an existing symbol; direction accepts `left`, `right`, `up`, or `down`.
`schematic-add-instance` accepts an optional `r0`, `r90`, `r180`, `r270`, `mx`,
`my`, `m45`, or `m135` orientation. `schematic-add-net` rejects duplicate pin
conflicts with other nets unless `--merge` is passed; `schematic-update-net`,
`schematic-remove-net`, and `schematic-merge-nets` edit nets without deleting
instances. `schematic-update-instance` and `schematic-remove-instances` move,
reorient, or remove instances and detach removed pins from nets.
## Parameters

`schematic-set-parameter` creates or updates an instance parameter such as
`resistance`, `capacitance`, or a source `value`. `schematic-set-cell-parameter`
declares a parameter on the schematic cell itself; component values can then use
SPICE brace expressions, and hierarchical instances can override the value:

```sh
openvlsi-cli schematic-set-cell-parameter project divider R 1k
openvlsi-cli schematic-set-parameter project divider R1 resistance '{R}'
openvlsi-cli schematic-set-parameter project top X1 R 2k
```

The child subcircuit is emitted with `params: R=1k`, and the parent instance is
emitted as `X1 ... divider R=2k`. A top-level cell's parameters are emitted as
`.param` cards. `schematic-remove-cell-parameter` removes a declaration.
## Symbols and components

`schematic-add-symbol` loads
real artwork and pins for known library names (`RES`, `NMOS`, `VDD`, `GND`,
`IDC`, ...). Use `--blank` only for a custom symbol whose pins you will add with
`schematic-add-pin`.

`schematic-add-component` creates a primitive with a generated symbol and
returns its pin ids. `schematic-list-symbols` lists primitive and PDK symbols.
The generic `Ports` library includes `Input`, `Output`, and the bidirectional
`Pin`; add a pin with
`openvlsi-cli schematic-add-component project divider pin P1 0 0`, then connect its
`P1.PIN` pin to the desired net. `schematic-add-circuit` takes a JSON object such as
`{"components":[{"type":"resistor","name":"R1","parameters":{"resistance":"1k"}}],
"nets":[{"name":"out","pins":["R1.1","C1.1"]}]}`
and commits the whole circuit atomically. `schematic-validate` checks
connectivity, component values, PDK setup, and mixed-signal hierarchy.
## Wrapping hierarchy

`schematic-wrap` takes one or more instance names or ids, creates a child
schematic containing them, generates a hierarchical block symbol, and replaces
the selection with one block instance. Internal nets move into the child;
boundary nets become child port instances and matching block pins. The response
reports the child cell, generated symbol, parent instance, and port instance
ids. `--name` sets the child schematic name; an existing name gets a numeric
suffix.

## Import, edit, and removal

`schematic-import-spice` creates a text SPICE cell, or a drawn R/C/L/V/I/D
schematic with `--mode drawn`. `--mode auto` chooses drawn only when the source
is a flat supported netlist. Text imports retain parsed `.subckt` port and
parameter declarations, so the cell can be placed as a hierarchical block.
Relative `.include`, `.inc`, and `.lib` paths are resolved against the imported
file and emitted as absolute paths, so simulation and LVS do not depend on the
process working directory.
`schematic-add-spice-instance` generates a symbol from a text SPICE
subcircuit's ports and places it; instance parameters such as `R=2k` override
the subcircuit defaults. `schematic-add-symbol` with a text source cell uses the
same generated pins. `schematic-remove --dry-run` lists dependencies;
`--cascade` removes dependent simulations and hierarchical symbols too. A
blocked deletion prints `deleted: false` and exits with status `1`.
`schematic-set-text` replaces a text SPICE or SystemVerilog cell's source; use
`--convert` only for an empty drawn cell. A source cell cannot switch between
SPICE and SystemVerilog in place. Generated parent symbols are updated by pin
name, and removing a connected pin fails instead of silently changing
connectivity. `--source-path` retains the base path used by relative SPICE
includes.

`schematic-add-text` accepts either the positional `[pdk] [spice-file]` form or
the unambiguous `--pdk <pdk> --file <spice-file>` form. If a file path is passed
where the PDK is expected, the command accepts it as a file but warns that the
cell was stored with the generic PDK; pass `--pdk` to preserve the intended PDK.
The MCP equivalent is `schematic_create` with `kind: "text"` or
`schematic_create_text`.

## SystemVerilog and HDL instances

`schematic-add-sv` creates a SystemVerilog source cell. The optional file is stored as its source; without a
file, OpenVLSI inserts a small digital block template. `schematic-info` and
`schematic-list` report the `systemverilog` flag for these cells.
`schematic-info` also includes each cell's `parameters` array and every
instance's `parameters` array, including hierarchical block overrides.

`schematic-hdl-ports` parses a SystemVerilog cell and returns its module name,
port directions, and widths. `schematic-add-hdl-instance` generates a symbol
whose pins match those ports and places it in a drawn schematic; use
`schematic-add-net` with names such as `U1.in` and `U1.out` to wire it.
`schematic-validate-hierarchy` checks the resulting hierarchy, port mapping,
nets, buses, and mixed-signal support before simulation.

A pure SPICE netlist rejects hierarchical SystemVerilog blocks with an explicit
error instead of silently skipping them. Use mixed-signal simulation for drawn
schematics that contain HDL instances; HDL blocks nested inside drawn subcells
are flattened into scoped nodes during mixed-signal planning.
