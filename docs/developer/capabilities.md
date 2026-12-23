# OpenVLSI Interface Capability Matrix

`openvlsilib` project operations are exposed through the command-line
(`openvlsi-cli`), the MCP server (`openvlsi-mcp`), the desktop GUI, and the
optional Python bindings (`openvlsipy`). These are first-class surfaces over the
same core operations: the GUI views are projections of the canonical model, the
CLI and MCP server invoke the same operations through `ProjectSession`, and the
Python bindings call the same validated core mutators. The MCP column lists the
MCP tools that expose each capability; `—` means that surface has no MCP tool
for the operation.

| Operation | Core | GUI | CLI | MCP | Python |
| --- | --- | --- | --- | --- | --- |
| Create/open/validate project | Yes | Startup shell | Yes | `project_create`, `project_open`, `project_reload`, `project_repair`, `project_summary`, `project_validate`, `project_set_package_trust` | `openvlsipy.create_project`, `openvlsipy.load_project` |
| Environment doctor, version, and help | Yes | — | `doctor` | `openvlsi_doctor`, `openvlsi_version`, `openvlsi_help` | Core API |
| Inspect layout cells/layers | Yes | Layout surface | Core API | `project_summary`, `layout_list`, `layout_info` | `Project.layout_cells`, `Project.layers` |
| Create layout cell | Yes | Layout surface | Yes | `layout_create`, `layout_create_procedural`, `layout_create_from_schematic` | `Project.create_layout_cell` |
| Add rectangle/polygon/port | Yes | Layout surface | Yes | `layout_add_layer`, `layout_add_rectangle`, `layout_add_polygon`, `layout_add_port`, `layout_add_text` | `LayoutBuilder` |
| Undo/redo transaction | Yes | Core-backed | Session-backed | `project_undo`, `project_redo` | Core-backed |
| Generate package PCell geometry | Yes | Devices panel | Core API | — | package `ihp_runtime.generate_cell`, `openvlsipy.pcells.generate_package_geometry` |
| Polygon Boolean/offset | Yes | Layout toolbar (Boolean) | Core API | — | Core API |
| Layout-versus-schematic check | Yes | Tools → Run LVS | `lvs` | `lvs_run` | `openvlsipy.run_lvs` |
| LVS device correspondence and binding | Yes | LVS report tabs + canvas context menus | `layout-device-links`, `layout-bind-device`, `layout-unbind-device` | `layout_device_links`, `layout_bind_device`, `layout_unbind_device` | `LayoutBuilder.device_links`, `LayoutBuilder.bind_device`, `LayoutBuilder.unbind_device` |
| Link existing schematic and layout cells | Yes | Schematic and layout Hierarchy context menus + empty layout canvas | `layout-link-schematic`, `layout-unlink-schematic` | `layout_link_schematic`, `layout_unlink_schematic` | `LayoutBuilder.link_schematic`, `LayoutBuilder.unlink_schematic` |
| LVS against text SPICE or HDL | Yes | Tools → Run LVS | `lvs` | `lvs_run` | Core API |
| Mixed-signal HDL capture | Yes | Schematic + Simulation surfaces | `schematic-add-hdl-instance`, `simulation-run` | `schematic_add_hdl_instance`, `simulation_run` | Core API |
| Mixed-signal co-simulation | Yes | Mixed-signal simulator | `simulation-run` | `simulation_run` | Core API |
| SPICE analyses (DC, AC, transient, OP, noise, TF) | Yes | Analysis selector + experiment dialog | `simulation-configure`, `simulation-run` | `simulation_create`, `simulation_update`, `simulation_run` | Core API |
| Corners, sweeps, and Monte Carlo | Yes | Experiment dialog | `simulation-corner-*`, `simulation-sweep-*`, `simulation-monte-carlo`, `simulation-experiment` | `simulation_update`, `simulation_corner_defaults`, `simulation_experiment` | Core API |
| Declarative measurements | Yes | Experiment dialog + Messages | `simulation-measure-add`, `simulation-measure` | `simulation_create`, `simulation_update`, `simulation_measure` | Core API |
| Interactive waveform analysis | Yes | Graph zoom/pan, cursors, FFT/dB/phase, derived traces, run overlays, markers | `simulation-graph-update`, `simulation-graph-derive`, `simulation-graph-overlay`, `simulation-graph-marker-add`, `simulation-runs` | `simulation_graph_update`, `simulation_waveform`, `simulation_runs` | Core API |
| High-level component authoring | Yes | Schematic canvas | `schematic-add-component`, `schematic-add-circuit` | `schematic_add_component`, `schematic_add_circuit` | Core API |
| Parameterized schematic cells | Yes | Schematic Properties parameters | `schematic-set-cell-parameter`, `schematic-remove-cell-parameter`, `schematic-set-parameter` | `schematic_set_cell_parameter`, `schematic_remove_cell_parameter`, `schematic_set_parameter` | `SchematicBuilder.set_cell_parameter`, `SchematicBuilder.remove_cell_parameter`, `SchematicBuilder.set_parameter` |
| Schematic editing | Yes | Schematic canvas | Schematic commands | `schematic_create`, `schematic_create_text`, `schematic_create_systemverilog`, `schematic_set_text`, `schematic_add_symbol`, `schematic_add_pin`, `schematic_add_instance`, `schematic_add_net`, `schematic_delete`, `schematic_list`, `schematic_info`, `schematic_netlist` | `Project.create_schematic_cell`, `SchematicBuilder` |
| Schematic hierarchy wrap | Yes | Wrap into Symbol | `schematic-wrap` | `schematic_wrap` | `SchematicBuilder.wrap` |
| Layout shape duplicate / array / arrange | Yes | Duplicate, Create Array, Arrange | `layout-duplicate`, `layout-array`, `layout-arrange` | `layout_duplicate`, `layout_array`, `layout_arrange` | `LayoutBuilder.duplicate`, `LayoutBuilder.array`, `LayoutBuilder.arrange` |
| Schematic validation | Yes | Diagnostics | `schematic-validate` | `schematic_validate`, `schematic_validate_hierarchy` | Core API |
| Simulation configuration and execution | Yes | Analysis selector + experiment dialog | Simulation commands | `simulation_create`, `simulation_update`, `simulation_run`, `simulation_experiment` | `Project.create_simulation`, `Project.run_simulation` |
| SPICE import and hierarchy | Yes | Schematic import | `schematic-import-spice`, `schematic-add-spice-instance` | `schematic_import_spice`, `schematic_add_spice_instance` | Core API |
| Stored waveform sampling | Yes | Graph/result inspection | `simulation-trace` | `simulation_trace`, `simulation_signals`, `simulation_result` | Core API |
| Create/inspect implementation runs (pins, macros, top-level pins) | Yes | Physical Design | `implementation-create`, `implementation-update`, `implementation-list`, `implementation-status`, `implementation-top-level-pins` | `implementation_create`, `implementation_update`, `implementation_list`, `implementation_status`, `implementation_top_level_pins` | `Project.create_implementation`, `Project.implementation_runs`, `Project.implementation_top_level_pins`, `ImplementationConfig.pins`, `ImplementationConfig.macros` |
| Prepare and execute OpenROAD/Yosys stages | Yes | Physical Design (run-to-stage per row / Run all / Cancel) | `implementation-prepare`, `implementation-map`, `implementation-run`, `implementation-log`, `implementation-cancel` | `implementation_prepare`, `implementation_map`, `implementation_run`, `implementation_log`, `implementation_cancel`, `implementation_toolchain` | `Project.run_implementation` |
| Create a digital device from final GDS/OASIS | Yes | CLI/MCP/Python | `implementation-import` | `implementation_import_layout` | `Project.import_implementation_layout` |
| Stream final GDS | Yes | Physical Design artifacts | `implementation-export-gds` | `implementation_export_gds` | Core API |
| Run DRC with a PDK deck | Yes | Tools → Run DRC | `drc` | `drc_run` | `run_layout_drc`, `LocalVerificationAdapter` |
| PDK package inspection and OSDI build | Yes | Package manager | `pdk-info`, `pdk-build` | `pdk_info`, `pdk_build` | Core API |
| Package discovery, install, and lockfiles | Yes | Package manager | `openvlsi-pkg` | — | `PackageManager` |
| Import/export GDSII or OASIS hierarchy | Yes | Layout interchange | `layout-import-gds`, `layout-export-gds` | `layout_import_gds`, `layout_export_gds` | Core API |
| Spatial query | Planned | Layout integration | Core API | — | Core API |

Python bindings are an optional `openvlsipy` build surface because nanobind and
Python development headers are not required by the core, GUI, CLI, or MCP builds.
The module supports project creation/loading, identity and schema inspection,
layout-cell and layer inspection, mutation through a layout builder, validation,
implementation-run creation/execution/DEF import, an IHP PCell runtime used by
the IHP package's device generator, and a generic package PCell runtime used by
the Sky130 and GF180MCU OpenVLSI-native generators.

The geometry implementation owns all public polygon and transform types. It
uses deterministic integer operations and delegates polygon Boolean operations
and offsetting to Clipper2 behind the `GeometryKernel` adapter; no Clipper2 type
appears in a public header.
