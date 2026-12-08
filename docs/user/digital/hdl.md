# HDL schematic

The **HDL Schematic** tab is the SystemVerilog source editor. A source cell is a
normal project cell: it appears in the hierarchy, can be simulated as a digital
testbench, and can be instantiated inside a drawn analog schematic for
mixed-signal work.

```{figure} /_static/tutorials/hdl-workspace.png
:alt: HDL Schematic workspace with a SystemVerilog block
:width: 100%
:align: center

The HDL Schematic tab: file Explorer on the left, source editor in the center,
Outline and IP/Libraries on the right.
```

## Create a block

1. Open the **HDL Schematic** tab.
2. Press the **+** button in the Explorer, or **Project → New HDL Block**.
3. Enter a block name. OpenVLSI creates a `.sv` cell with a module template
   containing `clk`, `rst`, and `out` ports.
4. Edit the source in the central editor.

Use the search field to filter the file list. The trash button deletes the
selected block after confirmation.

## Edit and navigate

- The editor provides SystemVerilog syntax highlighting and auto-indent.
- The **Outline** panel lists modules and their ports; click an entry to jump to
  it.
- **Ctrl+S** saves the current block. **Ctrl+Shift+S** saves the whole project.
- Renaming a block from the hierarchy also updates the file name.

OpenVLSI parses modules in all project SystemVerilog cells. A cell may
instantiate modules defined in other cells; the simulation and synthesis steps
resolve those references automatically.

## Use a block in a schematic

A SystemVerilog block is also a schematic symbol. Two ways to use it:

- **Mixed-signal schematic:** use **Place Device** (`P`) in the A/MS Schematic
  editor, choose the SystemVerilog category, and place the block. See
  {doc}`/user/mixed-signal/schematic`.
- **Digital top level:** create a testbench cell that instantiates the block, and
  simulate the testbench as described in {doc}`/user/digital/testbenches`.

The block's ports become symbol pins. `input` and `output` ports are supported;
`inout` and unflattened buses are rejected in mixed simulation unless the bus is
flattened.

## CLI

```sh
openvlsi-cli schematic-add-sv ./project counter [pdk] [source-file]
openvlsi-cli schematic-set-text ./project counter --kind systemverilog counter.sv
openvlsi-cli schematic-hdl-ports ./project counter
openvlsi-cli schematic-list ./project
```

`schematic-set-text` also converts an existing cell between text SPICE and
SystemVerilog with `--convert`. `schematic-hdl-ports` reports module names, port
directions, and widths without opening the GUI.

## Next

- {doc}`/user/digital/testbenches` — simulate the block.
- {doc}`/user/digital/synthesis` — elaborate and synthesize.
- {doc}`/user/mixed-signal/index` — combine RTL with analog.
