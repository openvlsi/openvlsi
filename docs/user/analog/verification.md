# Verification and export

DRC and LVS operate on layout cells. Install a PDK package first: the package
supplies the layer stack, device models, DRC deck, and LVS deck.

## Run DRC and LVS

1. Open the layout cell.
2. Press **Run DRC** (`F7`) to check the cell. Use the layout context menu's
   **Flatten Layout for DRC** option to include instance geometry.
3. Press **Run LVS** (`F8`) to compare a layout with its linked schematic.
4. Open the bottom **Reports** tab and choose DRC, LVS, or Timing.

Activating a DRC row zooms to the marker. Activating an LVS row opens the
reported schematic or layout object; blocked or ambiguous objects are reported in
the status bar.

From the CLI:

```sh
openvlsi-cli drc ./project rc_layout
openvlsi-cli lvs ./project rc_lowpass rc_layout
openvlsi-cli lvs-auto ./project rc_layout
```

`lvs-auto` resolves the linked schematic when the layout has one.

## Cross-probe a report

- A DRC marker selects and zooms to the layout geometry.
- An LVS row opens the compared schematic or layout and focuses the object.
- The layout and schematic Properties panels link to the counterpart object.
- Net highlighting follows the same links across both editors.

## Export

Use **Save GDS/OASIS Layout** for a stream file, or the CLI for all formats:

```sh
openvlsi-cli layout-export-gds ./project rc_layout rc_layout.gds
openvlsi-cli layout-export-gds ./project rc_layout rc_layout.oas
openvlsi-cli layout-export-lef ./project rc_layout rc_layout.lef
openvlsi-cli layout-export-def ./project rc_layout rc_layout.def
```

Add `--flatten` to the GDS/OASIS export to flatten the instance hierarchy.

## PEX

After LVS, extract parasitics with:

```sh
openvlsi-cli pex ./project rc_layout rc_lowpass
```

PEX uses the PDK's extraction rules and writes the result under the project
build directory. Review the report before using the extracted netlist for
post-layout simulation.

## Troubleshooting

| Symptom | Check |
| --- | --- |
| DRC finds nothing | The layout PDK may have no DRC deck, or the layer mapping is missing. |
| LVS cannot match devices | Bind planned/layout devices to schematic devices and check ports/nets. |
| Export is empty | The active cell may be a procedural parent; export the generated child. |
| Missing standard cells | Install the PDK package that provides the device library. |

## Next

- {doc}`/user/shared/packages` — install PDKs and device libraries.
- {doc}`/user/analog/layout` — layout editing and planned devices.
- {doc}`/user/analog/simulation` — pre-layout simulation.
