# Mixed-signal simulation

Mixed-signal simulation alternates between ngspice and Icarus Verilog. Digital
outputs drive PWL sources in the analog deck, analog input nodes are sampled
through a logic threshold, and both sides advance until the sampled input bits
stabilize.

```{figure} /_static/tutorials/mixed-signal-simulation.png
:alt: Mixed-signal simulation graph with analog and digital traces
:width: 100%
:align: center

Mixed-signal runs use the A/MS Simulation workspace and graph area. Set the
schematic and analysis in the tab; OpenVLSI selects the `mixed` simulator
automatically when the schematic contains HDL blocks.
```

## Run a mixed simulation

1. Open **A/MS Simulation** and choose **+ → Add Simulation…**.
2. Select the mixed schematic and set **Analysis** to **Transient**.
3. Set the stop time and step. The defaults for a mixed schematic are 1 µs and
   1 ns.
4. Choose **Signals to capture** such as `v(out), U1.pwm_out`.
5. Press **Run Simulation** (`F6`).

Analog traces use their net names. Digital traces use
`<instance>.<port>`; nested blocks use scoped names such as `U1_U2.out`.

From the CLI:

```sh
openvlsi-cli simulation-add ./project pwm_sim pwm_dac transient 10u 10n "v(out)"
openvlsi-cli simulation-run ./project pwm_sim
```

`simulation-add` detects that `pwm_dac` contains HDL instances and stores the
`mixed` simulator. A pure SPICE netlist of a mixed schematic is rejected instead
of silently dropping the digital blocks.

## Limits

- `inout` ports are not bridged.
- Buses must be flattened for mixed simulation.
- A digital output may not share an analog node with another digital driver.
- Logic thresholds are applied to digital inputs; `real` ports cross the
  boundary without thresholding.

Run `schematic-validate-hierarchy` before simulating to catch these cases.

## Next

- {doc}`/user/mixed-signal/schematic` — place and wire HDL blocks.
- {doc}`/user/mixed-signal/tutorials/pwm-dac` — a runnable PWM DAC example.
- {doc}`/user/analog/simulation` — analog analyses, corners, and measurements.
