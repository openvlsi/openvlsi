# Schematic capture

The **A/MS Schematic** tab is the analog schematic editor. Schematics are stored
as cells in the project and can be simulated, wrapped into symbols, or turned
into a planned layout.

<figure>
<video class="openvlsi-video" width="1280" height="800" autoplay loop muted playsinline controls
       poster="../../_static/tutorials/first-schematic.png"
       aria-label="Schematic editor navigation and selection">
  <source src="../../_static/tutorials/schematic-demo.mp4" type="video/mp4">
  Your browser does not support the video tag; <a href="../../_static/tutorials/schematic-demo.mp4">download the clip</a>.
</video>
<figcaption>A drawn schematic. Zoom in, select symbols to edit their values in
Properties, then return to the full view.</figcaption>
</figure>

## Create a schematic

Open the **A/MS Schematic** tab, then use the Hierarchy **+** menu →
**Schematic**. Name the cell and choose the PDK. The **Generic** PDK is always
available; installed PDK packages add their own symbols and device models.

The same **+** menu creates **Text SPICE Schematic** and **SystemVerilog Block**
cells when you need source-based design.

## Place symbols

Press `P`, click **Place Device**, or use a direct shortcut:

| Symbol | Key | Symbol | Key |
| --- | --- | --- | --- |
| Resistor | `R` | Capacitor | `C` |
| Ground | `G` | Inductor | `L` |
| Input | `I` | Output | `O` |
| Pin | `B` | Diode | `D` |
| NMOS | `X` | Sine source | `S` |

```{figure} /_static/tutorials/place-device.png
:alt: Device Library dialog
:width: 90%
:align: center

The Device Library: search, category tabs, symbol preview, and default
parameters.
```

The browser groups symbols by category, searches names and categories, and shows
an SVG preview plus the default parameters. Press `Shift+wheel` while placing to
cycle through the library.

## Wire and edit

- **Wire:** drag from one pin circle to another. Release when the target pin
  highlights. Joining two pins merges their nets.
- **Move:** drag a symbol; attached wires re-route automatically.
- **Rotate / flip:** `Shift+R` rotates, `H` flips.
- **Delete:** select and press `Del`.
- **Undo / redo:** `Ctrl+Z` / `Ctrl+Y`.
- **Values:** select a symbol and edit its parameters in **Properties**.
- **Net labels:** double-click a net label to rename it. Labels follow the wire
  when it moves or re-routes. Hovering a net highlights its wires and label.
- **Select / cut a wire:** in the Select tool, click a wire branch to select it
  (thick highlight plus net highlight) and replace any symbol selection. Click
  the selected branch again to cut it. A cut keeps the larger connected
  component on the original net (ties favor the clicked branch's start pin),
  moves a second component of at least two pins to a new net, and leaves a
  one-pin component unconnected; the original net label anchor is cleared if
  its branch was cut or moved to the new net. A quick double-click on a wire
  selects it on the first click and cuts it on the second, a double-click on an
  already selected wire cuts only once, and dragging more than 4 pixels cancels
  a pending cut. Clicking empty canvas or pressing Esc clears the selection,
  and undo restores the pre-cut connection in one step.

In the Select tool, click a wire branch to select it and replace any symbol
selection with a thick wire highlight, then click the selected branch again to
cut it. A cut keeps the larger connected component on the original net (ties
favor the clicked branch's start pin), moves a second component of at least two
pins to a new net, and leaves a one-pin component unconnected; the original net
label anchor is cleared if its branch was cut or moved to the new net. A quick
double-click on a wire selects it on the first click and cuts it on the second,
a double-click on an already selected wire cuts only once, and dragging more
than 4 pixels cancels a pending cut. Clicking empty canvas or pressing Esc
clears a wire selection, and undo restores the pre-cut connection in one step.

## Hierarchy

Select the instances to reuse and click **Wrap into Symbol**. Name the new cell.
The selection becomes a child schematic and a block instance; nets crossing the
selection become ports on the generated block.

```{figure} /_static/tutorials/hierarchy.png
:alt: Wrapped hierarchical block
:width: 100%
:align: center

The wrapped block in its parent. Select the block to override child parameters
in Properties.
```

- **Hierarchy Go Down** (`Alt+Down`) opens the selected block.
- **Hierarchy Go Up** (`Alt+Up`) returns to the parent.
- A block instance exposes the child cell parameters in **Properties**; an
  override applies only to that instance.
- `{doc}`/user/analog/tutorials/hierarchy` walks through the full example.

## Cross-probing

Selecting a schematic instance highlights its layout counterpart when one
exists; the Properties panel links to it. Selecting a layout object links back to
the schematic. The same links drive net highlighting and DRC/LVS navigation.

## Next

- {doc}`/user/analog/simulation` — run SPICE analyses.
- {doc}`/user/analog/layout` — build the physical view.
- {doc}`/user/reference/symbols` — the built-in symbol library.
