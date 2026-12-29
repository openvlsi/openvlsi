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
| **Placement** | Places standard cells. | Density, timing driven, routability driven, pin positions. |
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

Stage settings notes:

- The Placement pane's **Pin positions** section lists the top-level pins from
  the mapped netlist or RTL sources with an `Auto`/`Left`/`Right`/`Top`/`Bottom`
  selector per pin, **Move up**/**Move down** buttons for per-side ordering,
  and **Reset** to restore the saved run pin placements before applying.
  Rows keep die-edge order: bottom-to-top on `left`/`right` edges and
  left-to-right on `top`/`bottom` edges. Configured pins missing from the
  current pin list are marked with a warning. If the pin list cannot be read
  or parsed, the section shows `Pin list unavailable: <reason>`, stays
  read-only, and preserves existing configured pin placements. Applying pins
  writes them grouped by side in `left`, `right`, `top`, `bottom` order with
  visible row order within each side (within-side order is the placement order;
  cross-side order is normalized). Pin lists that only differ in cross-side
  order are treated as unchanged, so applying the Placement pane without
  editing pins keeps the saved `pins` order and `config_hash` and does not
  rewrite the project.
- Pressing Apply with no changed setting leaves the run, its checkpoints, and
  the project file untouched and reports `Stage settings unchanged.`; otherwise
  applying settings invalidates that stage and every later checkpoint, and a
  changed pin placement also invalidates the floorplan checkpoint from the
  Placement pane.

The preview reads the stage ODB/DEF checkpoint. **Settings** on a heat map
configures its scale, range, and legend. **Open in OpenROAD GUI** opens the
active checkpoint in the standalone OpenROAD GUI.

## Stage settings

The Placement, CTS, Routing, and Final stage panes follow the same pattern:

- Dependencies: floorplan requires the mapped netlist; placement requires
  floorplan; CTS requires placement, or floorplan when CTS is disabled; routing
  requires CTS, or placement when CTS is disabled; final requires routing.
- Editable settings: placement density, timing-driven, routability-driven, and
  pin positions; CTS enable/disable, root buffer, and clock buffer list;
  routing minimum/maximum layers and antenna repair; final RC extraction
  follows the platform rules; every stage also exposes threads and timeout.
- The Placement pane's **Pin positions** section lists the top-level pins from
  the mapped netlist or RTL sources with an `Auto`/`Left`/`Right`/`Top`/`Bottom`
  selector per pin, **Move up**/**Move down** buttons for per-side ordering,
  and **Reset** to restore the saved run pin placements before applying. Rows
  keep die-edge order: bottom-to-top on `left`/`right` edges and left-to-right
  on `top`/`bottom` edges. Configured pins missing from the current pin list are
  marked with a warning. If the pin list cannot be read or parsed, the section
  shows `Pin list unavailable: <reason>`, stays read-only, and preserves
  existing configured pin placements. Applying pins writes them grouped by side
  in `left`, `right`, `top`, `bottom` order with visible row order within each
  side (within-side order is the placement order; cross-side order is
  normalized). Pin lists that only differ in cross-side order are treated as
  unchanged, so applying the Placement pane without editing pins keeps the
  saved `pins` order and `config_hash` and does not rewrite the project.
- Pressing **Apply** with no changed setting leaves the run, its checkpoints,
  and the project file untouched and reports `Stage settings unchanged.`;
  otherwise applying settings invalidates that stage and every later
  checkpoint, and a changed pin placement also invalidates the floorplan
  checkpoint from the Placement pane.
- The middle canvas refreshes from `3_place.odb`, `4_cts.odb`, `5_route.odb`,
  or `6_final.odb` after the stage completes, and shows pending/failed/skipped
  messages instead of stale geometry.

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
| Physical stages unavailable | The build was configured with `--openroad=n` (the default on Windows), or the `openvlsi-openroad` helper was not found. |
| Floorplan fails | Mapped netlist or standard-cell LEF/Liberty missing; run `implementation-map`. |
| Placement fails with `RSZ-0089` | The platform has no wire resistance/capacitance for the corner. Use a stack that defines `set_wire_rc`, or add the values to the platform config. |
| Routing fails | Congestion or layer limits; lower utilization or widen routing layers. |
| Final has no GDS | The PDK may lack merge decks; run `implementation-export-gds`. |

## Next

- {doc}`/user/digital/synthesis` — produce the mapped netlist.
- {doc}`/user/analog/layout` — place the imported digital device.
- {doc}`/user/automation/cli` — the complete implementation command reference.
