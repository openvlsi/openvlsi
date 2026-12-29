# Synthesis

The **Synthesis** tab elaborates the digital design and runs Yosys. A synthesis
run stores its top module, RTL sources, PDK, constraints, and the generated
netlists, gate graphs, and reports.

```{figure} /_static/tutorials/synthesis-workspace.png
:alt: Synthesis workspace with a run and gate graph
:width: 100%
:align: center

The Synthesis tab: HDL files and runs on the left, elaboration/synthesis graphs
in the center, and Artifacts, Metrics, and Properties on the right.
```

## Create a run

1. Open the **Synthesis** tab.
2. Choose the top HDL file in the Explorer.
3. Press **1/3 Elaborate design**. OpenVLSI creates an implementation run and
   elaborates the design; the elaboration graph appears.
4. Adjust run options in **Properties** if needed.
5. Press **2/3 Synthesize**. Yosys produces a generic gate-level netlist,
   `synth/1_synth.v`, and a synthesis graph.

Use **Show graph** to reopen the gate graph and **3/3 Export .v** to technology-map
the generic netlist against the platform Liberty libraries. Mapping writes
`synth/2_tech_map.v` and marks the run as **3/3 exported** in the Runs list.
Mapping is also run automatically before floorplan when needed.

## What the panels show

| Panel | Contents |
| --- | --- |
| **Explorer** | HDL files, search, and the run list with stage status. |
| **Center** | Elaboration and synthesis graphs, or the generated artifacts. |
| **Artifacts** | Netlists, scripts, and report files produced by the run. |
| **Metrics** | Cell count, wire count, chip area, and per-stage metrics. |
| **Properties** | Run configuration: top, PDK, sources, constraints, policy. |

A failed elaboration or synthesis reports the Yosys output in **Jobs** and
leaves the run available for inspection.

## CLI

```sh
openvlsi-cli implementation-create ./project counter_impl \
  --top counter --pdk sky130 --source-cell counter \
  --utilization 0.35 --timing-driven
openvlsi-cli implementation-prepare ./project counter_impl
openvlsi-cli implementation-run ./project counter_impl --to synthesis
openvlsi-cli implementation-map ./project counter_impl
openvlsi-cli implementation-status ./project counter_impl
openvlsi-cli implementation-log ./project counter_impl --stage synthesis --tail 100
```

`implementation-create` needs a PDK that provides standard cells, Liberty
timing, and LEF. `implementation-run --to synthesis` runs only the synthesis
stage; `--to final` continues through physical design.

## Next

- {doc}`/user/digital/physical-design` — floorplan through final.
- {doc}`/user/digital/testbenches` — verify the RTL before synthesizing.
- {doc}`/user/shared/packages` — install a standard-cell PDK.
