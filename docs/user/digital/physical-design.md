# Physical design

The **Physical Design** tab runs the OpenROAD stages that turn a mapped netlist
into a layout. Each run keeps per-stage checkpoints, so a stage can be rerun
without repeating the whole flow.

```{figure} /_static/tutorials/physical-design.png
:alt: Physical Design workspace with stage preview
:width: 100%
:align: center

The Physical Design tab: run and stage tree on the left, layout preview in the
center, and stage settings, display filters, and reports on the right.
```

## Stages

| Stage | What it does | Main settings |
| --- | --- | --- |
| **Floorplan** | Creates the die/core and places IO pins. | Utilization, aspect ratio, die/core area, placement site, IO layers. |
| **Placement** | Places standard cells. | Density, timing driven, routability driven. |
| **CTS** | Builds the clock tree. | Enable CTS, root buffer, clock buffers. |
| **Routing** | Routes signal nets and repairs antennas. | Min/max routing layer, antenna repair. |
| **Final** | Finishes the design and writes the final stream. | Shared threads and timeout. |

## Run the flow

1. Select a run from the run tree.
2. Select a stage. The center shows the stage preview; the right side shows
   stage settings and the **Display** filters.
3. Edit the settings and press **Apply <stage> settings**.
4. Press the run button to execute from the selected stage, or use **Run
   floorplan through final** to run everything.
5. Watch progress and logs in **Jobs**. Cancel with the **x** button.
6. Inspect **Metrics**, **Timing**, **DRC**, **LVS**, and the heat maps as each
   stage completes.

The preview reads the stage ODB/DEF checkpoint. **Settings** on a heat map
configures its scale, range, and legend. **Open in OpenROAD GUI** opens the
active checkpoint in the standalone OpenROAD GUI.

## Finish and reuse

On the **Final** stage:

- **Import final as device** creates a reusable read-only digital device from
  the final GDS/OASIS stream. It then appears under **Layout → Devices →
  Digital** and can be placed like any other device.
- `implementation-export-gds` writes the final stream explicitly if the run did
  not produce one.

## CLI

```sh
openvlsi-cli implementation-run ./project counter_impl --from floorplan --to final
openvlsi-cli implementation-status ./project counter_impl
openvlsi-cli implementation-log ./project counter_impl --stage routing --tail 100
openvlsi-cli implementation-cancel ./project counter_impl
openvlsi-cli implementation-export-gds ./project counter_impl --output counter.gds
openvlsi-cli implementation-import ./project counter_impl --layout-name counter_layout
```

`--from` invalidates and reruns the affected checkpoints. A stage that fails
reports its log; fix the setting with `implementation-update` and rerun from that
stage rather than starting over.

## Troubleshooting

| Symptom | Check |
| --- | --- |
| Physical stages unavailable | The build has `OPENVLSI_ENABLE_OPENROAD=0`, or OpenROAD was not found. |
| Floorplan fails | Mapped netlist or standard-cell LEF/Liberty missing; run `implementation-map`. |
| Placement fails with `RSZ-0089` | The platform has no wire resistance/capacitance for the corner. Use a stack that defines `set_wire_rc`, or add the values to the platform config. |
| Routing fails | Congestion or layer limits; lower utilization or widen routing layers. |
| Final has no GDS | The PDK may lack merge decks; run `implementation-export-gds`. |

## Next

- {doc}`/user/digital/synthesis` — produce the mapped netlist.
- {doc}`/user/analog/layout` — place the imported digital device.
- {doc}`/user/automation/cli` — the complete implementation command reference.
