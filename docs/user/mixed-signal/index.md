# Mixed-Signal

Mixed-signal designs combine a drawn analog schematic with SystemVerilog blocks.
The schematic remains analog; the blocks are evaluated with Icarus Verilog and
bridged into ngspice, so one simulation returns both analog nodes and digital
ports.

```{figure} /_static/tutorials/simulation-panel.png
:alt: Mixed-signal simulation workspace
:width: 100%
:align: center

Mixed-signal runs use the same simulation workspace. Digital traces are named
`<instance>.<port>`.
```

## What you can do

| Task | Page |
| --- | --- |
| Place and wire HDL blocks in a schematic | {doc}`/user/mixed-signal/schematic` |
| Understand the co-simulation loop and limits | {doc}`/user/mixed-signal/simulation` |
| Build a PWM DAC | {doc}`/user/mixed-signal/tutorials/pwm-dac` |

The analog half of the design uses the same pages as the analog track:
{doc}`/user/analog/schematic` and {doc}`/user/analog/simulation`.

```{toctree}
:maxdepth: 1
:hidden:

schematic
simulation
```

```{toctree}
:maxdepth: 1
:caption: Mixed-signal tutorials

tutorials/index
```
