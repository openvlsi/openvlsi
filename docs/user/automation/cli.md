# openvlsi-cli

`openvlsi-cli` is the headless automation surface over the same `openvlsilib`
operations used by the GUI, Python bindings, and MCP server. Successful commands
print JSON to stdout; diagnostics and logs go to stderr.

## Common tasks

| Task | Command |
| --- | --- |
| Create a project | `openvlsi-cli project-create ./demo "Demo"` |
| Inspect or validate a project | `openvlsi-cli project-info ./demo` · `openvlsi-cli project-validate ./demo` |
| Diagnose the environment | `openvlsi-cli doctor ./demo --probe` |
| Create a schematic | `openvlsi-cli schematic-add-cell ./demo rc` |
| Add a circuit | `openvlsi-cli schematic-add-circuit ./demo rc circuit.json` |
| Validate or netlist | `openvlsi-cli schematic-validate ./demo rc` · `openvlsi-cli schematic-netlist ./demo rc` |
| Simulate | `openvlsi-cli simulation-add ./demo tran rc transient 1u 1n 'v(out)'` · `openvlsi-cli simulation-run ./demo tran` |
| Create a layout | `openvlsi-cli layout-add-cell ./demo top` |
| Export a layout | `openvlsi-cli layout-export-gds ./demo top top.gds` |
| Verify | `openvlsi-cli drc ./demo top` · `openvlsi-cli lvs ./demo rc top` |

## Command reference

| Area | Page | Covers |
| --- | --- | --- |
| Project, packages, diagnostics | {doc}`/user/automation/cli/project` | Project lifecycle, trust, batch operations, repair, doctor, PDKs |
| Schematic | {doc}`/user/automation/cli/schematic` | Cells, symbols, components, nets, parameters, SPICE and HDL import |
| Layout | {doc}`/user/automation/cli/layout` | Shapes, ports, nets, instances, procedural layouts, bindings, import/export |
| Simulation | {doc}`/user/automation/cli/simulation` | Analyses, corners, sweeps, measurements, graphs, simulation scripts |
| Verification | {doc}`/user/automation/cli/verification` | LVS, DRC, and PEX |
| Implementation | {doc}`/user/automation/cli/implementation` | RTL-to-GDS runs, OpenROAD/Yosys stages, GDS export, digital devices |

## Conventions

- Use `openvlsi-cli --help` for the dispatched command list, or
  `openvlsi-cli <command> --help` where supported.
- Commands that accept a project usually take either a project directory or a
  `project.ovpro` path. `project-info` can also use `OPENVLSI_PROJECT` or search
  the current directory and its parents.
- Coordinates are integer database units; time values accept SPICE suffixes such
  as `1u`, `100n`, and `2m`. Objects may be referenced by name or numeric id.
- Commands that mutate a project save automatically after success. Batch mode,
  repair, locks, and revision checks are described in the project reference.

## Tutorials

- {doc}`/user/automation/tutorials/headless` — create, simulate, and verify
  without the GUI.

```{toctree}
:maxdepth: 1
:hidden:

cli/project
cli/schematic
cli/layout
cli/simulation
cli/verification
cli/implementation
```
