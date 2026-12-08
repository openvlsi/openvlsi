# Workspace and projects

The `openvlsi` window is one workspace for schematics, layouts, simulation,
verification, packages, and generated digital flow. Everything is stored in the
same project files, so the GUI, CLI, Python API, and agents see the same design.

<figure>
<video class="openvlsi-video" width="1280" height="800" autoplay loop muted playsinline controls
       poster="../../_static/tutorials/workspace.png"
       aria-label="OpenVLSI workspace tour">
  <source src="../../_static/tutorials/workspace-demo.mp4" type="video/mp4">
  Your browser does not support the video tag; <a href="../../_static/tutorials/workspace-demo.mp4">download the clip</a>.
</video>
<figcaption>The workspace: project hierarchy on the left, active document in the center,
properties on the right, and the Agent/Messages/Jobs dock at the bottom.</figcaption>
</figure>

## The workspace

| Area | What it does |
| --- | --- |
| **Project / Hierarchy** | Project files and cell hierarchy. Click a cell to open it. |
| **Document tabs** | Schematic, layout, simulation, HDL, synthesis, and physical-design views. |
| **Properties** | Editable parameters for the selected object or the active cell. |
| **Layers / Devices** | Layout layer visibility, layer creation, and PDK devices. |
| **Jobs / Messages / Reports** | Long-running work, logs, DRC, LVS, and timing results. |
| **Agent** | Optional chat panel for agent workflows. |

Use the **+** button in a Hierarchy panel to create a schematic, layout, or
procedural layout. Use **Ctrl+K** to open the command palette.

## Start a project

```{figure} /_static/tutorials/project-create.png
:alt: Create Project dialog
:width: 70%
:align: center

**File → New Project** creates the project folder and its `sch/`, `lay/`,
`impl/`, `sim/`, `scripts/`, and `build/` directories.
```

1. Choose **Create Project** on the startup view, or **File → New Project**.
2. Enter a project name and folder. Keep **Create project folder** enabled to
   create the project directory for you.
3. Open a recent project from the startup view, or use **File → Open Project**.

Opening a project validates its schema, package dependencies, and PDK
availability. Missing packages are reported before the project opens.

Project files are readable JSON sidecars with stable IDs. Symbol artwork lives
beside the schematics in `sch/artwork/` and is referenced by path. The GUI, CLI,
Python API, and MCP server all read and write the same files; there is no import
or sync step between them.

## Jobs, messages, and reports

Long-running work — simulation, synthesis, DRC, LVS, routing — runs in the
background and reports in **Jobs**. Logs and diagnostics appear in **Messages**;
DRC, LVS, and timing results appear in **Reports**. Failures show the underlying
tool output instead of a generic success message.

## Choose your flow

- **Analog** — drawn schematics, SPICE simulation, custom layout, DRC/LVS.
- **Mixed-signal** — analog schematics with SystemVerilog blocks.
- **Digital** — HDL, synthesis, physical design, and testbenches.

The same workspace, package manager, CLI, Python API, and agents serve all
three. See {doc}`/user/start/choose-your-flow` for the track overview.

## Next

- {doc}`/user/start/getting-started` — install-to-project steps.
- {doc}`/user/analog/index` — analog flow.
- {doc}`/user/mixed-signal/index` — mixed-signal flow.
- {doc}`/user/digital/index` — digital flow.
- {doc}`/user/reference/shortcuts` — keyboard shortcuts.
