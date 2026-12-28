# Digital testbenches

The **Digital Testbenches** tab runs SystemVerilog testbenches with Icarus
Verilog. A testbench is a source cell with a module that instantiates the design
under test and drives its inputs.

```{figure} /_static/tutorials/testbench-workspace.png
:alt: Digital Testbenches workspace
:width: 100%
:align: center

The Digital Testbenches tab: testbench list on the left, source and waveform
area in the center.
```

## Create a testbench

1. Open the **Digital Testbenches** tab.
2. Press **+** next to the search field, or the **SystemVerilog Testbench**
   button on the empty page.
3. Enter a name. The generated module ends in `_tb` and includes a clock, reset,
   and a VCD dump.
4. Instantiate your design and add stimulus.

A minimal testbench:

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

## Run

1. Select the testbench in the list.
2. Press the play button next to the search field (or `F6`).
3. The Job runs `iverilog -g2012` and `vvp`; progress appears in **Jobs**.

Both Icarus executables are resolved before any file is written or process is
spawned (using `OPENVLSI_IVERILOG`/`OPENVLSI_VVP` overrides or `PATH`); when one
is missing the run fails with a tool-not-found error naming the tool, an install
hint, and `openvlsi-cli doctor`/`openvlsi_doctor` instead of a compile error.
4. Open the waveform graph. Digital values are plotted against time; drag to
   pan, wheel to zoom, and use cursors to read values.

If the source has no `$dumpfile`/`$dumpvars`, OpenVLSI adds a wrapper that dumps
the design. A testbench that never calls `$finish` is stopped after 10 seconds
and the partial VCD is kept.

Both Icarus executables are resolved before any file is written or process is
spawned (using `OPENVLSI_IVERILOG`/`OPENVLSI_VVP` overrides or `PATH`). When one
is missing the run fails with a tool-not-found error naming the tool, an install
hint, and `openvlsi-cli doctor`/`openvlsi_doctor` instead of a compile error.

Captured signal names may be full hierarchy paths or unique suffixes such as
`clk`. When the capture list is empty, every trace in the VCD is returned.
`x` and `z` values are plotted as 0 so the waveform remains readable; OpenVLSI
reports a warning for those values.

## CLI

```sh
openvlsi-cli schematic-add-sv ./project counter_tb
openvlsi-cli schematic-set-text ./project counter_tb --kind systemverilog counter_tb.sv
openvlsi-cli simulation-add ./project counter_sim counter_tb digital
openvlsi-cli simulation-run ./project counter_sim
openvlsi-cli simulation-trace ./project counter_sim q,clk
```

The selected cell may be a testbench or the design itself. When it is the
design, OpenVLSI compiles the referenced project cells and adds the VCD wrapper.

## Troubleshooting

| Symptom | Check |
| --- | --- |
| `iverilog` not found | Install Icarus Verilog and put it on `PATH`, set `OPENVLSI_IVERILOG`/`OPENVLSI_VVP`, and check `openvlsi-cli doctor`. |
| No traces | Check the module hierarchy and the capture list; empty selects all. |
| Simulation never ends | Add `$finish`; otherwise it stops at the 10-second limit. |
| Unknown module | Define it in another project source cell or add the file to the run. |

## Next

- {doc}`/user/digital/hdl` — write the design block.
- {doc}`/user/digital/synthesis` — synthesize the verified RTL.
- {doc}`/user/analog/simulation` — analog analyses and graphs.
