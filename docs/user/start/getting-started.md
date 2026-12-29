# Getting Started

OpenVLSI is a programmable integrated-circuit design environment. The `openvlsi`
desktop application, `openvlsi-cli`, Python bindings, MCP server, and agent tools
all operate on the same validated project model.

This page gets you from an installed build to a running project. Then pick a
flow in {doc}`/user/start/choose-your-flow`.

## Before you begin

You need an OpenVLSI build on your `PATH`:

- `openvlsi` — the desktop application.
- `openvlsi-cli` — headless project, design, simulation, and verification commands.
- `openvlsi-pkg` — package and PDK management.
- `openvlsi-mcp` — the optional MCP server for agents.

If you do not have binaries yet, follow {doc}`/developer/building`. Tagged
releases publish a Windows installer, a macOS zip with `OpenVLSI.app`, and a
Linux archive with the four executables and shared resources.

## Launch the application

```sh
openvlsi
```

When no project is open, the startup view lists recent projects and actions to
create or open one.

<figure>
<video class="openvlsi-video" width="1280" height="800" autoplay loop muted playsinline controls
       poster="../../_static/tutorials/workspace.png"
       aria-label="OpenVLSI workspace tour">
  <source src="../../_static/tutorials/workspace-demo.mp4" type="video/mp4">
  Your browser does not support the video tag; <a href="../../_static/tutorials/workspace-demo.mp4">download the clip</a>.
</video>
<figcaption>The desktop workspace with a schematic open.</figcaption>
</figure>

See {doc}`/user/start/workspace` for the panels and document tabs.

## Create a project

1. Choose **Create Project**, or **File → New Project**.
2. Enter a project name and folder.
3. Keep **Create project folder** enabled to create the directory for you.
4. Confirm. The project is initialized with:

```text
project.ovpro
sch/        schematic cells (*.ovsch, text SPICE, SystemVerilog)
sch/artwork/ symbol artwork referenced by schematic cells
lay/        layout cells (*.ovlay) and procedural layouts
impl/       implementation runs (*.ovimpl)
sim/        simulations (*.ovsim)
scripts/    project-level Python scripts
build/      generated outputs and simulation results
.gitignore
AGENTS.md
```

Opening a project validates its schema, package dependencies, and PDK
availability. Missing packages are reported before the project opens.

```sh
openvlsi-cli project-create ./demo "Demo"
openvlsi-cli project-validate ./demo
```

## Pick a flow

| If you want to… | Start with |
| --- | --- |
| Draw and simulate analog circuits, then lay them out | {doc}`/user/analog/index` |
| Combine analog with SystemVerilog blocks | {doc}`/user/mixed-signal/index` |
| Take RTL through synthesis and physical design | {doc}`/user/digital/index` |
| Script or automate a flow | {doc}`/user/automation/index` |

Each track opens with a one-screen overview, then the task pages and a complete
tutorial.

## First tutorials

- {doc}`/user/analog/tutorials/rc-filter` — draw and simulate an RC filter.
- {doc}`/user/analog/tutorials/hierarchy` — wrap a circuit into a reusable symbol.
- {doc}`/user/analog/tutorials/layout` — draw a layout and plan devices.
- {doc}`/user/mixed-signal/tutorials/pwm-dac` — PWM DAC with an HDL block.
- {doc}`/user/digital/tutorials/counter` — counter from RTL to GDS.

## Install a PDK package

Simulation and layouts that use process devices need a PDK package. The bundled
index provides IHP SG13G2, SKY130, and GF180MCU packages; install or activate one
under **Project → Manage Packages**. External Git packages can be installed with
`openvlsi-pkg install`; see {doc}`/user/shared/packages` for details.

After installing IHP SG13G2, build and verify it before using its layers,
devices, DRC, or LVS:

```sh
openvlsi-cli pdk-build ihp-sg13g2
openvlsi-cli pdk-info ihp-sg13g2 --probe
```

To pin installed packages in a lockfile, use the `name=constraint` form:

```sh
openvlsi-pkg resolve ~/.openvlsi/packages 0.1.0 "ihp.sg13g2=*"
```

## Check the environment

```sh
openvlsi-cli doctor ./demo --probe
```

`doctor` reports Python, ngspice, Icarus Verilog, installed PDKs, model files,
Liberty libraries, and implementation readiness.

## Next

- {doc}`/user/start/workspace` — the window, hierarchy, and properties.
- {doc}`/user/start/choose-your-flow` — compare the three flows.
- {doc}`/user/reference/troubleshooting` — common errors and fixes.
- {doc}`/project/vision` — why OpenVLSI uses one canonical core.
