# Analog

Design custom analog and mixed-signal circuits with drawn schematics, SPICE
simulation, and a layer-aware layout editor.

```{figure} /_static/tutorials/first-schematic.png
:alt: Analog schematic
:width: 100%
:align: center

A drawn RC low-pass filter. Drag from pin to pin to wire; select a symbol to
edit its values.
```

## Typical flow

| Step | Page |
| --- | --- |
| Draw and wire a schematic | {doc}`/user/analog/schematic` |
| Simulate it | {doc}`/user/analog/simulation` |
| Create the layout | {doc}`/user/analog/layout` |
| Run DRC/LVS and export | {doc}`/user/analog/verification` |

## Tutorials

- {doc}`/user/analog/tutorials/rc-filter` — draw and simulate an RC filter.
- {doc}`/user/analog/tutorials/hierarchy` — wrap a circuit into a reusable symbol.
- {doc}`/user/analog/tutorials/layout` — draw a layout and plan devices.

```{toctree}
:maxdepth: 1
:hidden:

schematic
simulation
layout
verification
```

```{toctree}
:maxdepth: 1
:caption: Analog tutorials

tutorials/index
```
