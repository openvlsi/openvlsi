# User Guide

OpenVLSI is one design environment with three flows — analog, mixed-signal, and
digital — on the same validated project model. Use the desktop application,
`openvlsi-cli`, the Python API, or an agent; all of them read and write the same
files.

If you are building OpenVLSI from source or extending the core, use the
{doc}`/developer/index` instead.

## Choose your flow

<div class="openvlsi-gallery">
<a href="analog/index.html"><img src="../_static/tutorials/first-schematic.png" alt="Analog schematic"/><span>Analog &amp; custom layout</span></a>
<a href="mixed-signal/index.html"><img src="../_static/tutorials/mixed-signal-simulation.png" alt="Mixed-signal simulation"/><span>Mixed-signal</span></a>
<a href="digital/index.html"><img src="../_static/tutorials/physical-design.png" alt="Digital physical design"/><span>Digital RTL-to-GDS</span></a>
<a href="automation/index.html"><img src="../_static/tutorials/layout-workspace.png" alt="Automation"/><span>Automation &amp; agents</span></a>
</div>

## Start here

```{toctree}
:maxdepth: 1

start/getting-started
start/choose-your-flow
start/workspace
```

## Common tasks

| I want to… | Start with |
| --- | --- |
| Build OpenVLSI from source | {doc}`/developer/building` |
| Create a project | {doc}`/user/start/getting-started` |
| Draw and simulate an analog circuit | {doc}`/user/analog/tutorials/rc-filter` |
| Add an HDL block to a schematic | {doc}`/user/mixed-signal/schematic` |
| Run RTL through physical design | {doc}`/user/digital/tutorials/counter` |
| Install a PDK package | {doc}`/user/shared/packages` |
| Automate with CLI, Python, or MCP | {doc}`/user/automation/index` |
| Troubleshoot an error | {doc}`/user/reference/troubleshooting` |

## Design flows

```{toctree}
:maxdepth: 1

analog/index
mixed-signal/index
digital/index
```

## Shared workflows and reference

```{toctree}
:maxdepth: 1

shared/index
reference/index
```

## Automation

```{toctree}
:maxdepth: 1

automation/index
```

## Related

- {doc}`/project/vision` — why OpenVLSI is organized around one canonical core.
- {doc}`/developer/architecture` — technical contracts behind the interfaces.
- {doc}`/developer/building` — build, test, and documentation workflow.
