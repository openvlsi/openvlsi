# Simulation commands

Configure and run analog, digital, and mixed-signal simulations; inspect waveforms; manage graphs, corners, sweeps, and simulation scripts. Return to {doc}`/user/automation/cli` for the command index.

## Commands

```sh
openvlsi-cli simulation-add <project> <name> <schematic> [analysis] [stop] [step] [signals]
openvlsi-cli simulation-list <project>
openvlsi-cli simulation-remove <project> <simulation> [--dry-run]
openvlsi-cli simulation-configure <project> <simulation> [analysis options]
openvlsi-cli simulation-run <project> <simulation> [timeout-ms] [output.json]
openvlsi-cli simulation-experiment <project> <simulation> [timeout-ms] [--no-store] [--output file]
openvlsi-cli simulation-corner-defaults <project> <simulation>
openvlsi-cli simulation-corner-add <project> <simulation> <name> [--section s] [--temperature c] [--supply n=v]...
openvlsi-cli simulation-corner-list <project> <simulation>
openvlsi-cli simulation-corner-remove <project> <simulation> <name>
openvlsi-cli simulation-sweep-add <project> <simulation> <parameter> <value...>
openvlsi-cli simulation-sweep-list <project> <simulation>
openvlsi-cli simulation-sweep-remove <project> <simulation> <parameter>
openvlsi-cli simulation-monte-carlo <project> <simulation> [--samples n] [--temperature-sigma c] ...
openvlsi-cli simulation-measure-add <project> <simulation> <name> <metric> [--signal s] [--input s] ...
openvlsi-cli simulation-measure-list <project> <simulation>
openvlsi-cli simulation-measure-remove <project> <simulation> <name>
openvlsi-cli simulation-trace <project> <simulation> [signals] [max-points]
openvlsi-cli simulation-measure <project> <simulation> [signal] [threshold] \
  [--metric gain|bandwidth|phase_margin|slew_rate|settling_time|power] \
  [--signal s] [--input s] [--voltage v] [--tolerance v]
openvlsi-cli simulation-graph-add <project> <simulation> <name> [x-axis] [y-signals]
openvlsi-cli simulation-graph-list <project> <simulation>
openvlsi-cli simulation-graph-info <project> <simulation> <graph>
openvlsi-cli simulation-graph-update <project> <simulation> <graph> [name] [x-axis] [y-signals] \
  [--view linear|db|phase] [--fft on|off] [--fft-window w] [--fft-points n] \
  [--show-measurements on|off] [--derived name=expr] [--overlay run-id[=label]] \
  [--clear-derived] [--clear-overlays] [--clear-markers]
openvlsi-cli simulation-graph-derive <project> <simulation> <graph> <name> <expression>
openvlsi-cli simulation-graph-derive-remove <project> <simulation> <graph> <name>
openvlsi-cli simulation-graph-overlay <project> <simulation> <graph> <run-id> [label]
openvlsi-cli simulation-graph-overlay-remove <project> <simulation> <graph> <run-id>
openvlsi-cli simulation-graph-marker-add <project> <simulation> <graph> <label> <x> [--y v] [--signal s]
openvlsi-cli simulation-graph-marker-remove <project> <simulation> <graph> <label>
openvlsi-cli simulation-runs <project> [simulation]
openvlsi-cli simulation-graph-limits <project> <simulation> <graph> [x-min] [x-max] [y-min] [y-max]
openvlsi-cli simulation-graph-delete <project> <simulation> <graph>
openvlsi-cli simulate <project> <schematic> [stop] [step] [timeout-ms] [signals] [output.json]
openvlsi-cli simulate-netlist <netlist-file> [stop] [step] [timeout-ms] [signals] [output.json]
```

## Inputs and runs

Time values accept SPICE-style engineering suffixes such as `1u`, `100n`, and
`2m`. Signals may be comma- or whitespace-separated, for example `1,2`,
`out,v(out)`, or `IN N1 N2`. Analysis aliases such as `tran` are stored as
`transient`.

For `simulation-add`, signals may be comma-separated or passed as multiple
trailing arguments; both forms are stored as a comma-separated capture list.

`simulation-run` uses the stored simulation definition and writes its result
under the simulation's build directory, so the GUI can load it as the latest
run. When the run succeeds, empty capture-signal and graph Y selections are
filled from the returned traces and the project is saved. `simulate` runs a
schematic directly without a simulation definition. `simulation-remove` deletes
the simulation and its graph definitions; stored build runs remain on disk.

## Measurements

`simulation-measure` reads the latest stored run and reports min, max,
amplitude, mean, RMS, first/last values, zero and rising crossings, period,
frequency, and settling time. Use it to validate oscillator startup and
frequency instead of treating `state: succeeded` as proof that the circuit
oscillates. A `threshold` overrides the default midpoint crossing level.
Pass `--metric gain|bandwidth|phase_margin|slew_rate|settling_time|power` for a
declarative check, or declare metrics once with `simulation-measure-add`; they
are then evaluated and stored after every run.

## Analyses, corners, and sweeps

`simulation-configure` edits analysis-specific fields such as AC points/range,
DC source/range, noise output/input, transfer-function source/output,
temperature, model section, `.param` values, and source overrides.
`simulation-experiment` runs the configured sweeps, corners, and Monte Carlo
samples. Each point is written to its own run file with a variant label unless
`--no-store` is used. `simulation-corner-defaults` populates the TT/FF/SS
sections declared by the active PDK; `simulation-corner-add` can add any
explicit section, temperature, supply override, or parameter set.

## Stored runs

Without an explicit output path, the simulation writes a stored run under:

```text
build/simulations/<simulation-id>-<name>/runs/<timestamp>-<suffix>.json
```

An explicit output path is still accepted but always uses the stored-run
schema. The result includes the request netlist, simulator provenance, graphs,
and trace data.

## Digital and mixed-signal simulations

Drawn SPICE, text SPICE, and SystemVerilog schematics can all be used. For text
schematics the stored SPICE source is the circuit netlist; analysis-control
directives (`.tran`, `.dc`, `.ac`, `.op`, `.noise`, `.tf`) and `.end` are
removed because the simulation definition supplies the analysis.

`simulation-add` on a SystemVerilog cell stores the `iverilog` simulator and
`digital` analysis automatically. `simulation-run` compiles the source with
`iverilog`, runs `vvp`, and returns VCD-derived traces. The selected cell may
instantiate modules defined in other project SystemVerilog cells; OpenVLSI follows
those references and compiles the combined source. `digital` is accepted as
an analysis alias when creating a simulation explicitly. Direct `simulate` on a
SystemVerilog cell, and `simulate-netlist` on a `.sv` file, use the same backend.
If the source has no `$dumpfile`/`$dumpvars`, OpenVLSI adds a wrapper module that
dumps the design; a testbench that never calls `$finish` is stopped after 10
seconds and the partial VCD is kept.

A drawn schematic that instantiates SystemVerilog blocks is a mixed-signal
schematic. `simulation-add` automatically stores the `mixed` simulator and
`transient` analysis for it, with 1 µs stop and 1 ns step defaults when no explicit
times are given. `simulation-run` then iterates between ngspice and Icarus
Verilog: digital outputs drive PWL sources in the analog deck, analog input
nodes are sampled through a logic threshold, and the loop stops when the sampled
input bits stabilize. Results contain both analog node traces and
`<instance>.<port>` digital traces. HDL instances may be top-level or nested
inside drawn subcells; nested instances get scoped names such as `U1_U2`;
`schematic-validate-hierarchy` reports `inout` ports, buses, missing
connections, and duplicate output drivers. Use `schematic-add-hdl-instance ...
--flatten-buses` for scalar mixed simulation of a bus; pins become `data[0]`,
`data[1]`, … and are concatenated in the generated testbench. `real` ports are
bridged without logic thresholding.

## Waveforms and graphs

`simulation-trace` returns decimated waveform samples for the latest stored run,
which avoids writing a script just to inspect `v(out)` or a digital port.

Simulation graphs are presentation definitions over captured signals.
`simulation-add` creates a default **Graph 1** using the captured signals, and
`simulation-graph-add` also defaults to `time` on X and the simulation's
captured signals on Y. In `simulation-graph-update`, `-` keeps a field unchanged.
In `simulation-graph-limits`, `-` clears a limit. Deleting the last graph is
rejected.

Graphs can also be analyzed without rerunning the circuit. `--view db` and
`--view phase` transform the Y axis, `--fft on` switches to a spectrum, and
`--derived name=expression` adds a math channel such as `out - in`,
`db(v(out))`, or `derivative(i(v1))`. `simulation-runs` lists stored run ids
for `--overlay`/`simulation-graph-overlay`, which compares corners or Monte
Carlo samples on the same axes. `simulation-graph-marker-add` stores a labelled
point annotation. All settings live on the graph in the project, so the GUI,
CLI, and MCP display the same analysis.

## Simulation scripts

```sh
openvlsi-cli script-add <project> <name> [source-file]
openvlsi-cli script-list <project>
openvlsi-cli script-info <project> <script>
openvlsi-cli script-read <project> <script>
openvlsi-cli script-write <project> <script> <source-file|->
openvlsi-cli script-run <project> <script> [timeout-ms]
openvlsi-cli script-delete <project> <script> [--purge] [--dry-run]
```

`script-add` creates a new Python file under `scripts/` from the built-in
template, records it in `project.ovpro`, and saves the project. An optional
source file replaces the template. Use `-` to read the source from stdin.

`script-write` replaces an existing simulation script's source without changing
project metadata. `script-read` returns the source, and `script-run` returns JSON
with the process exit code, timeout state, stdout, stderr, and generated graph
data. Script runs use the stored simulation runs under `build/simulations/`.
`script-delete` removes only the project association; the Python file remains on
disk.

## Agent feedback loop

The typical agent feedback loop is:

```sh
openvlsi-cli schematic-add-cell project top
openvlsi-cli simulation-add project tran1 top transient 1m 1u 'v(n1)'
openvlsi-cli simulation-graph-add project tran1 "Response" time 'v(n1)'
openvlsi-cli simulation-run project tran1
openvlsi-cli script-add project "RLC Comparison"
openvlsi-cli script-write project "RLC Comparison" script.py
openvlsi-cli script-run project "RLC Comparison"
```
