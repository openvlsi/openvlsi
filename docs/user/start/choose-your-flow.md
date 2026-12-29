# Choose your flow

OpenVLSI uses one project model and three design flows. Pick the one that
matches the work; the shared tools and reference pages apply to all of them.

<div class="openvlsi-gallery">
<a href="../analog/index.html"><img src="../../_static/tutorials/first-schematic.png" alt="Analog schematic"/><span>Analog &amp; custom layout</span></a>
<a href="../mixed-signal/index.html"><img src="../../_static/tutorials/mixed-signal-simulation.png" alt="Mixed-signal simulation"/><span>Mixed-signal</span></a>
<a href="../digital/index.html"><img src="../../_static/tutorials/physical-design.png" alt="Digital physical design"/><span>Digital RTL-to-GDS</span></a>
</div>

| Flow | Start here | Use it for |
| --- | --- | --- |
| **Analog** | {doc}`/user/analog/index` | Drawn schematics, SPICE, custom layout, DRC/LVS, PEX. |
| **Mixed-signal** | {doc}`/user/mixed-signal/index` | Analog schematics with SystemVerilog blocks and co-simulation. |
| **Digital** | {doc}`/user/digital/index` | SystemVerilog, synthesis, floorplan-to-final, testbenches. |
| **Automation** | {doc}`/user/automation/index` | CLI, Python, MCP, agents, procedural layout. |

## Shared first steps

1. {doc}`/user/start/getting-started` — install and create a project.
2. {doc}`/user/start/workspace` — the window, hierarchy, and properties.
3. {doc}`/user/shared/packages` — install a PDK if you need process layers,
   devices, DRC, or LVS.

## Analog path

Schematic → simulation → layout → verification. Start with
{doc}`/user/analog/tutorials/rc-filter`, then
{doc}`/user/analog/tutorials/layout`.

## Mixed-signal path

Start with the analog schematic and simulation pages, then add HDL blocks with
{doc}`/user/mixed-signal/schematic` and run the loop with
{doc}`/user/mixed-signal/simulation`.

## Digital path

HDL → synthesis → physical design → testbenches. Start with
{doc}`/user/digital/tutorials/counter`.
