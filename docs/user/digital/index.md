# Digital

The digital track turns SystemVerilog into a placed-and-routed layout: write the
RTL, verify it with a testbench, synthesize and map to standard cells, then run
the physical stages through to GDS.

```{figure} /_static/tutorials/hdl-workspace.png
:alt: HDL Schematic workspace with a SystemVerilog block
:width: 100%
:align: center

HDL, synthesis, and physical design are document tabs in the same workspace as
the analog editors. The project hierarchy, Jobs dock, and Reports are shared.
```

## Typical flow

| Step | Page |
| --- | --- |
| Write SystemVerilog blocks | {doc}`/user/digital/hdl` |
| Simulate a testbench | {doc}`/user/digital/testbenches` |
| Elaborate and synthesize | {doc}`/user/digital/synthesis` |
| Floorplan, place, route, finish | {doc}`/user/digital/physical-design` |

## Tutorials

- {doc}`/user/digital/tutorials/counter` — a counter from RTL to GDS.
- {doc}`/user/automation/tutorials/headless` — the same project model from the
  CLI.

## Requirements

- **Synthesis** needs Yosys on `PATH`.
- **Physical design** needs OpenROAD. Release builds bundle it as
  `openvlsi-openroad`; builds configured with `OPENVLSI_ENABLE_OPENROAD=0` show
  the tabs but cannot run the physical stages.
- **Standard cells and timing** come from a PDK package such as SKY130, IHP
  SG13G2, or GF180MCU. Install one with {doc}`/user/shared/packages`.

Run `openvlsi-cli implementation-toolchain` to see which tools OpenVLSI resolves.

```{toctree}
:maxdepth: 1
:hidden:

hdl
testbenches
synthesis
physical-design
```

```{toctree}
:maxdepth: 2
:hidden:

tutorials/index
```
