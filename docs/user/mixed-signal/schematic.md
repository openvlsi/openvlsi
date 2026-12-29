# HDL blocks in schematics

A mixed-signal schematic is an ordinary drawn schematic that also instantiates
SystemVerilog blocks. The block stays digital; its pins are wired like any other
symbol. OpenVLSI generates the bridge netlist when you simulate.

```{figure} /_static/tutorials/mixed-signal-schematic.png
:alt: Mixed-signal schematic with a SystemVerilog block wired to analog components
:width: 100%
:align: center

A SystemVerilog block (`U1`) wired to analog components. Its module ports appear
as symbol pins, and selecting the block shows its generated symbol in
Properties.
```

## Prerequisites

Create the SystemVerilog cell first, as described in
{doc}`/user/digital/hdl`. OpenVLSI reads its module ports to build the symbol:

- `input` ports become input pins.
- `output` ports become output pins.
- `inout` ports are rejected in mixed simulation.
- A bus port must be flattened, or placed with **flatten buses** so each bit
  becomes a separate pin.

## Place a block

1. Open the schematic in **A/MS Schematic**.
2. Press `P` to open **Place Device**.
3. Choose the **SystemVerilog** category and select the block.
4. Click in the canvas to place it.

The instance name is editable in **Properties**. Each port appears as a pin with
the module's port name, so `U1.clk` and `U1.pwm_out` are valid connection names.

## Wire and validate

Wire block pins to analog devices exactly like symbol pins. Then run
**Validate Project** or:

```sh
openvlsi-cli schematic-validate-hierarchy ./project pwm_dac
```

Validation reports:

| Diagnostic | Meaning |
| --- | --- |
| `inout` port | Mixed simulation cannot bridge a bidirectional port. |
| Unflattened bus | Re-place with `--flatten-buses`, or split the bus in RTL. |
| Missing connection | A block pin is not wired. |
| Duplicate output driver | Two digital outputs drive the same analog node. |

Nested drawn hierarchy is flattened with scoped names such as `U1_U2`.

## CLI

```sh
openvlsi-cli schematic-add-cell ./project pwm_dac
openvlsi-cli schematic-add-hdl-instance ./project pwm_dac pwm U1 0 0
openvlsi-cli schematic-add-component ./project pwm_dac resistor R1 150 0 resistance=1k
openvlsi-cli schematic-add-net ./project pwm_dac pwm U1.pwm_out R1.1
openvlsi-cli schematic-validate-hierarchy ./project pwm_dac
```

Add `--flatten-buses` to `schematic-add-hdl-instance` to turn a bus into scalar
pins `data[0]`, `data[1]`, and so on.

## Next

- {doc}`/user/mixed-signal/simulation` — how the co-simulation loop works.
- {doc}`/user/mixed-signal/tutorials/pwm-dac` — a complete PWM DAC.
- {doc}`/user/analog/schematic` — the analog editing basics.
