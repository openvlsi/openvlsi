# Layout

The **Layout** tab edits physical cells: layers, shapes, ports, planned devices,
and PDK device instances. A layout cell can be drawn from scratch or generated
from a schematic.

<figure>
<video class="openvlsi-video" width="1280" height="800" autoplay loop muted playsinline controls
       poster="../../_static/tutorials/layout-workspace.png"
       aria-label="Layout editor navigation and selection">
  <source src="../../_static/tutorials/layout-demo.mp4" type="video/mp4">
  Your browser does not support the video tag; <a href="../../_static/tutorials/layout-demo.mp4">download the clip</a>.
</video>
<figcaption>The Layout workspace: zoom from the full cell to the planned devices,
select a resistor, pan to the capacitor, and return to the full view.</figcaption>
</figure>

## Create a layout

Open the **Layout** tab, then use Hierarchy **+** → **Static Layout**. Choose the
PDK and, when the package declares stack variants, the stack. The selected PDK
and stack are stored on the cell.

Packaged PDKs add their layer stack. For the Generic PDK, right-click in
**Layers** and choose **Create Layer**; enter a name, pick a color/pattern, and
OpenVLSI assigns the GDS number.

- The eye button toggles all layers.
- The ports-only button shows only ports, ignoring layer visibility.
- Layer groups collapse GDS purpose variants under their base layer.

## Draw shapes and ports

| Tool | Shortcut | Notes |
| --- | --- | --- |
| Select / Lasso Select | `Space` / — | Click to select; open the Select button's dropdown to switch to Lasso and drag around objects to select many at once. |
| Create Rectangle | `R` | Click twice, or type `width,height`. |
| Create Polygon | `G` | Click vertices; finish with double-click, `Space`, or `Escape`. |
| Draw Path | `W` | Click points; wheel changes layer, Shift constrains corners. |
| Comment | `Shift+C` | Text annotation. |
| Create Port | `N` | Drag to size; set name, direction, side, and net in Properties. |
| Ruler | `L` | Measure distance in the canvas. |

Rectangles, polygons, and paths can be selected, moved, resized, or edited
vertex by vertex in **Properties**. Ports are intrinsic annotations with a side
triangle; they are not controlled by PDK layer visibility.

## Plan from a schematic

Right-click a schematic in the Hierarchy and choose **Make Layout from
Schematic**. Every instance becomes a planned-device circle with one pin per
terminal, and nets become labeled connections.

```{figure} /_static/tutorials/first-layout.png
:alt: Planned devices generated from a schematic
:width: 100%
:align: center

Planned devices after **Make Layout from Schematic**. Red devices can become
ports; gray devices can become layout devices.
```

Right-click a planned device to:

- **Convert to Port** (red devices) — create one port per terminal and rewire
  the connections;
- **Place Layout Device…** — instantiate the matching PDK device;
- **Bind to Schematic Device…**, **Locate Schematic Counterpart**, or
  **Clear Schematic Binding** — keep the planned and schematic sides linked.

Select a planned device or port and press `Del` to remove it. Selecting a layout
instance in the hierarchy highlights it on the canvas, and vice versa.

## Devices

Packaged PDKs provide device libraries under **Layout → Devices**. Selecting a
device switches to the place tool and shows a cursor-following preview. Click in
the canvas to place an instance. Editing a placed instance's parameters
regenerates its geometry without changing other instances.

Imported digital layouts appear under **Digital** in the same device list.

## Next

- {doc}`/user/analog/verification` — DRC, LVS, and export.
- {doc}`/user/analog/tutorials/layout` — a full layout walkthrough.
- {doc}`/user/shared/procedural-layout` — generated layouts from Python.
