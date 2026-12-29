# PWM DAC

This tutorial builds a PWM DAC: a SystemVerilog counter generates a pulse-width
modulated square wave, and an RC low-pass filter recovers its average value. The
digital block and the analog filter are simulated together.

```{figure} /_static/tutorials/mixed-signal-schematic.png
:alt: PWM DAC mixed-signal schematic
:width: 100%
:align: center

The PWM DAC schematic: the `pwm` SystemVerilog block drives the RC low-pass
filter. The digital block is one more symbol with pins.
```

## 1. Create the project

```sh
openvlsi-cli project-create ./pwm-demo "PWM DAC"
cd pwm-demo
```

## 2. Write the PWM block

Save this as `pwm.sv`:

```systemverilog
module pwm(
    input  logic clk,
    output logic pwm_out
);
    logic [2:0] counter = 3'd0;
    always_ff @(posedge clk)
        counter <= counter + 1'b1;
    assign pwm_out = counter[2];
endmodule
```

Create the cell and load the source:

```sh
openvlsi-cli schematic-add-sv . pwm
openvlsi-cli schematic-set-text . pwm --kind systemverilog pwm.sv
openvlsi-cli schematic-hdl-ports . pwm
```

`schematic-hdl-ports` should report `clk` as an input and `pwm_out` as an output.

## 3. Draw the analog side

Create the schematic and place the block and the RC filter:

```sh
openvlsi-cli schematic-add-cell . pwm_dac
openvlsi-cli schematic-add-hdl-instance . pwm_dac pwm U1 0 0

openvlsi-cli schematic-add-component . pwm_dac "voltage source" VCLK 0 -100 \
  value="PULSE(0 1 5n 1n 1n 10n 20n)"
openvlsi-cli schematic-add-component . pwm_dac resistor R1 150 0 resistance=1k
openvlsi-cli schematic-add-component . pwm_dac capacitor C1 300 0 capacitance=10n
openvlsi-cli schematic-add-component . pwm_dac ground GND1 150 -100
```

Wire it:

```sh
openvlsi-cli schematic-add-net . pwm_dac clk U1.clk VCLK.+
openvlsi-cli schematic-add-net . pwm_dac pwm U1.pwm_out R1.1
openvlsi-cli schematic-add-net . pwm_dac out R1.2 C1.1
openvlsi-cli schematic-add-net . pwm_dac 0 VCLK.- C1.2 GND1.GND
openvlsi-cli schematic-validate-hierarchy . pwm_dac
```

In the GUI, open **A/MS Schematic**, press `P`, choose the **SystemVerilog**
category, and place `pwm`. Wire `U1.pwm_out` to `R1.1` and the rest as above.

## 4. Simulate

```sh
openvlsi-cli simulation-add . pwm_sim pwm_dac transient 10u 10n "v(out)"
openvlsi-cli simulation-run . pwm_sim
openvlsi-cli simulation-trace . pwm_sim v(out),U1.pwm_out
```

In the GUI, select `pwm_sim` in **A/MS Simulation** and press **Run Simulation**
(`F6`). The graph shows the PWM waveform and the filtered output together.

## 5. Check your work

- `U1.pwm_out` toggles at the counter rate.
- `v(out)` settles toward the duty-cycle average.
- `schematic-validate-hierarchy` reports no diagnostics.
- The simulation result contains both analog and digital traces.

## Next

- {doc}`/user/mixed-signal/schematic` — block placement details.
- {doc}`/user/mixed-signal/simulation` — co-simulation limits.
- {doc}`/user/analog/tutorials/layout` — lay out the analog side.
