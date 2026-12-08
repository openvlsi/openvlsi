# Build a reusable hierarchical symbol

This tutorial draws a resistive divider, wraps it into a child schematic, and
uses the generated block symbols as instances. It introduces hierarchy,
boundary nets, and per-instance parameter overrides.

You will build:

```{figure} /_static/tutorials/hierarchy.png
:alt: Hierarchical divider block in the OpenVLSI schematic editor
:width: 100%
:align: center

The divider after wrapping the resistors into a reusable `rc_core` block.
```

## 1. Create the divider schematic

1. In the **A/MS Schematic** tab, open the **Hierarchy** **+** menu and choose
   **Schematic**.
2. Name it `divider`.
3. Place the parts:

| Part | Shortcut | Notes |
| --- | --- | --- |
| Input `IN` | `I` | left side |
| Output `OUT` | `O` | right side |
| Resistor `R1` | `R` | `resistance` = `1k` |
| Resistor `R2` | `R` | `resistance` = `2k` |
| Ground | `G` | bottom |

4. Wire them:
   - `IN.IN` → `R1.1`
   - `R1.2` → `R2.1`
   - `R2.1` → `OUT.OUT` (the same output node)
   - `R2.2` → the ground symbol

A wire between `R1.2` and `R2.1` already defines the midpoint net; connect
`OUT.OUT` to that net by dragging from the output pin to the wire or to
`R2.1`.

## 2. Wrap the resistors into a child cell

1. Make sure nothing is selected, then Ctrl+click **R1** and **R2** only.
   Leave the Input, Output, and Ground symbols in the parent.
2. Click **Wrap into Symbol** in the schematic toolbar.
3. Name the new schematic `divider_core`.

OpenVLSI:

- creates the `divider_core` schematic containing R1 and R2;
- replaces the selected resistors in `divider` with one block instance;
- creates child ports for the nets that crossed the selection (input, output,
  and ground);
- selects the new block in the parent and opens the child tab.

The parent still contains the Input, Output, and Ground symbols. The block's
pins are already connected to them. If a boundary net is not connected, drag
from the block pin to the matching symbol pin.

## 3. Parameterize the block (optional)

Cell parameters let different instances share the same schematic while using
different resistor values.

1. Switch to the `divider_core` tab.
2. Click empty canvas space so no instance is selected. The **Properties**
   panel now shows the cell, not an instance.
3. Use **Add parameter** to create `R1` and `R2`, then edit their default
   values in the parameter table to `1k` and `2k`.
4. Select R1 and set its `resistance` to `{R1}`. Set R2 to `{R2}`.
5. Return to `divider`. Select the block instance. Its **Properties** panel
   now shows the child parameters. Override `R1` to `2k`; the other instance
   keeps the default.

The netlist emits `.subckt divider_core ... params: R1=1k R2=2k` and the parent
instance gets `X1 ... divider_core R1=2k`.

## 4. Reuse the block in another schematic

1. Create a new schematic `top`.
2. Press `P` (or **Place Device**) and find `divider_core` in the project/device
   browser. Place it twice.
3. Add an Input and an Output in `top`, wire the two blocks in series, and
   connect the ends to the ports.
4. Select each block and check its parameter rows in **Properties**.

## 5. Validate the hierarchy

Run:

```sh
openvlsi-cli schematic-validate-hierarchy ./rc-demo divider
openvlsi-cli schematic-netlist ./rc-demo divider
```

`validate-hierarchy` checks cell references and port wiring. The netlist should
show the `X1` block call and, when you netlist `divider_core`, a `.subckt`
declaration with `R1` and `R2` parameters.

## 6. Navigate the hierarchy

- Double-click an instance, or use **Hierarchy Go Down** (`Alt+Down`), to open
  the child schematic.
- **Hierarchy Go Up** (`Alt+Up`) returns to the parent.
- The **Hierarchy** tree mirrors the same relationship. Selecting a child cell
  in the tree switches the active schematic tab.

## Check your work

```sh
openvlsi-cli schematic-list ./rc-demo
openvlsi-cli schematic-info ./rc-demo divider_core
openvlsi-cli schematic-netlist ./rc-demo divider_core
```

You should see the child cell with two resistors and three ports, and a
subcircuit header with the parameter defaults.

## Next

- {doc}`rc-filter` — place and simulate the flat version.
- {doc}`/user/reference/symbols` — the symbol library and netlisting rules.
- {doc}`/user/analog/simulation` — simulate the hierarchical top cell.
