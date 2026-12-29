# Layout commands

Create and edit layouts, manage ports, nets, instances, procedural layouts, schematic links, and layout interchange. Return to {doc}`/user/automation/cli` for the command index.

## Commands

Layouts are bound to one PDK and one stack variant. Pass the stack as the last
argument when the package declares `[[pdk.stack]]` entries; omitting it selects
the package's `default_stack`. `layout-list` and `layout-info` include the
resolved `stack` field, and `layout-info` also reports it for procedural
layouts. A layout instance whose child uses a different PDK or stack is
rejected.

```sh
openvlsi-cli layout-add-cell <project> <name> [pdk] [stack]
openvlsi-cli layout-add-procedural <project> <name> [pdk] [script-file] [stack]
openvlsi-cli layout-regenerate <project> <procedural> [timeout-seconds]
openvlsi-cli layout-set-parameter <project> <procedural> <name> <value>
openvlsi-cli layout-create-from-schematic <project> <schematic> [layout-name]
openvlsi-cli layout-list <project>
openvlsi-cli layout-info <project> <cell|procedural>
openvlsi-cli layout-review <project> <procedural> [--min-utilization <v>] [--max-gap-um <v>] [--require-composition] [--require-plan]
openvlsi-cli layout-get-script <project> <procedural>
openvlsi-cli layout-set-script <project> <procedural> <script-file|->
openvlsi-cli layout-remove <project> <cell|procedural> [--dry-run]
openvlsi-cli layout-add-layer <project> <name> <number> [datatype]
openvlsi-cli layout-add-rectangle <project> <cell> <layer> <x> <y> <width> <height>
openvlsi-cli layout-add-text <project> <cell> <layer> <x> <y> <text> [height]
openvlsi-cli layout-add-polygon <project> <cell> <layer> <x,y> <x,y> <x,y> ...
openvlsi-cli layout-add-port <project> <cell> <name> <layer> <x> <y> <width> <height> [port options]
openvlsi-cli layout-list-ports <project> <cell>
openvlsi-cli layout-update-port <project> <cell> <port> [port options]
openvlsi-cli layout-remove-port <project> <cell> <port>
openvlsi-cli layout-add-net <project> <cell> <name>
openvlsi-cli layout-assign-port-net <project> <cell> <port> <net|none>
openvlsi-cli layout-add-instance <project> <parent> <child> <name> <x> <y> [orientation]
openvlsi-cli layout-duplicate <project> <cell> <shape> <shape> ... [--dx <n>] [--dy <n>]
openvlsi-cli layout-array <project> <cell> <shape> <shape> ... --rows <n> --columns <n> [--x-pitch <n>] [--y-pitch <n>]
openvlsi-cli layout-arrange <project> <cell> <operation> <shape> <shape> ...
openvlsi-cli layout-bind-device <project> <layout> <layout-device> <schematic> <schematic-device>
openvlsi-cli layout-unbind-device <project> <layout> <layout-device>
openvlsi-cli layout-device-links <project> <layout> [--schematic <schematic>]
openvlsi-cli layout-link-schematic <project> <layout> <schematic>
openvlsi-cli layout-unlink-schematic <project> <layout>
openvlsi-cli layout-connectivity <project> <cell>
openvlsi-cli layout-export-gds <project> <cell> <output.gds|oas> [--flatten]
openvlsi-cli layout-export-lef <project> <cell> <output.lef>
openvlsi-cli layout-export-def <project> <cell> <output.def>
openvlsi-cli layout-import-gds <input.gds|oas> <project> [port-label-layer] [--top-cell <name>] [--force]
openvlsi-cli layout-import-lef <input.lef> <project> [--force]
openvlsi-cli layout-import-def <input.def> <project> [--force]
```

## Ports

Port options are `--direction input|output|inout|power|ground`, `--side
left|right|top|bottom`, `--net <name-or-id>`, `--label <text>`, `--hidden`,
`--locked`, and for updates `--layer`, `--unlocked`, `--visible`, `--name`, `--x`, `--y`,
`--width`, and `--height`. A port layer cannot be cleared. Coordinates are integer database units.

## Shape editing

`layout-duplicate` copies shapes by name or id. Path copies retain their
centerline, per-segment layers and widths, and point vias; automatically routed
copies become standalone paths. Without offsets it places the copies one
selection width plus one grid step to the right. `layout-array` repeats the
selected shapes by row and column pitch, defaulting each pitch to the selection
extent plus one grid step. `layout-arrange` accepts `left`, `right`, `top`,
`bottom`, `center-horizontal`, `center-vertical`, `distribute-horizontal`, or
`distribute-vertical`. These operations are also available in the GUI and
Python, and are transactional when invoked through the CLI session.

## Schematic links and bindings

`layout-device-links` lists the authored schematic-to-layout device links in a
layout cell. A link may be `stale` when its schematic instance no longer exists,
or `duplicate` when another device of the same kind in the cell points at the
same schematic instance. `layout-bind-device` sets the link of a planned device
or placed layout instance; `layout-unbind-device` clears it. Bind is a normal
transaction and is undoable. The layout device argument accepts a name or id;
use `instance:<name>` or `planned:<name>` when both kinds share a name. Bindings
must target a real schematic device: input/output/pin symbols and supply or
ground instances are rejected.

`layout-link-schematic` associates an existing layout cell with an existing
schematic cell. This is a cell-level link, separate from per-device bindings.
LVS and `lvs-auto` prefer it over name matching and planned-device inference,
and the GUI shows the linked schematic in the layout hierarchy tooltip.
`layout-unlink-schematic` removes it. The link is persisted in the `.ovlay`
cell file.

## Procedural layouts and removal

`layout-get-script` and `layout-set-script` read and replace a procedural
layout's Python source without regenerating it. `layout-remove` accepts either
a static layout cell or a procedural layout; removing a procedural layout also
removes its generated static child. Removal is blocked when instances reference
the layout, and library cells cannot be removed. `--dry-run` reports the
references and blocking reason. `layout-add-procedural` generates the default script or the supplied
script immediately and reports `generated`, `generation_error`, and
`needs_regeneration`. `layout-regenerate` reruns an existing script and returns
structured `layout_quality`, `layout_plan`, and `layout_review` objects; the
generated child is read-only and `layout-info` reports the same metadata,
generation hashes, parameter values, and stale state. `layout-review` applies
optional utilization, row-gap, composition, and plan checks to that stored
metadata without regenerating the layout. `layout-set-parameter` edits a
declared parameter without regenerating. 

## Export, import, and connectivity

`layout-export-gds` projects each
visible port as a boundary plus a TEXT label on the OpenVLSI annotation stream layer
when the port has no process-layer hint, and preserves reachable cell hierarchy
by default; `--flatten` writes one structure instead. The output extension selects
GDSII (`.gds`/`.gdsii`) or OASIS (`.oas`/`.oasis`); both are written natively
without KLayout or an intermediate file. The response reports the exported
`top_cell` name for external DRC/P&R tools. `layout-connectivity` merges objects assigned to the same layout
net and geometry that overlaps or touches on the same layer; via and contact
layers also connect overlapping layers, and ports connect on their associated
layers. Resistor bodies marked with a `*.res`
purpose layer (or identified by planned-device metadata) are excluded from
geometric net merging so their terminals do not alias. When other unlabeled
geometry joins two explicitly named nets, the group keeps the first name and
lists the rest under `aliases` instead of dropping them.
`layout-export-lef` and `layout-export-def` write minimal port metadata for
place-and-route exchange.
`layout-import-gds` creates a new project from GDSII or OASIS and preserves
structures as layout cells with instances. When a port-label layer is given,
matching TEXT records become ports on their containing cells. `--top-cell`
selects a specific top structure; otherwise the last unreferenced structure is
used. The JSON response includes `top_cell` and any import `warnings`.
`layout-import-lef` and `layout-import-def` create a new project from a macro or
design's ports and nets. All three import commands refuse to replace an existing
project unless `--force` is passed.
