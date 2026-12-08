# First schematic and transient simulation

This tutorial builds a resistor–capacitor low-pass filter in the schematic
editor and runs a transient simulation. It uses only the built-in Generic PDK,
so no package installation is required.

You will end up with a schematic like this:

```{figure} /_static/tutorials/first-schematic.png
:alt: RC low-pass filter in the OpenVLSI A/MS Schematic editor
:width: 100%
:align: center

The finished RC low-pass filter in the A/MS Schematic editor.
```

## 1. Create a project

1. Start `openvlsi`.
2. On the startup view choose **Create Project**, or use **File → New Project**.
3. Enter a project name such as `rc-demo` and choose an empty project folder.
4. Leave **Create project folder** enabled if you want OpenVLSI to create
   the project directory for you.
5. Confirm the dialog. OpenVLSI creates `project.ovpro`, `sch/`, `lay/`,
   `impl/`, `sim/`, `scripts/`, `build/`, `.gitignore`, and `AGENTS.md`.

## 2. Create the schematic

1. Open the **A/MS Schematic** document tab.
2. In the **Hierarchy** panel, open the **+** menu and choose **Schematic**.
3. Name the cell `rc_lowpass` and keep the **Generic** PDK.

The new schematic opens in the canvas and appears under **Hierarchy**.

## 3. Place the parts

Place three symbols from the device browser. You can use the toolbar
**Place Device** button, press `P`, or use the direct shortcuts.

| Part | Shortcut | Where to find it | Value to set |
| --- | --- | --- | --- |
| Voltage source `V1` | use **Place Device** | **Sources** category | `value` = `PULSE(0 1 1n 1n 1n 10n 20n)` |
| Resistor `R1` | `R` | **Passive** category | `resistance` = `1k` |
| Capacitor `C1` | `C` | **Passive** category | `capacitance` = `1n` |
| Ground | `G` | **Power** category | — |

Place them roughly left to right, leaving room for wires. Do not worry about
coordinates: everything snaps to the grid.

To change a value, select the symbol and edit the matching row in the
**Properties** panel on the right. The voltage source uses the raw SPICE
`value` parameter so the pulse waveform is emitted verbatim. Alternatively set
`voltage` to `1` for a constant DC source.

## 4. Wire the circuit

1. Hover a pin until it highlights.
2. Press and drag from that pin to the target pin.
3. Release when the target pin highlights. OpenVLSI creates a routed wire and
   merges the two pins into one net.

Make these connections:

- `V1.+` → `R1.1` (the input node)
- `R1.2` → `C1.1` (the output node)
- `V1.-` → ground
- `C1.2` → ground

Joining the two ground pins with a wire merges them into the same `0` net.
If you make a mistake, select the wire and press `Del`; undo is available with
the normal **Edit → Undo** command.

## 5. Validate the schematic

Open the **A/MS Simulation** tab and use **Build Netlist**, or run:

```sh
openvlsi-cli schematic-validate ./rc-demo rc_lowpass
openvlsi-cli schematic-netlist ./rc-demo rc_lowpass
```

Validation should report no diagnostics. The netlist should contain `V1`,
`R1`, and `C1`, with `PULSE(...)` on the source.

## 6. Add the simulation

1. In the **A/MS Simulation** tab, open the **+** menu and choose
   **Add Simulation…**.
2. Name it `rc_tran`.
3. Select `rc_tran` in the simulation tree.
4. In the form on the right set:
   - **Schematic**: `rc_lowpass`
   - **Simulator**: `ngspice`
   - **Analysis**: `Transient`
   - **Stop time / end**: `0.000001` (1 µs)
   - **Step / increment**: `0.000000001` (1 ns)
   - **Signals to capture**: `v(out)`

The signal field accepts comma-separated expressions. You can also press the
small picker button next to it and click the output wire in the schematic; the
editor inserts the net name for you.

## 7. Run and inspect the waveform

1. Press **Run Simulation** (or `F6`).
2. Watch the **Jobs** dock. The run reports progress and finishes with the
   transient analysis result.
3. Select the **Graph 1** tab. Add `v(out)` to the Y signals if it is not shown
   yet.

Use the plot controls to inspect the result:

- drag to pan; wheel zooms the time axis; Ctrl+wheel zooms both axes;
- double-click inside the plot to reset the zoom;
- click once to place cursor A and Shift+click for cursor B;
- the readout shows each trace value and the A/B delta.

The capacitor charges through the resistor, so `v(out)` approaches 1 V with the
expected exponential shape.

## 8. Save and continue

Use **Ctrl+S** to save the current schematic, or **Ctrl+Shift+S** to save the
whole project. The tab loses its unsaved marker.

## Check your work from the CLI

The same circuit can be created headlessly. This is also a compact check that
the project was written correctly:

```sh
openvlsi-cli project-create ./rc-demo-headless "RC demo"
openvlsi-cli schematic-add-cell ./rc-demo-headless rc_lowpass
openvlsi-cli schematic-add-circuit ./rc-demo-headless rc_lowpass circuit.json
openvlsi-cli schematic-validate ./rc-demo-headless rc_lowpass
openvlsi-cli simulation-add ./rc-demo-headless rc_tran rc_lowpass transient 1u 1n 'v(out)'
openvlsi-cli simulation-run ./rc-demo-headless rc_tran
openvlsi-cli simulation-trace ./rc-demo-headless rc_tran 'v(out)' 2000
```

`circuit.json` is the same circuit expressed as components and nets:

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

Note the quotes around `v(out)`: parentheses are shell metacharacters.

## Next

- {doc}`hierarchy` — wrap a circuit into a reusable symbol.
- {doc}`layout` — draw a layout and plan devices from the schematic.
- {doc}`/user/analog/simulation` — analyses, corners, measurements, and stored runs.
