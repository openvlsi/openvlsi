# Analog simulation

This page covers analog SPICE simulation. Digital testbenches use
{doc}`/user/digital/testbenches`; mixed-signal co-simulation is described in
{doc}`/user/mixed-signal/simulation`.

```{figure} /_static/tutorials/simulation-panel.png
:alt: A/MS Simulation workspace
:width: 100%
:align: center

The A/MS Simulation tab. Select a simulation to edit its form; run it with
**Run Simulation** or `F6`.
```

## Quick start

1. Open **A/MS Simulation** and choose **+ → Add Simulation…**.
2. Select the simulation and set:
   - **Schematic** — a drawn schematic or text SPICE cell.
   - **Simulator** — `ngspice`.
   - **Analysis** — transient, DC, AC, operating point, noise, or transfer
     function.
   - **Stop time / end** and **Step / increment** (values in seconds).
   - **Signals to capture** — `v(out), v(in)`, or use the picker button to click
     a node or wire in the schematic.
3. Press **Run Simulation** (`F6`). Progress appears in **Jobs**.
4. Select a graph tab. Drag to pan, wheel to zoom, double-click to reset, click
   for cursor A and Shift+click for cursor B.

A drawn schematic keeps the build-then-run flow. Text SPICE cells run directly
without a separate **Build Netlist** step.

## Analyses

| Analysis | Axis | Main fields |
| --- | --- | --- |
| Transient | time | start (optional), stop, step, initial conditions |
| DC sweep | source value | source, start, stop, step |
| AC sweep | frequency | variation (`dec`/`oct`/`lin`), points, start, stop |
| Operating point | — | captured signals; scalar results |
| Noise | frequency | output/input node, variation, points, start, stop |
| Transfer function | — | output node, input source; transfer/impedance scalars |

All analyses accept temperature, model section, `.param` values, and source
overrides. AC results include magnitude traces and `<signal>.phase` traces in
degrees. Noise results include input/output spectra and scalar totals.

## Corners, sweeps, and Monte Carlo

Use **Experiment Setup…** next to **Run Simulation**, or the CLI:

```sh
openvlsi-cli simulation-configure project sim --analysis ac \
  --ac-points 20 --ac-start 1 --ac-stop 1e8 --signals out,in
openvlsi-cli simulation-corner-defaults project sim
openvlsi-cli simulation-corner-add project sim ff --section ff \
  --temperature 85 --supply V1=1.1
openvlsi-cli simulation-sweep-add project sim temperature 27 85
openvlsi-cli simulation-monte-carlo project sim --samples 50 \
  --temperature-sigma 5 --supply-sigma-percent 5 --supply-nominal 1.8
openvlsi-cli simulation-experiment project sim
```

- **Corners** set a model section, temperature, source overrides, and `.param`
  values. Default corner names come from the active PDK.
- **Sweeps** expand one or more axes as a Cartesian product. `temperature`,
  `amplitude`, and `time_constant` map to analysis fields; `supply` and
  `source.<name>` set source overrides; other names become `.param` values.
- **Monte Carlo** samples temperature, a supply source, and parameter
  percentages with a deterministic seed.

Each variant is stored with its corner, sample index, parameters, traces, and
measurements. Disable storage with `--no-store` when you only need the result in
memory.

## Measurements

Measurements are evaluated after every run and stored on the result.

| Metric | Traces | Unit |
| --- | --- | --- |
| `gain` | AC output and input magnitude | dB (AC) or V/V |
| `bandwidth` | AC output/input magnitude | Hz |
| `phase_margin` | AC magnitude and `.phase` traces | degrees |
| `slew_rate` | transient signal | V/s |
| `settling_time` | transient signal | s |
| `power` | current/power trace | W |

```sh
openvlsi-cli simulation-measure-add project sim gain gain --signal out --input in
openvlsi-cli simulation-measure-add project sim settling settling_time \
  --signal out --tolerance 0.02
openvlsi-cli simulation-measure project sim
```

## Stored runs and graphs

Each successful run is stored under `build/simulations` unless disabled. A graph
is a view over a run: it chooses an x axis and one or more y signals, and can
apply axis limits, derived traces, FFT, overlays, and markers. These settings
never change the simulation parameters or the stored samples.

| Graph setting | Meaning |
| --- | --- |
| `view` | linear, dB magnitude, or phase |
| `fft` | frequency view with window and point count |
| `derived_traces` | expressions such as `out - in`, `db(out)`, `derivative(i(v1))` |
| `overlays` | other stored runs on the same plot |
| `markers` | persistent point annotations |
| `show_measurements` | draw measurement values in the frame |

Expressions support `+ - * /`, parentheses, and `abs`, `sqrt`, `exp`, `ln`,
`log10`, `db`, `mag`, `phase`, `derivative`, `integral`, `min`, and `max`.
Names are case-insensitive and accept a bare node or `v(node)`.

```sh
openvlsi-cli simulation-graph-update project sim graph1 --view db \
  --derived "ratio=out/in" --overlay <run-id>
openvlsi-cli simulation-graph-marker-add project sim graph1 peak 1.2e-6 --signal out
openvlsi-cli simulation-runs project
```

## Scripts and automation

- **Simulation scripts** are plain Python files under `scripts/`; add them from
  the A/MS Simulation **+** menu. They run with `python3` and report in the same
  Results area.
- The CLI exposes the complete API: `simulation-add`, `simulation-configure`,
  `simulation-run`, `simulation-trace`, `simulation-experiment`,
  `simulation-measure`, and `simulation-graph-*`.
- The Python API and MCP server use the same operations; see
  {doc}`/user/automation/python` and {doc}`/user/automation/mcp`.

## Troubleshooting

- **No signals:** check **Signals to capture**; use the picker to insert the
  exact node name.
- **PDK model errors:** install the PDK package and confirm the schematic uses
  that PDK. The package supplies the model include and OSDI setup.
- **No AC phase traces:** AC results include `<signal>.phase`; select it
  explicitly if the graph only shows magnitude.

## See also

- {doc}`/user/analog/tutorials/rc-filter` — a complete transient example.
- {doc}`/user/automation/cli` — simulation command reference.
- {doc}`/user/automation/python` — programmatic runs and measurements.
