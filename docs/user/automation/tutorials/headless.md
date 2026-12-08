# Headless project and simulation

This tutorial builds the same RC low-pass filter as {doc}`/user/analog/tutorials/rc-filter`, but
entirely from the command line. Every command operates on the same project
model as the GUI, so you can open the result in the desktop application at any
point.

The commands below are verified with the `openvlsi-cli` shipped in this
repository. Use `--help` to list all commands.

## 1. Create the project

```sh
openvlsi-cli project-create ./rc-demo "RC demo"
openvlsi-cli project-info ./rc-demo
openvlsi-cli project-validate ./rc-demo
```

`project-create` writes the same project skeleton the GUI creates:
`project.ovpro`, `sch/`, `lay/`, `impl/`, `sim/`, `scripts/`, and `build/`.

If you omit the project path, OpenVLSI uses `OPENVLSI_PROJECT` or searches the
current directory and its parents for a single `project.ovpro`:

```sh
cd rc-demo
openvlsi-cli project-info
```

## 2. Add the schematic

Create a drawn schematic cell:

```sh
openvlsi-cli schematic-add-cell ./rc-demo rc_lowpass
```

Describe the circuit in `circuit.json`:

```json
{
  "components": [
    {"type": "voltage source", "name": "V1",
     "parameters": {"value": "PULSE(0 1 1n 1n 1n 10n 20n)"}},
    {"type": "resistor", "name": "R1", "parameters": {"resistance": "1k"}},
    {"type": "capacitor", "name": "C1", "parameters": {"capacitance": "1n"}}
  ],
  "nets": [
    {"name": "in", "pins": ["V1.+", "R1.1"]},
    {"name": "out", "pins": ["R1.2", "C1.1"]},
    {"name": "0", "pins": ["V1.-", "C1.2"]}
  ]
}
```

Add the circuit and validate it:

```sh
openvlsi-cli schematic-add-circuit ./rc-demo rc_lowpass circuit.json
openvlsi-cli schematic-validate ./rc-demo rc_lowpass
openvlsi-cli schematic-netlist ./rc-demo rc_lowpass
```

`schematic-validate` prints a JSON object with an `ok` flag and a
`diagnostics` array. The netlist shows the components and the `PULSE(...)`
source.

## 3. Run a transient simulation

```sh
openvlsi-cli simulation-add ./rc-demo rc_tran rc_lowpass transient 1u 1n 'v(out)'
openvlsi-cli simulation-run ./rc-demo rc_tran
openvlsi-cli simulation-trace ./rc-demo rc_tran 'v(out)' 2000
```

The arguments to `simulation-add` are: project, simulation name, schematic,
analysis, stop time, step, and captured signals. Keep the quotes around
`v(out)`.

`simulation-run` stores a run in the project and reports progress. `simulation-trace`
prints decimated time/value pairs; use a larger point count when you need the
full waveform.

To inspect stored runs:

```sh
openvlsi-cli simulation-list ./rc-demo
openvlsi-cli simulation-runs ./rc-demo
```

## 4. Add a layout

Create a Generic-PDK layout, a drawing layer, a rectangle, and a port:

```sh
openvlsi-cli layout-add-cell ./rc-demo rc_layout
openvlsi-cli layout-add-layer ./rc-demo M1 1 0
openvlsi-cli layout-add-rectangle ./rc-demo rc_layout M1 0 0 1000 1000
openvlsi-cli layout-add-port ./rc-demo rc_layout IN M1 0 0 200 200 \
  --direction input --side left
openvlsi-cli layout-list-ports ./rc-demo rc_layout
```

`layout-add-layer` prints the new layer id. Commands that take a layer accept
its name or id. The port options match the GUI: direction, side, net, label,
visibility, and lock state.

Export the layout:

```sh
openvlsi-cli layout-export-gds ./rc-demo rc_layout rc_layout.gds
openvlsi-cli layout-export-lef ./rc-demo rc_layout rc_layout.lef
```

DRC/LVS require a PDK with rules:

```sh
openvlsi-cli drc ./rc-demo rc_layout
openvlsi-cli lvs ./rc-demo rc_lowpass rc_layout
```

## 5. Inspect and diagnose

```sh
openvlsi-cli layout-info ./rc-demo rc_layout
openvlsi-cli layout-connectivity ./rc-demo rc_layout
openvlsi-cli doctor ./rc-demo
openvlsi-cli doctor ./rc-demo --probe
```

`doctor` checks the project, package dependencies, and optional external tools
(ngspice, Icarus, Graphviz, KLayout, OpenROAD helpers) and is the first command
to run when a stage fails unexpectedly.

## 6. Open the result in the GUI

```sh
openvlsi ./rc-demo
```

The desktop application opens the first schematic and layout. Use the same
project files from the CLI, Python API, or MCP server; there is no import step.

## Next

- {doc}`/user/automation/cli` — the complete command reference.
- {doc}`/user/automation/python` — the Python API.
- {doc}`/user/automation/agent-cookbook` — MCP and end-to-end agent examples.
- {doc}`/user/analog/tutorials/rc-filter` — the same circuit with the GUI.
