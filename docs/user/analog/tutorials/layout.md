# First layout and planned devices

This tutorial creates a layout cell, draws a rectangle and a port, then turns an
existing schematic into a planned layout. It also shows how to convert planned
devices into ports and how to run verification.

The layout editor is deliberately separate from the schematic: shapes and ports
belong to the layout cell, while planned devices and connections describe how a
schematic will be implemented.

## 1. Create a layout cell

1. Open the **Layout** document tab.
2. In the Layout **Hierarchy** panel, open the **+** menu and choose
   **Static Layout**.
3. Enter a name such as `rc_layout` and choose a PDK.
   - Choose a packaged PDK (for example IHP SG13G2) if you want its layers,
     devices, and DRC rules.
   - The **Generic** PDK has no process layers. Create them manually in the
     next step.
4. If the PDK provides stack variants, choose the stack (for example GF180MCU
   `3LM_1TM`).

## 2. Create a drawing layer (Generic PDK only)

1. In the **Layers** panel, right-click and choose **Create Layer**.
2. Enter a layer name such as `M1`. OpenVLSI assigns the GDS number
   automatically.
3. Pick a color and fill pattern in the preview form.
4. Make sure the layer is visible and selected.

Packaged PDKs add their complete layer set automatically. Use the layer group
checkboxes and the eye button to control visibility; the ports-only button in
the Layers toolbar shows only ports and ignores layer visibility.

## 3. Draw a rectangle

1. Choose **Create Rectangle** in the layout toolbar, or press `R`.
2. Click once to start and click again to finish. While drawing you can also
   type a size such as `2000,1000` and press Enter.
3. Select the rectangle. The **Properties** panel shows its name, type, layer,
   and editable width and height in database units.
4. Drag a corner handle to resize, or edit the width and height fields.

The grid and snap controls are in the same toolbar; `F` fits the view, `Ctrl+G`
toggles the grid, and `Shift+G` toggles snapping.

## 4. Draw a polygon

1. Choose **Create Polygon** (`G`).
2. Click each vertex. The status bar shows the running point count.
3. Finish with a double-click, `Space`, or `Escape`.
4. Select the polygon to inspect its layer and vertices. Vertex handles let you
   drag individual points.

## 5. Add a port

1. Choose **Create Port** (`N`).
2. Drag a rectangle on the canvas. The new port uses the active layer and gets
   a small side triangle showing which side of the cell it faces.
3. Select the port and fill in the **Properties** panel:
   - name (`IN`, `OUT`, …)
   - direction (`input`, `output`, `inout`)
   - side (`left`, `right`, `top`, `bottom`)
   - layer, label, visibility, and lock state
4. Drag the port to move it, or resize it with its handles.

Ports are intrinsic OpenVLSI annotations. They are not hidden by PDK layer
visibility, and they can be assigned to layout nets. The Layers panel's
ports-only mode is useful when you want to inspect just the interface.

## 6. Make a layout from a schematic

If you have a drawn schematic, OpenVLSI can seed the layout for you:

1. In the **A/MS Schematic** tab, open the **Hierarchy** panel.
2. Right-click the schematic entry and choose **Make Layout from Schematic**.
3. Open the new layout. Each schematic instance appears as a movable **planned
   device** circle with one pin per terminal. Relative positions follow the
   schematic, and nets are drawn as connections with net labels.

```{figure} /_static/tutorials/first-layout.png
:alt: Planned devices generated from the RC schematic
:width: 100%
:align: center

The planned layout generated from the RC schematic: device circles, pin
connections, and net labels.
```

Planned device colors distinguish the next action:

- **gray** devices can be instantiated as layout devices;
- **red** devices can be converted into ports (voltage/current sources,
  grounds, and port symbols).

Drag a planned device to place it. Connections follow its pins. Right-click a
planned device for:

- **Convert to Port** — creates one port per terminal and rewires the planned
  connections (a voltage source produces two ports, not one);
- **Bind to Schematic Device…**, **Locate Schematic Counterpart**, and
  **Clear Schematic Binding** — keep the planned and schematic sides linked;
- **Place Layout Device…** — instantiate the matching PDK device;
- **Draw Layout Manually** — start drawing the device geometry yourself.

To delete a planned device, select it and press `Del`.

## 7. Cross-probe schematic and layout

- Select a schematic instance; its **Properties** panel links to the matching
  layout device when one exists.
- Select a layout instance in the **Hierarchy**; the canvas highlights it.
- Select a layout shape or planned device; the **Properties** panel links back
  to the schematic device.
- Net highlighting follows the same links, so a selected net can be traced on
  both sides.

## 8. Check the layout

```sh
openvlsi-cli layout-info ./rc-demo rc_layout
openvlsi-cli layout-list-ports ./rc-demo rc_layout
openvlsi-cli layout-connectivity ./rc-demo rc_layout
```

`layout-list-ports` prints the port names, layers, sides, rectangles, and nets.
`layout-connectivity` reports the extracted connectivity and any unassigned
ports.

## 9. Verify and export

DRC and LVS need a PDK with rules and, for LVS, a linked schematic.

1. Install a PDK package if you have not already; see {doc}`/user/shared/packages`.
2. Create the layout with that PDK so the layer stack and rules are available.
3. Run **Run DRC** (`F7`) and **Run LVS** (`F8`), or use the CLI:

```sh
openvlsi-cli drc ./rc-demo rc_layout
openvlsi-cli lvs ./rc-demo rc_lowpass rc_layout
```

Reports appear in the bottom **Reports** tab. Activating a DRC row zooms to the
marker; activating an LVS row opens the reported schematic or layout object.

Export the layout with:

```sh
openvlsi-cli layout-export-gds ./rc-demo rc_layout rc_layout.gds
openvlsi-cli layout-export-lef ./rc-demo rc_layout rc_layout.lef
openvlsi-cli layout-export-def ./rc-demo rc_layout rc_layout.def
```

Add `--flatten` to the GDS export when you want the instance hierarchy
flattened.

## Next

- {doc}`/user/start/workspace` — the complete layout editor and shortcut list.
- {doc}`/user/shared/packages` — install the PDKs used for DRC/LVS.
- {doc}`/user/shared/procedural-layout` — generate layouts from Python scripts.
- {doc}`/user/analog/simulation` — simulate the schematic side of the design.
