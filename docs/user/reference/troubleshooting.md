# Troubleshooting

Start with the environment and the project schema:

```sh
openvlsi-cli doctor ./project --probe
openvlsi-cli project-validate ./project
openvlsi-cli pdk-info <pdk> --probe
```

`doctor` reports Python, ngspice, Icarus Verilog, PDKs, model files, Liberty
libraries, and implementation readiness. `project-validate` checks the project
schema and cross-references.

## Schematic and simulation

| Error or symptom | Meaning | Fix |
| --- | --- | --- |
| `schematic.pin.unconnected` | A symbol pin is not in any net. | Wire it or remove the unused pin/instance. |
| `schematic.net.single` | A net has fewer than two pins. | Connect the other end or delete the net. |
| `schematic.component.value` | R/C/L/source has no value. | Set `resistance`, `capacitance`, `inductance`, or `value`. |
| `schematic.symbol.pins` | A symbol has no pins. | Recreate it with `schematic-add-component` or `schematic-add-hdl-instance`. |
| `schematic.pdk.missing` | The cell PDK is not installed. | Install the package and run `pdk-build` if OSDI is needed. |
| `schematic.spice.pdk_manual` | Text SPICE contains manual `.include`/`.lib`. | Remove it; the cell PDK supplies the setup. |
| No signals | The capture list is empty or names are wrong. | Use the signal picker, or `v(out)` / `U1.port` syntax. |
| PDK model errors | The PDK is not installed or not selected. | Install the package and check the cell PDK. |

## Mixed-signal

| Error or symptom | Meaning | Fix |
| --- | --- | --- |
| `hdl.mixed` | Port or bus mapping is invalid. | Run `schematic-validate-hierarchy`; flatten buses or fix pin names. |
| `inout` rejected | Bidirectional ports are not bridged. | Split the port or change the RTL. |
| Digital driver conflict | Two outputs drive one analog node. | Rename or disconnect one driver. |
| `v(U1.port)` hint | Analog syntax was used for a digital trace. | Use `U1.port`. |
| Input node not returned | ngspice did not probe the analog input. | Check the net is connected and not only ground. |

## Layout, DRC, and LVS

| Error or symptom | Meaning | Fix |
| --- | --- | --- |
| DRC finds nothing | The PDK has no deck or layer mapping is missing. | Check `pdk-info` and the package DRC rules. |
| LVS cannot match devices | Planned/layout devices are not bound. | Bind devices and check ports and nets. |
| `drc.lyrdb` | The DRC report could not be parsed. | Check the DRC log and the package deck. |
| Export is empty | The active cell is a procedural parent. | Export the generated child cell. |
| Missing standard cells | The PDK device library is not installed. | Install the package that provides it. |

## Digital flow

| Error or symptom | Meaning | Fix |
| --- | --- | --- |
| `iverilog` not found | Icarus Verilog is not on `PATH`. | Install it; `doctor --probe` shows the resolved path. |
| Testbench never finishes | There is no `$finish`. | Add `$finish`; otherwise OpenVLSI stops at 10 s. |
| `implementation.stage` | A Yosys or OpenROAD stage failed. | Run `implementation-log --stage <stage>` and fix the first error. |
| `implementation.gds` | KLayout, cell GDS, or the layer map is missing. | Run `implementation-toolchain`; install KLayout or fix the PDK deck. |
| `RSZ-0089` during placement | The platform has no wire RC values for the corner. | Use a stack that sets `set_wire_rc`, or add the values to the platform config. |
| Physical stages unavailable | Built with `--openroad=n` (the default on Windows), or the helper is missing. | Use a build configured with OpenROAD enabled, or point `OPENVLSI_OPENROAD_HELPER` at a compatible helper. |

## Getting more detail

- **Jobs** keeps the full tool output for the latest run.
- **Messages** lists diagnostics with their error codes.
- `implementation-log` returns the bounded log for a digital stage.
- `simulation-run` returns hints and suggested calls when a run fails.
