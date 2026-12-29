# Counter from RTL to GDS

This tutorial takes a 4-bit counter through the complete digital flow: RTL,
testbench simulation, synthesis, technology mapping, physical design, and GDS
export.

```{figure} /_static/tutorials/physical-design.png
:alt: Physical Design stage preview
:width: 100%
:align: center

The final stage preview in the Physical Design tab. The same run keeps the
synthesis, floorplan, placement, CTS, routing, and final checkpoints.
```

You need Yosys, OpenROAD (bundled in release builds), and a standard-cell PDK
package such as SKY130. Install SKY130 under **Project → Manage Packages** if it
is not already present, then check the toolchain:

```sh
openvlsi-cli pdk-info sky130 --probe
openvlsi-cli implementation-toolchain
```

`implementation-toolchain` must list `yosys` and `openroad`. To pin installed
packages in a lockfile, run
`openvlsi-pkg resolve ~/.openvlsi/packages 0.1.0 "sky130=*"`.

## 1. Create the project and RTL

```sh
openvlsi-cli project-create ./counter-demo "Counter"
cd counter-demo
```

Save this as `counter.sv`:

```systemverilog
module counter(
    input  logic       clk,
    input  logic       rst_n,
    output logic [3:0] q
);
    always_ff @(posedge clk or negedge rst_n)
        if (!rst_n) q <= 4'd0;
        else        q <= q + 1'b1;
endmodule
```

Create the source cell:

```sh
openvlsi-cli schematic-add-sv . counter
openvlsi-cli schematic-set-text . counter --kind systemverilog counter.sv
openvlsi-cli schematic-hdl-ports . counter
```

In the GUI, open **HDL Schematic**, press **+** in the Explorer, name the block
`counter`, and paste the module.

## 2. Simulate with a testbench

Save this as `counter_tb.sv`:

```systemverilog
`timescale 1ns/1ps
module counter_tb;
    logic clk = 1'b0;
    logic rst_n = 1'b0;
    logic [3:0] q;

    counter dut(.clk(clk), .rst_n(rst_n), .q(q));

    always #5 clk = ~clk;

    initial begin
        $dumpfile("counter.vcd");
        $dumpvars(0, counter_tb);
        #20 rst_n = 1'b1;
        #200 $finish;
    end
endmodule
```

```sh
openvlsi-cli schematic-add-sv . counter_tb
openvlsi-cli schematic-set-text . counter_tb --kind systemverilog counter_tb.sv
openvlsi-cli simulation-add . counter_sim counter_tb digital
openvlsi-cli simulation-run . counter_sim
openvlsi-cli simulation-trace . counter_sim q,clk
```

In the GUI, open **Digital Testbenches**, add a testbench, paste the source, and
press **Run**. The waveform should count from 0 to 15 with `rst_n` low at the
start.

## 3. Create the implementation run

```sh
openvlsi-cli implementation-create . counter_impl \
  --top counter --pdk sky130 --source-cell counter \
  --utilization 0.35 --timing-driven
openvlsi-cli implementation-prepare . counter_impl
```

In the GUI, open **Synthesis**, select the HDL file, and press **1/3 Elaborate
design**. Adjust utilization and timing-driven placement in **Properties**.

## 4. Synthesize and map

```sh
openvlsi-cli implementation-run . counter_impl --to synthesis
openvlsi-cli implementation-map . counter_impl
openvlsi-cli implementation-status . counter_impl
```

The Synthesis tab shows the elaboration and synthesis graphs, plus the
**Artifacts** (`synth/1_synth.v`, `synth/2_tech_map.v`) and **Metrics** panels.

## 5. Run physical design

```sh
openvlsi-cli implementation-run . counter_impl --from floorplan --to final
openvlsi-cli implementation-status . counter_impl
```

Or, in **Physical Design**, select the run and use **Run floorplan through
final**. Inspect the stage previews, **Metrics**, **Timing**, **DRC**, **LVS**,
and heat maps as stages complete. A failing stage reports its log; fix the
setting and rerun from that stage.

## 6. Export and reuse

```sh
openvlsi-cli implementation-export-gds . counter_impl --output counter.gds
openvlsi-cli implementation-import . counter_impl --layout-name counter_layout
```

In the GUI, the **Final** stage has **Import final as device**. The imported
layout appears under **Layout → Devices → Digital** and can be placed in a
layout cell like any other device.

## Check your work

- `implementation-status` reports every stage as completed.
- `reports/` contains timing, DRC, and LVS results for the final stage.
- `counter.gds` opens in a GDS viewer with the standard-cell layout.
- The imported device is visible in the Layout device list.

## Next

- {doc}`/user/digital/synthesis` — synthesis options and artifacts.
- {doc}`/user/digital/physical-design` — stage settings and troubleshooting.
- {doc}`/user/analog/layout` — place the imported digital device.
- {doc}`/user/automation/tutorials/headless` — script the same flow.
