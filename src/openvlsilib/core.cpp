#include "openvlsilib/core.hpp"

#include "openvlsilib/implementation.hpp"

#include "build_info_config.hpp"
#include <atomic>
#include <chrono>
#include <openssl/evp.h>

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <locale>
#include <nlohmann/json.hpp>
#include <set>
#include <spdlog/spdlog.h>
#include <sstream>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#ifndef _WIN32
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#else
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace openvlsi {
using json = nlohmann::ordered_json;

ProjectError::ProjectError(std::string code, std::string message)
    : std::runtime_error(message), code_(std::move(code)) {}
const std::string &ProjectError::code() const noexcept { return code_; }

const char *diagnosticSeverityName(Diagnostic::Severity severity) {
    switch (severity) {
    case Diagnostic::Severity::info:
        return "info";
    case Diagnostic::Severity::warning:
        return "warning";
    case Diagnostic::Severity::error:
        return "error";
    }
    return "error";
}

bool hasErrors(const std::vector<Diagnostic> &diagnostics) {
    for (const auto &diagnostic : diagnostics)
        if (diagnostic.severity == Diagnostic::Severity::error)
            return true;
    return false;
}

double DatabaseUnits::toNanometers(Coordinate value) const {
    if (denominator == 0)
        throw ProjectError("project.units", "Database unit denominator must not be zero");
    return static_cast<double>(value) * static_cast<double>(nanometers_per_unit) / static_cast<double>(denominator);
}
bool DatabaseUnits::valid() const { return nanometers_per_unit > 0 && denominator > 0; }
bool Rect::valid() const { return width > 0 && height > 0; }

std::string orientationName(Orientation value) {
    switch (value) {
    case Orientation::r0:
        return "r0";
    case Orientation::r90:
        return "r90";
    case Orientation::r180:
        return "r180";
    case Orientation::r270:
        return "r270";
    case Orientation::mx:
        return "mx";
    case Orientation::my:
        return "my";
    case Orientation::m45:
        return "m45";
    case Orientation::m135:
        return "m135";
    }
    throw ProjectError("project.orientation", "Unknown orientation value");
}

ObjectId Project::nextId() {
    ObjectId highest = 0;
    auto update = [&highest](ObjectId id) { highest = std::max(highest, id); };
    for (const auto &[id, cell] : schematicCells) {
        update(id);
        for (const auto &parameter : cell.parameters)
            update(parameter.id);
        for (const auto &[symbolId, symbol] : cell.symbols) {
            update(symbolId);
            for (const auto &pin : symbol.pins)
                update(pin.id);
        }
        for (const auto &[instanceId, instance] : cell.instances) {
            update(instanceId);
            for (const auto &parameter : instance.parameters)
                update(parameter.id);
        }
        for (const auto &[netId, net] : cell.nets)
            update(netId);
        for (const auto &[commentId, _] : cell.comments)
            update(commentId);
    }
    for (const auto &[id, _] : layers)
        highest = std::max(highest, id);
    for (const auto &[id, cell] : layoutCells) {
        update(id);
        for (const auto &parameter : cell.parameters)
            update(parameter.id);
        for (const auto &[shapeId, shape] : cell.shapes)
            update(shapeId);
        for (const auto &[portId, port] : cell.ports)
            update(portId);
        for (const auto &[netId, net] : cell.nets)
            update(netId);
        for (const auto &[instanceId, instance] : cell.instances)
            update(instanceId);
        for (const auto &[deviceId, device] : cell.plannedDevices) {
            update(deviceId);
            for (const auto &parameter : device.parameters)
                update(parameter.id);
        }
        for (const auto &[connectionId, connection] : cell.plannedConnections)
            update(connectionId);
    }
    for (const auto &[id, layout] : proceduralLayouts) {
        update(id);
        for (const auto &parameter : layout.parameters)
            update(parameter.id);
    }
    for (const auto &[id, _] : implementationRuns)
        update(id);
    for (const auto &[id, sim] : simulations) {
        update(id);
        for (const auto &graph : sim.graphs)
            update(graph.id);
    }
    for (const auto &[id, _] : reports)
        update(id);
    lastIssuedId_ = std::max(lastIssuedId_, highest) + 1;
    return lastIssuedId_;
}

Coordinate Project::snap(Coordinate value) const {
    if (grid <= 0)
        throw ProjectError("project.grid", "Grid spacing must be positive");
    Coordinate quotient = value / grid;
    Coordinate remainder = value % grid;
    if (remainder < 0) {
        quotient -= 1;
        remainder += grid;
    }
    return remainder * 2 < grid ? quotient * grid : (quotient + 1) * grid;
}

std::vector<Diagnostic> Project::validate() const {
    std::vector<Diagnostic> result;
    if (identity.empty())
        result.push_back(
            {Diagnostic::Severity::error, "project.identity", "Project identity is required", std::nullopt});
    if (name.empty())
        result.push_back({Diagnostic::Severity::error, "project.name", "Project name is required", std::nullopt});
    if (!units.valid())
        result.push_back(
            {Diagnostic::Severity::error, "project.units", "Database units must be positive", std::nullopt});
    if (grid <= 0)
        result.push_back({Diagnostic::Severity::error, "project.grid", "Grid spacing must be positive", std::nullopt});
    {
        std::unordered_set<std::string> simulationNames;
        for (const auto &[simulationId, simulation] : simulations) {
            std::string key = simulation.name;
            for (auto &character : key)
                character = static_cast<char>(std::tolower(static_cast<unsigned char>(character)));
            if (simulation.name.empty())
                result.push_back({Diagnostic::Severity::error, "simulation.name", "Simulation name must not be empty",
                                  simulationId});
            else if (!simulationNames.insert(key).second)
                result.push_back({Diagnostic::Severity::error, "simulation.name.duplicate",
                                  "Simulation name '" + simulation.name + "' is used more than once", simulationId});
        }
    }
    const auto normalizedName = [](std::string value) {
        std::transform(value.begin(), value.end(), value.begin(),
                       [](unsigned char character) { return static_cast<char>(std::tolower(character)); });
        return value;
    };
    std::unordered_set<std::string> schematicNames;
    std::unordered_set<std::string> layoutNames;
    std::unordered_set<std::string> proceduralNames;
    std::unordered_set<std::string> dependencyNames;
    for (const auto &dependency : packageDependencies) {
        if (dependency.empty()) {
            result.push_back({Diagnostic::Severity::error, "project.packages.name",
                              "Package dependency names must not be empty", std::nullopt});
            continue;
        }
        if (!dependencyNames.insert(dependency).second)
            result.push_back({Diagnostic::Severity::error, "project.packages.duplicate",
                              "Package dependency is listed more than once: " + dependency, std::nullopt});
    }
    std::unordered_set<std::string> trustedNames;
    for (const auto &package : trustedPackages) {
        if (package.empty()) {
            result.push_back({Diagnostic::Severity::error, "project.trust.name",
                              "Trusted package names must not be empty", std::nullopt});
            continue;
        }
        if (package.find_first_of("/\\") != std::string::npos) {
            result.push_back({Diagnostic::Severity::error, "project.trust.name",
                              "Trusted package names must not contain path separators: " + package, std::nullopt});
            continue;
        }
        if (!trustedNames.insert(package).second)
            result.push_back({Diagnostic::Severity::error, "project.trust.duplicate",
                              "Package is trusted more than once: " + package, std::nullopt});
    }
    for (const auto &[cellId, cell] : schematicCells) {
        if (cell.name.empty())
            result.push_back({Diagnostic::Severity::error, "schematic.name", "Schematic name is required", cellId});
        else if (!schematicNames.insert(normalizedName(cell.name)).second)
            result.push_back({Diagnostic::Severity::error, "schematic.name.duplicate",
                              "Schematic name is listed more than once: " + cell.name, cellId});
        if (cell.pdk.empty() || cell.pdk.find_first_of("/\\") != std::string::npos)
            result.push_back({Diagnostic::Severity::error, "schematic.pdk", "Schematic PDK is invalid", cellId});
        if (cell.textSchematic && cell.systemVerilogSchematic)
            result.push_back({Diagnostic::Severity::error, "schematic.source",
                              "A schematic cell cannot be both SPICE text and SystemVerilog", cellId});
        std::unordered_set<std::string> instanceNames;
        for (const auto &[instanceId, instance] : cell.instances) {
            if (instance.name.empty())
                result.push_back(
                    {Diagnostic::Severity::error, "schematic.instance.name", "Instance name is required", instanceId});
            else if (!instanceNames.insert(normalizedName(instance.name)).second)
                result.push_back({Diagnostic::Severity::error, "schematic.instance.name.duplicate",
                                  "Instance name is listed more than once: " + instance.name, instanceId});
            if (!cell.symbols.contains(instance.symbol))
                result.push_back({Diagnostic::Severity::error, "schematic.instance.symbol",
                                  "Instance references a missing symbol", instanceId});
        }
        std::unordered_map<ObjectId, ObjectId> pinNetOwners;
        for (const auto &[netId, net] : cell.nets) {
            std::unordered_set<ObjectId> pinIds;
            pinIds.reserve(cell.symbols.size() * 2);
            for (const auto &[_, symbol] : cell.symbols)
                for (const auto &pin : symbol.pins)
                    pinIds.insert(pin.id);
            std::unordered_set<ObjectId> seenInNet;
            for (auto pinId : net.pins) {
                if (!pinIds.contains(pinId))
                    result.push_back(
                        {Diagnostic::Severity::error, "schematic.net.pin", "Net references a missing pin", netId});
                if (!seenInNet.insert(pinId).second)
                    result.push_back({Diagnostic::Severity::error, "schematic.net.duplicate_pin",
                                      "Net lists the same pin more than once", netId});
                auto existing = pinNetOwners.find(pinId);
                if (existing != pinNetOwners.end() && existing->second != netId)
                    result.push_back({Diagnostic::Severity::error, "schematic.net.multi_assign",
                                      "Pin is assigned to more than one net in the same schematic", netId});
                else
                    pinNetOwners[pinId] = netId;
            }
            if (net.labelAnchor) {
                if (net.labelAnchor->fromPin == net.labelAnchor->toPin)
                    result.push_back({Diagnostic::Severity::error, "schematic.net.label_anchor",
                                      "Net label anchor must reference two different pins", netId});
                if (!std::isfinite(net.labelAnchor->fraction) || net.labelAnchor->fraction < 0.0 ||
                    net.labelAnchor->fraction > 1.0)
                    result.push_back({Diagnostic::Severity::error, "schematic.net.label_anchor",
                                      "Net label anchor fraction must be between 0 and 1", netId});
            }
        }
        (void)cellId;
    }
    const auto layoutNameKey = [](std::string value) {
        std::transform(value.begin(), value.end(), value.begin(),
                       [](unsigned char character) { return static_cast<char>(std::tolower(character)); });
        return value;
    };
    std::unordered_set<ObjectId> schematicInstanceIds;
    for (const auto &[_, schematic] : schematicCells) {
        for (const auto &[instanceId, __] : schematic.instances)
            schematicInstanceIds.insert(instanceId);
    }
    for (const auto &[cellId, cell] : layoutCells) {
        if (cell.name.empty())
            result.push_back({Diagnostic::Severity::error, "layout.name", "Layout name is required", cellId});
        else if (!layoutNames.insert(normalizedName(cell.name)).second)
            result.push_back({Diagnostic::Severity::error, "layout.name.duplicate",
                              "Layout name is listed more than once: " + cell.name, cellId});
        if (cell.schematicCell != 0 && !schematicCells.contains(cell.schematicCell))
            result.push_back({Diagnostic::Severity::warning, "layout.schematic_link.stale",
                              "Layout links to a missing schematic cell", cellId});
        std::unordered_set<std::string> instanceNames;
        std::unordered_map<ObjectId, int> instanceLinkCounts;
        std::unordered_map<ObjectId, int> plannedLinkCounts;
        for (const auto &[instanceId, instance] : cell.instances) {
            if (instance.name.empty())
                result.push_back({Diagnostic::Severity::error, "layout.instance.name",
                                  "Layout instance name is required", instanceId});
            else if (!instanceNames.insert(normalizedName(instance.name)).second)
                result.push_back({Diagnostic::Severity::error, "layout.instance.name.duplicate",
                                  "Layout instance name is listed more than once: " + instance.name, instanceId});
            if (!layoutCells.contains(instance.cell))
                result.push_back({Diagnostic::Severity::error, "layout.instance.cell",
                                  "Layout instance references a missing cell", instanceId});
            else if (instance.cell == cellId)
                result.push_back({Diagnostic::Severity::error, "layout.instance.cycle",
                                  "Layout cell cannot instantiate itself", instanceId});
            if (instance.schematicInstance != 0) {
                if (!schematicInstanceIds.contains(instance.schematicInstance))
                    result.push_back({Diagnostic::Severity::warning, "layout.device_link.stale",
                                      "Layout instance '" + instance.name + "' links to a missing schematic instance",
                                      instanceId});
                else
                    ++instanceLinkCounts[instance.schematicInstance];
            }
        }
        for (const auto &[deviceId, device] : cell.plannedDevices) {
            if (device.schematicInstance != 0) {
                if (!schematicInstanceIds.contains(device.schematicInstance))
                    result.push_back({Diagnostic::Severity::warning, "layout.device_link.stale",
                                      "Planned device '" + device.name + "' links to a missing schematic instance",
                                      deviceId});
                else
                    ++plannedLinkCounts[device.schematicInstance];
            }
        }
        for (const auto &[schematicInstance, count] : instanceLinkCounts) {
            if (count < 2)
                continue;
            for (const auto &[instanceId, instance] : cell.instances) {
                if (instance.schematicInstance == schematicInstance)
                    result.push_back({Diagnostic::Severity::warning, "layout.device_link.duplicate",
                                      "Layout instance '" + instance.name +
                                          "' shares its schematic link with another layout instance",
                                      instanceId});
            }
        }
        for (const auto &[schematicInstance, count] : plannedLinkCounts) {
            if (count < 2)
                continue;
            for (const auto &[deviceId, device] : cell.plannedDevices) {
                if (device.schematicInstance == schematicInstance)
                    result.push_back(
                        {Diagnostic::Severity::warning, "layout.device_link.duplicate",
                         "Planned device '" + device.name + "' shares its schematic link with another planned device",
                         deviceId});
            }
        }
        if (cell.reference) {
            if (cell.reference->path.empty())
                result.push_back({Diagnostic::Severity::error, "layout.reference.path",
                                  "Layout reference path is required", cellId});
            if (cell.reference->format != "gds" && cell.reference->format != "oasis")
                result.push_back({Diagnostic::Severity::error, "layout.reference.format",
                                  "Layout reference format must be gds or oasis", cellId});
        }
        std::set<std::string> layoutNetNames;
        for (const auto &[netId, net] : cell.nets) {
            if (net.name.empty())
                result.push_back(
                    {Diagnostic::Severity::error, "layout.net.name", "Layout net name is required", netId});
            else if (!layoutNetNames.insert(layoutNameKey(net.name)).second)
                result.push_back({Diagnostic::Severity::error, "layout.net.name.duplicate",
                                  "Layout net name is listed more than once: " + net.name, netId});
        }
        std::set<std::string> portNames;
        for (const auto &[portId, port] : cell.ports) {
            if (port.name.empty())
                result.push_back({Diagnostic::Severity::error, "layout.port.name", "Port name is required", portId});
            else if (!portNames.insert(layoutNameKey(port.name)).second)
                result.push_back({Diagnostic::Severity::error, "layout.port.name.duplicate",
                                  "Port name is listed more than once: " + port.name, portId});
            if (port.label.empty())
                result.push_back({Diagnostic::Severity::error, "layout.port.label", "Port label is required", portId});
            if (port.net != 0 && !cell.nets.contains(port.net))
                result.push_back(
                    {Diagnostic::Severity::error, "layout.port.net", "Port references a missing layout net", portId});
            if (port.sourceInstance != 0 || port.sourcePort != 0) {
                const auto instance = cell.instances.find(port.sourceInstance);
                if (instance == cell.instances.end())
                    result.push_back({Diagnostic::Severity::error, "layout.port.source_instance",
                                      "Promoted port references a missing layout instance", portId});
                else {
                    const auto child = layoutCells.find(instance->second.cell);
                    if (child == layoutCells.end() || !child->second.ports.contains(port.sourcePort))
                        result.push_back({Diagnostic::Severity::error, "layout.port.source_port",
                                          "Promoted port references a missing child port", portId});
                }
            }
        }
        for (const auto &[shapeId, shape] : cell.shapes) {
            if (shape.net && *shape.net != 0 && !cell.nets.contains(*shape.net))
                result.push_back({Diagnostic::Severity::error, "layout.shape.net",
                                  "Shape references a missing layout net", shapeId});
            if (!layers.contains(shape.layer))
                result.push_back(
                    {Diagnostic::Severity::error, "layout.shape.layer", "Shape references a missing layer", shapeId});
            if (shape.routedConnection != 0 && !cell.plannedConnections.contains(shape.routedConnection))
                result.push_back({Diagnostic::Severity::error, "layout.shape.routed_connection",
                                  "Routed path references a missing planned connection", shapeId});
            if ((!shape.polygon.empty() && shape.polygon.size() < 3) ||
                (shape.polygon.empty() && !shape.rectangle.valid()))
                result.push_back({Diagnostic::Severity::error, "layout.shape.geometry",
                                  "Shape rectangle must have positive dimensions", shapeId});
            if (!shape.text.empty() && !shape.centerline.empty())
                result.push_back({Diagnostic::Severity::error, "layout.text.geometry",
                                  "Text cannot also be a routed path", shapeId});
            if (!shape.centerline.empty()) {
                if (shape.centerline.size() < 2 || shape.width <= 0)
                    result.push_back({Diagnostic::Severity::error, "layout.path.geometry",
                                      "Path must have at least two points and a positive width", shapeId});
                if (!shape.segmentLayers.empty() && shape.segmentLayers.size() != shape.centerline.size() - 1)
                    result.push_back({Diagnostic::Severity::error, "layout.path.layers",
                                      "Path segment layer count does not match its points", shapeId});
                if (!shape.segmentWidths.empty() && shape.segmentWidths.size() != shape.centerline.size() - 1)
                    result.push_back({Diagnostic::Severity::error, "layout.path.widths",
                                      "Path segment width count does not match its points", shapeId});
                if (std::any_of(shape.segmentWidths.begin(), shape.segmentWidths.end(),
                                [](Coordinate width) { return width <= 0; }))
                    result.push_back({Diagnostic::Severity::error, "layout.path.widths",
                                      "Path segment widths must be positive", shapeId});
                if (!shape.pointVias.empty() && shape.pointVias.size() != shape.centerline.size())
                    result.push_back({Diagnostic::Severity::error, "layout.path.vias",
                                      "Path via count does not match its points", shapeId});
                for (std::size_t index = 0; index + 1 < shape.centerline.size(); ++index) {
                    if (!layers.contains(shape.layerForSegment(index))) {
                        result.push_back({Diagnostic::Severity::error, "layout.path.layer",
                                          "Path segment references a missing layer", shapeId});
                        break;
                    }
                }
                for (const auto &vias : shape.pointVias) {
                    bool missing = false;
                    for (const auto layer : vias) {
                        if (!layers.contains(layer)) {
                            missing = true;
                            break;
                        }
                    }
                    if (missing) {
                        result.push_back({Diagnostic::Severity::error, "layout.path.via",
                                          "Path via references a missing layer", shapeId});
                        break;
                    }
                }
            }
        }
        for (const auto &[portId, port] : cell.ports) {
            if (port.layer == 0 || !layers.contains(port.layer))
                result.push_back(
                    {Diagnostic::Severity::error, "layout.port.layer", "Port references a missing layer", portId});
            if (!port.rectangle.valid())
                result.push_back({Diagnostic::Severity::error, "layout.port.geometry",
                                  "Port rectangle must have positive dimensions", portId});
        }
        for (const auto &[deviceId, device] : cell.plannedDevices) {
            if (device.width <= 0 || device.height <= 0)
                result.push_back({Diagnostic::Severity::error, "layout.planned_device.geometry",
                                  "Planned device must have positive dimensions", deviceId});
            for (const auto &[_, netId] : device.terminals) {
                if (netId != 0 && !cell.nets.contains(netId))
                    result.push_back({Diagnostic::Severity::error, "layout.planned_device.terminal",
                                      "Planned device terminal references a missing layout net", deviceId});
            }
        }
        const auto endpointExists = [&](ObjectId endpoint, ObjectId port) {
            if (cell.plannedDevices.contains(endpoint) || cell.ports.contains(endpoint))
                return true;
            const auto instance = cell.instances.find(endpoint);
            if (instance == cell.instances.end())
                return false;
            if (port == 0)
                return true;
            const auto child = layoutCells.find(instance->second.cell);
            return child != layoutCells.end() && child->second.ports.contains(port);
        };
        for (const auto &[connectionId, connection] : cell.plannedConnections) {
            if (!endpointExists(connection.from, connection.fromPort) ||
                !endpointExists(connection.to, connection.toPort))
                result.push_back({Diagnostic::Severity::error, "layout.planned_connection.device",
                                  "Planned connection references a missing device or layout instance", connectionId});
            if (connection.from == connection.to)
                result.push_back({Diagnostic::Severity::error, "layout.planned_connection.self",
                                  "Planned connection must join two different devices", connectionId});
            if (connection.net != 0 && !cell.nets.contains(connection.net))
                result.push_back({Diagnostic::Severity::error, "layout.planned_connection.net",
                                  "Planned connection references a missing layout net", connectionId});
        }
        (void)cellId;
    }
    for (const auto &[layoutId, layout] : proceduralLayouts) {
        if (layout.name.empty())
            result.push_back({Diagnostic::Severity::error, "layout.procedural.name",
                              "Procedural layout name is required", layoutId});
        else if (!proceduralNames.insert(normalizedName(layout.name)).second ||
                 layoutNames.contains(normalizedName(layout.name)))
            result.push_back({Diagnostic::Severity::error, "layout.name.duplicate",
                              "Layout name is listed more than once: " + layout.name, layoutId});
        if (layout.pdk.empty() || layout.pdk.find_first_of("/\\") != std::string::npos)
            result.push_back(
                {Diagnostic::Severity::error, "layout.procedural.pdk", "Procedural layout PDK is invalid", layoutId});
        if (!layoutCells.contains(layout.generatedCell))
            result.push_back({Diagnostic::Severity::error, "layout.procedural.generated",
                              "Procedural layout references a missing generated layout cell", layoutId});
    }
    std::unordered_set<std::string> implementationNames;
    for (const auto &[runId, run] : implementationRuns) {
        if (run.name.empty()) {
            result.push_back(
                {Diagnostic::Severity::error, "implementation.name", "Implementation run name is required", runId});
        } else if (!implementationNames.insert(run.name).second) {
            result.push_back({Diagnostic::Severity::error, "implementation.name.duplicate",
                              "Implementation run name is listed more than once: " + run.name, runId});
        }
        for (auto diagnostic : validateImplementationConfig(*this, run.config)) {
            diagnostic.object = runId;
            result.push_back(std::move(diagnostic));
        }
        if (run.resultLayout != 0 && !layoutCells.contains(run.resultLayout))
            result.push_back({Diagnostic::Severity::error, "implementation.result_layout",
                              "Implementation run references a missing result layout", runId});
        const auto normalized = std::filesystem::path(run.directory).lexically_normal();
        if (!run.directory.empty() && (normalized.empty() || normalized.is_absolute() ||
                                       (normalized.begin() != normalized.end() && *normalized.begin() == "..")))
            result.push_back({Diagnostic::Severity::error, "implementation.directory",
                              "Implementation run directory must stay inside the project", runId});
    }
    std::unordered_set<std::string> reportNames;
    for (const auto &[reportId, report] : reports) {
        if (report.name.empty())
            result.push_back(
                {Diagnostic::Severity::error, "report.name", "Simulation script name is required", reportId});
        else if (!reportNames.insert(report.name).second)
            result.push_back({Diagnostic::Severity::error, "report.name.duplicate",
                              "Simulation script name is listed more than once: " + report.name, reportId});
        const auto normalized = std::filesystem::path(report.path).lexically_normal();
        const auto first = normalized.begin();
        const bool inScriptsDirectory = first != normalized.end() && first->string() == "scripts";
        if (report.path.empty() || normalized.empty() || normalized.is_absolute() || !inScriptsDirectory ||
            normalized.extension() != ".py")
            result.push_back({Diagnostic::Severity::error, "script.path",
                              "Simulation script path must be a relative Python file inside scripts/", reportId});
    }
    return result;
}

bool Project::trustsPackage(const std::string &package) const {
    return !package.empty() &&
           std::find(trustedPackages.begin(), trustedPackages.end(), package) != trustedPackages.end();
}

static const char *pinDirectionName(PinDirection direction);
static PinDirection parsePinDirection(const std::string &value);

static void put(json &j, const Pin &v) {
    j = {{"id", v.id}, {"name", v.name}, {"x", v.x}, {"y", v.y}};
    if (v.direction != PinDirection::right)
        j["direction"] = pinDirectionName(v.direction);
    if (v.width != 1)
        j["width"] = v.width;
    if (!v.widthKnown)
        j["width_known"] = false;
}
static void put(json &j, const Parameter &v) { j = {{"id", v.id}, {"name", v.name}, {"value", v.value}}; }
static void put(json &j, const Rect &v) { j = {{"x", v.x}, {"y", v.y}, {"width", v.width}, {"height", v.height}}; }

namespace {

json parameterArray(const std::vector<Parameter> &parameters) {
    json result = json::array();
    for (const auto &parameter : parameters) {
        json entry;
        put(entry, parameter);
        result.push_back(std::move(entry));
    }
    return result;
}

json projectDocument(const Project &project) {
    json j;
    j["format"] = "openvlsi-project";
    j["schema_version"] = Project::schemaVersion;
    j["identity"] = project.identity;
    j["name"] = project.name;
    j["grid"] = project.grid;
    j["units"] = {{"nanometers_per_unit", project.units.nanometers_per_unit},
                  {"denominator", project.units.denominator}};
    if (!project.packageDependencies.empty())
        j["package_dependencies"] = project.packageDependencies;
    if (!project.trustedPackages.empty())
        j["trusted_packages"] = project.trustedPackages;

    if (!project.layers.empty()) {
        j["layers"] = json::array();
        for (const auto &[id, layer] : project.layers) {
            json entry = {{"id", id}, {"name", layer.name}, {"number", layer.number}, {"datatype", layer.datatype}};
            if (!layer.color.empty())
                entry["color"] = layer.color;
            if (layer.pattern != -1)
                entry["pattern"] = layer.pattern;
            if (!layer.visible)
                entry["visible"] = false;
            if (layer.layout != 0)
                entry["layout"] = layer.layout;
            if (!layer.pdk.empty())
                entry["pdk"] = layer.pdk;
            if (!layer.stack.empty())
                entry["stack"] = layer.stack;
            if (layer.minimumWidth != 0)
                entry["minimum_width"] = layer.minimumWidth;
            j["layers"].push_back(std::move(entry));
        }
    }

    if (!project.schematicCells.empty()) {
        j["schematic_cells"] = json::array();
        for (const auto &[id, cell] : project.schematicCells) {
            json c = {{"id", id}, {"name", cell.name}};
            if (!cell.pdk.empty() && cell.pdk != genericPdkId)
                c["pdk"] = cell.pdk;
            if (cell.systemVerilogSchematic) {
                c["kind"] = "systemverilog";
                c["source"] = cell.systemVerilogText;
            } else if (cell.textSchematic) {
                c["kind"] = "text";
                c["source"] = cell.spiceText;
            } else {
                c["kind"] = "drawn";
            }
            if (!cell.spiceSourcePath.empty() && cell.isTextSource())
                c["source_path"] = cell.spiceSourcePath;
            if (!cell.parameters.empty())
                c["parameters"] = parameterArray(cell.parameters);
            if (!cell.symbols.empty()) {
                c["symbols"] = json::array();
                for (const auto &[sid, symbol] : cell.symbols) {
                    json s = {{"id", sid}, {"name", symbol.name}};
                    if (!symbol.artwork.empty())
                        s["artwork"] = symbol.artwork;
                    if (symbol.sourceCell != 0)
                        s["cell"] = symbol.sourceCell;
                    if (symbol.label)
                        s["label"] = {{"x", symbol.label->x}, {"y", symbol.label->y}};
                    if (!symbol.pins.empty()) {
                        s["pins"] = json::array();
                        for (const auto &pin : symbol.pins) {
                            json p;
                            put(p, pin);
                            s["pins"].push_back(std::move(p));
                        }
                    }
                    c["symbols"].push_back(std::move(s));
                }
            }
            if (!cell.instances.empty()) {
                c["instances"] = json::array();
                for (const auto &[iid, instance] : cell.instances) {
                    json item = {{"id", iid},
                                 {"symbol", instance.symbol},
                                 {"name", instance.name},
                                 {"x", instance.x},
                                 {"y", instance.y}};
                    if (instance.orientation != Orientation::r0)
                        item["orientation"] = orientationName(instance.orientation);
                    if (!instance.parameters.empty())
                        item["parameters"] = parameterArray(instance.parameters);
                    c["instances"].push_back(std::move(item));
                }
            }
            if (!cell.nets.empty()) {
                c["nets"] = json::array();
                for (const auto &[nid, net] : cell.nets) {
                    json item = {{"id", nid}, {"name", net.name}};
                    if (!net.pins.empty())
                        item["pins"] = net.pins;
                    if (net.x != 0)
                        item["x"] = net.x;
                    if (net.y != 0)
                        item["y"] = net.y;
                    if (net.labelAnchor) {
                        item["label_anchor"] = {{"from_pin", net.labelAnchor->fromPin},
                                                {"to_pin", net.labelAnchor->toPin},
                                                {"fraction", net.labelAnchor->fraction},
                                                {"side_b", net.labelAnchor->sideB}};
                    }
                    c["nets"].push_back(std::move(item));
                }
            }
            if (!cell.comments.empty()) {
                c["comments"] = json::array();
                for (const auto &[cid, comment] : cell.comments) {
                    json item = {{"id", cid}, {"text", comment.text}};
                    if (comment.x != 0)
                        item["x"] = comment.x;
                    if (comment.y != 0)
                        item["y"] = comment.y;
                    c["comments"].push_back(std::move(item));
                }
            }
            j["schematic_cells"].push_back(std::move(c));
        }
    }

    if (!project.layoutCells.empty()) {
        j["layout_cells"] = json::array();
        for (const auto &[id, cell] : project.layoutCells) {
            json c = {{"id", id}, {"name", cell.name}};
            if (!cell.pdk.empty() && cell.pdk != genericPdkId)
                c["pdk"] = cell.pdk;
            if (!cell.stack.empty())
                c["stack"] = cell.stack;
            if (cell.library)
                c["library"] = true;
            if (cell.readOnly)
                c["read_only"] = true;
            if (cell.reference) {
                c["reference"] = {{"path", cell.reference->path},
                                  {"format", cell.reference->format},
                                  {"top_cell", cell.reference->topCell}};
            }
            if (!cell.device.empty())
                c["device"] = cell.device;
            if (cell.generatedBy != 0)
                c["generated_by"] = cell.generatedBy;
            if (cell.schematicCell != 0)
                c["schematic_cell"] = cell.schematicCell;
            if (!cell.parameters.empty())
                c["parameters"] = parameterArray(cell.parameters);
            if (!cell.shapes.empty()) {
                c["shapes"] = json::array();
                for (const auto &[sid, shape] : cell.shapes) {
                    json s = {{"id", sid}, {"layer", shape.layer}};
                    if (shape.rectangle.valid()) {
                        s["rectangle"] = json::object();
                        put(s["rectangle"], shape.rectangle);
                    }
                    if (shape.net)
                        s["net"] = *shape.net;
                    if (!shape.polygon.empty()) {
                        s["polygon"] = json::array();
                        for (const auto &point : shape.polygon)
                            s["polygon"].push_back({{"x", point.x}, {"y", point.y}});
                    }
                    if (!shape.centerline.empty()) {
                        s["centerline"] = json::array();
                        for (const auto &point : shape.centerline)
                            s["centerline"].push_back({{"x", point.x}, {"y", point.y}});
                        if (!shape.segmentLayers.empty())
                            s["segment_layers"] = shape.segmentLayers;
                        if (!shape.pointVias.empty())
                            s["point_vias"] = shape.pointVias;
                        if (shape.width != 0)
                            s["width"] = shape.width;
                        if (!shape.segmentWidths.empty())
                            s["segment_widths"] = shape.segmentWidths;
                    }
                    if (!shape.text.empty())
                        s["text"] = shape.text;
                    if (!shape.name.empty())
                        s["name"] = shape.name;
                    if (shape.textPolygon)
                        s["text_polygon"] = true;
                    if (shape.textGroup != 0)
                        s["text_group"] = shape.textGroup;
                    if (!shape.textSource.empty())
                        s["text_source"] = shape.textSource;
                    if (shape.routedConnection != 0)
                        s["routed_connection"] = shape.routedConnection;
                    c["shapes"].push_back(std::move(s));
                }
            }
            if (!cell.ports.empty()) {
                c["ports"] = json::array();
                for (const auto &[pid, port] : cell.ports) {
                    json p = {{"id", pid},
                              {"name", port.name},
                              {"layer", port.layer},
                              {"direction", portDirectionName(port.direction)},
                              {"side", portSideName(port.side)}};
                    p["rectangle"] = json::object();
                    put(p["rectangle"], port.rectangle);
                    if (port.net != 0)
                        p["net"] = port.net;
                    if (!port.label.empty())
                        p["label"] = port.label;
                    if (!port.visible)
                        p["visible"] = false;
                    if (port.locked)
                        p["locked"] = true;
                    if (port.internal)
                        p["internal"] = true;
                    if (port.sourceInstance != 0)
                        p["source_instance"] = port.sourceInstance;
                    if (port.sourcePort != 0)
                        p["source_port"] = port.sourcePort;
                    if (port.schematicInstance != 0)
                        p["schematic_instance"] = port.schematicInstance;
                    c["ports"].push_back(std::move(p));
                }
            }
            if (!cell.nets.empty()) {
                c["nets"] = json::array();
                for (const auto &[netId, net] : cell.nets)
                    c["nets"].push_back({{"id", netId}, {"name", net.name}});
            }
            if (!cell.instances.empty()) {
                c["instances"] = json::array();
                for (const auto &[iid, instance] : cell.instances) {
                    json item = {{"id", iid},
                                 {"cell", instance.cell},
                                 {"name", instance.name},
                                 {"x", instance.x},
                                 {"y", instance.y}};
                    if (instance.orientation != Orientation::r0)
                        item["orientation"] = orientationName(instance.orientation);
                    if (instance.schematicInstance != 0)
                        item["schematic_instance"] = instance.schematicInstance;
                    c["instances"].push_back(std::move(item));
                }
            }
            if (!cell.plannedDevices.empty()) {
                c["planned_devices"] = json::array();
                for (const auto &[did, device] : cell.plannedDevices) {
                    json d = {{"id", did},     {"name", device.name},   {"x", device.x},
                              {"y", device.y}, {"width", device.width}, {"height", device.height}};
                    if (device.schematicInstance != 0)
                        d["schematic_instance"] = device.schematicInstance;
                    if (!device.device.empty())
                        d["device"] = device.device;
                    if (!device.model.empty())
                        d["model"] = device.model;
                    if (!device.parameters.empty())
                        d["parameters"] = parameterArray(device.parameters);
                    if (!device.terminals.empty()) {
                        d["terminals"] = json::object();
                        for (const auto &[terminal, netId] : device.terminals)
                            d["terminals"][terminal] = netId;
                    }
                    if (!device.placeholder)
                        d["placeholder"] = false;
                    c["planned_devices"].push_back(std::move(d));
                }
            }
            if (!cell.plannedConnections.empty()) {
                c["planned_connections"] = json::array();
                for (const auto &[cid, connection] : cell.plannedConnections) {
                    json item = {
                        {"id", cid}, {"from", connection.from}, {"to", connection.to}, {"net", connection.net}};
                    if (connection.fromPort != 0)
                        item["from_port"] = connection.fromPort;
                    if (connection.toPort != 0)
                        item["to_port"] = connection.toPort;
                    if (!connection.fromPin.empty())
                        item["from_pin"] = connection.fromPin;
                    if (!connection.toPin.empty())
                        item["to_pin"] = connection.toPin;
                    if (connection.fromSide)
                        item["from_side"] = portSideName(*connection.fromSide);
                    if (connection.toSide)
                        item["to_side"] = portSideName(*connection.toSide);
                    if (connection.routed)
                        item["routed"] = true;
                    c["planned_connections"].push_back(std::move(item));
                }
            }
            j["layout_cells"].push_back(std::move(c));
        }
    }

    if (!project.proceduralLayouts.empty()) {
        j["procedural_layouts"] = json::array();
        for (const auto &[id, layout] : project.proceduralLayouts) {
            json entry = {{"id", id}, {"name", layout.name}, {"script", layout.script}};
            if (!layout.pdk.empty() && layout.pdk != genericPdkId)
                entry["pdk"] = layout.pdk;
            if (!layout.stack.empty())
                entry["stack"] = layout.stack;
            if (layout.generatedCell != 0)
                entry["generated_cell"] = layout.generatedCell;
            if (!layout.parameters.empty())
                entry["parameters"] = parameterArray(layout.parameters);
            if (!layout.generatedScriptHash.empty())
                entry["generated_script_hash"] = layout.generatedScriptHash;
            if (!layout.generatedParameterHash.empty())
                entry["generated_parameter_hash"] = layout.generatedParameterHash;
            if (!layout.generatedPdkVersion.empty())
                entry["generated_pdk_version"] = layout.generatedPdkVersion;
            if (!layout.generatedOutputHash.empty())
                entry["generated_output_hash"] = layout.generatedOutputHash;
            if (!layout.generatedLayoutQuality.empty())
                entry["generated_layout_quality"] = json::parse(layout.generatedLayoutQuality);
            if (!layout.generatedLayoutPlan.empty())
                entry["generated_layout_plan"] = json::parse(layout.generatedLayoutPlan);
            if (!layout.generatedLayoutReview.empty())
                entry["generated_layout_review"] = json::parse(layout.generatedLayoutReview);
            j["procedural_layouts"].push_back(std::move(entry));
        }
    }

    if (!project.implementationRuns.empty()) {
        j["implementation_runs"] = json::array();
        for (const auto &[_, run] : project.implementationRuns)
            j["implementation_runs"].push_back(implementationRunJson(run));
    }

    if (!project.simulations.empty()) {
        j["simulations"] = json::array();
        for (const auto &[id, sim] : project.simulations) {
            json s = {{"id", id},           {"name", sim.name}, {"analysis", sim.analysis},
                      {"start", sim.start}, {"stop", sim.stop}, {"step", sim.step}};
            if (sim.schematic != 0)
                s["schematic"] = sim.schematic;
            if (sim.simulator != "ngspice")
                s["simulator"] = sim.simulator;
            if (sim.use_initial_conditions)
                s["use_initial_conditions"] = true;
            if (!sim.directives.empty())
                s["directives"] = sim.directives;
            if (sim.temperature != 27.0)
                s["temperature"] = sim.temperature;
            if (!sim.captureSignals.empty())
                s["signals"] = sim.captureSignals;
            const auto putMap = [](json &target, const char *key, const std::map<std::string, double> &values) {
                if (values.empty())
                    return;
                target[key] = values;
            };
            if (!sim.modelSection.empty())
                s["model_section"] = sim.modelSection;
            putMap(s, "parameters", sim.parameters);
            putMap(s, "source_overrides", sim.sourceOverrides);
            if (!sim.dcSource.empty())
                s["dc_source"] = sim.dcSource;
            if (sim.dcStart != 0.0 || sim.dcStop != 1.0 || sim.dcStep != 0.01) {
                s["dc_start"] = sim.dcStart;
                s["dc_stop"] = sim.dcStop;
                s["dc_step"] = sim.dcStep;
            }
            if (sim.acVariation != "dec" || sim.acPoints != 10 || sim.acStart != 1.0 || sim.acStop != 1e6) {
                s["ac_variation"] = sim.acVariation;
                s["ac_points"] = sim.acPoints;
                s["ac_start"] = sim.acStart;
                s["ac_stop"] = sim.acStop;
            }
            if (!sim.noiseOutput.empty() || !sim.noiseInput.empty() || sim.noiseVariation != "dec" ||
                sim.noisePoints != 10 || sim.noiseStart != 1.0 || sim.noiseStop != 1e6) {
                s["noise_output"] = sim.noiseOutput;
                s["noise_input"] = sim.noiseInput;
                s["noise_variation"] = sim.noiseVariation;
                s["noise_points"] = sim.noisePoints;
                s["noise_start"] = sim.noiseStart;
                s["noise_stop"] = sim.noiseStop;
            }
            if (!sim.tfOutput.empty() || !sim.tfSource.empty()) {
                s["tf_output"] = sim.tfOutput;
                s["tf_source"] = sim.tfSource;
            }
            if (!sim.corners.empty()) {
                s["corners"] = json::array();
                for (const auto &corner : sim.corners) {
                    json entry = {{"name", corner.name}, {"temperature", corner.temperature}};
                    if (!corner.modelSection.empty())
                        entry["model_section"] = corner.modelSection;
                    putMap(entry, "source_overrides", corner.sourceOverrides);
                    putMap(entry, "parameters", corner.parameters);
                    s["corners"].push_back(std::move(entry));
                }
            }
            if (!sim.sweeps.empty()) {
                s["sweeps"] = json::array();
                for (const auto &sweep : sim.sweeps)
                    s["sweeps"].push_back({{"parameter", sweep.parameter}, {"values", sweep.values}});
            }
            if (sim.monteCarlo.enabled) {
                json mc = {{"enabled", true},
                           {"samples", sim.monteCarlo.samples},
                           {"temperature_sigma", sim.monteCarlo.temperatureSigma},
                           {"supply_sigma_percent", sim.monteCarlo.supplySigmaPercent},
                           {"supply_source", sim.monteCarlo.supplySource},
                           {"supply_nominal", sim.monteCarlo.supplyNominal},
                           {"seed", sim.monteCarlo.seed}};
                putMap(mc, "parameter_sigma_percent", sim.monteCarlo.parameterSigmaPercent);
                s["monte_carlo"] = std::move(mc);
            }
            if (!sim.measurements.empty()) {
                s["measurements"] = json::array();
                for (const auto &measurement : sim.measurements) {
                    json entry = {{"name", measurement.name},       {"metric", measurement.metric},
                                  {"signal", measurement.signal},   {"input", measurement.input},
                                  {"voltage", measurement.voltage}, {"tolerance", measurement.tolerance}};
                    if (measurement.threshold)
                        entry["threshold"] = *measurement.threshold;
                    s["measurements"].push_back(std::move(entry));
                }
            }
            if (!sim.graphs.empty()) {
                s["graphs"] = json::array();
                for (const auto &graph : sim.graphs) {
                    json graphJson = {
                        {"id", graph.id}, {"name", graph.name}, {"x_axis", graph.xAxis}, {"y_signals", graph.ySignals}};
                    if (!graph.signalLabels.empty())
                        graphJson["signal_labels"] = graph.signalLabels;
                    if (!graph.yAxisLabel.empty())
                        graphJson["y_axis_label"] = graph.yAxisLabel;
                    if (graph.xMin)
                        graphJson["x_min"] = *graph.xMin;
                    if (graph.xMax)
                        graphJson["x_max"] = *graph.xMax;
                    if (graph.yMin)
                        graphJson["y_min"] = *graph.yMin;
                    if (graph.yMax)
                        graphJson["y_max"] = *graph.yMax;
                    if (graph.view != "linear")
                        graphJson["view"] = graph.view;
                    if (graph.fft || graph.fftWindow != "hann" || graph.fftPoints != 0)
                        graphJson["fft"] = {
                            {"enabled", graph.fft}, {"window", graph.fftWindow}, {"points", graph.fftPoints}};
                    if (!graph.showMeasurements)
                        graphJson["show_measurements"] = false;
                    if (!graph.derivedTraces.empty()) {
                        graphJson["derived_traces"] = json::array();
                        for (const auto &trace : graph.derivedTraces)
                            graphJson["derived_traces"].push_back(
                                {{"name", trace.name}, {"expression", trace.expression}});
                    }
                    if (!graph.overlays.empty()) {
                        graphJson["overlays"] = json::array();
                        for (const auto &overlay : graph.overlays)
                            graphJson["overlays"].push_back({{"run_id", overlay.runId}, {"label", overlay.label}});
                    }
                    if (!graph.markers.empty()) {
                        graphJson["markers"] = json::array();
                        for (const auto &marker : graph.markers) {
                            json markerJson = {{"label", marker.label}, {"signal", marker.signal}, {"x", marker.x}};
                            if (marker.hasY)
                                markerJson["y"] = marker.y;
                            graphJson["markers"].push_back(std::move(markerJson));
                        }
                    }
                    s["graphs"].push_back(std::move(graphJson));
                }
            }
            j["simulations"].push_back(std::move(s));
        }
    }

    if (!project.reports.empty()) {
        j["simulation_scripts"] = json::array();
        for (const auto &[id, report] : project.reports)
            j["simulation_scripts"].push_back({{"id", id}, {"name", report.name}, {"path", report.path}});
    }
    return j;
}

} // namespace

std::string Project::serialize() const { return projectDocument(*this).dump(2) + "\n"; }

static Orientation parseOrientation(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    static const std::map<std::string, Orientation> values = {
        {"r0", Orientation::r0}, {"r90", Orientation::r90}, {"r180", Orientation::r180}, {"r270", Orientation::r270},
        {"mx", Orientation::mx}, {"my", Orientation::my},   {"m45", Orientation::m45},   {"m135", Orientation::m135}};
    auto it = values.find(value);
    if (it == values.end())
        throw ProjectError("project.orientation",
                           "Unknown orientation: " + value + " (expected r0, r90, r180, r270, mx, my, m45, or m135)");
    return it->second;
}

Orientation parseOrientationName(const std::string &value) { return parseOrientation(value); }

static const char *pinDirectionName(PinDirection direction) {
    switch (direction) {
    case PinDirection::left:
        return "left";
    case PinDirection::right:
        return "right";
    case PinDirection::up:
        return "up";
    case PinDirection::down:
        return "down";
    }
    throw ProjectError("project.pin_direction", "Unknown pin direction value");
}

static PinDirection parsePinDirection(const std::string &value) {
    static const std::map<std::string, PinDirection> values = {{"left", PinDirection::left},
                                                               {"right", PinDirection::right},
                                                               {"up", PinDirection::up},
                                                               {"down", PinDirection::down}};
    auto it = values.find(value);
    return it == values.end() ? PinDirection::right : it->second;
}

const char *portDirectionName(PortDirection direction) {
    switch (direction) {
    case PortDirection::input:
        return "input";
    case PortDirection::output:
        return "output";
    case PortDirection::inout:
        return "inout";
    case PortDirection::power:
        return "power";
    case PortDirection::ground:
        return "ground";
    }
    throw ProjectError("project.port_direction", "Unknown port direction value");
}

const char *portSideName(PortSide side) {
    switch (side) {
    case PortSide::left:
        return "left";
    case PortSide::right:
        return "right";
    case PortSide::top:
        return "top";
    case PortSide::bottom:
        return "bottom";
    }
    throw ProjectError("project.port_side", "Unknown port side value");
}

std::optional<double> parseDoublePrefix(const std::string &text, std::size_t &consumed) {
    consumed = 0;
    std::size_t index = 0;
    if (index < text.size() && (text[index] == '+' || text[index] == '-'))
        ++index;

    bool hasDigits = false;
    while (index < text.size() && std::isdigit(static_cast<unsigned char>(text[index]))) {
        ++index;
        hasDigits = true;
    }
    if (index < text.size() && text[index] == '.') {
        ++index;
        while (index < text.size() && std::isdigit(static_cast<unsigned char>(text[index]))) {
            ++index;
            hasDigits = true;
        }
    }
    if (!hasDigits)
        return std::nullopt;

    const auto mantissaEnd = index;
    if (index < text.size() && (text[index] == 'e' || text[index] == 'E')) {
        auto exponent = index + 1;
        if (exponent < text.size() && (text[exponent] == '+' || text[exponent] == '-'))
            ++exponent;
        const auto exponentDigits = exponent;
        while (exponent < text.size() && std::isdigit(static_cast<unsigned char>(text[exponent])))
            ++exponent;
        index = exponent > exponentDigits ? exponent : mantissaEnd;
    }

    std::istringstream stream(text.substr(0, index));
    stream.imbue(std::locale::classic());
    double value = 0.0;
    stream >> value;
    if (!stream || !stream.eof())
        return std::nullopt;
    consumed = index;
    return value;
}

std::optional<PortDirection> parsePortDirection(const std::string &value) {
    static const std::map<std::string, PortDirection> values = {
        {"input", PortDirection::input}, {"output", PortDirection::output}, {"inout", PortDirection::inout},
        {"power", PortDirection::power}, {"ground", PortDirection::ground},
    };
    const auto it = values.find(value);
    if (it == values.end())
        return std::nullopt;
    return it->second;
}

std::optional<PortSide> parsePortSide(const std::string &value) {
    static const std::map<std::string, PortSide> values = {
        {"left", PortSide::left},
        {"right", PortSide::right},
        {"top", PortSide::top},
        {"bottom", PortSide::bottom},
    };
    const auto it = values.find(value);
    if (it == values.end())
        return std::nullopt;
    return it->second;
}

namespace {

template <typename Map, typename Value> void insertUnique(Map &map, ObjectId id, Value &&value, const char *kind) {
    if (!map.emplace(id, std::forward<Value>(value)).second)
        throw ProjectError("project.duplicate", std::string("Duplicate ") + kind + " id: " + std::to_string(id));
}

const json &arrayMember(const json &object, const char *key) {
    static const json empty = json::array();
    const auto entry = object.find(key);
    if (entry == object.end())
        return empty;
    if (!entry->is_array())
        throw ProjectError("project.parse", std::string("Expected an array for '") + key + "'");
    return *entry;
}

[[noreturn]] void throwFirstValidationError(const std::vector<Diagnostic> &diagnostics) {
    for (const auto &d : diagnostics)
        if (d.severity == Diagnostic::Severity::error)
            throw ProjectError(d.code, d.message);
    throw ProjectError("project.invalid", "Project validation failed");
}

void requireNoValidationErrors(const Project &project) {
    auto diagnostics = project.validate();
    if (hasErrors(diagnostics))
        throwFirstValidationError(diagnostics);
}

Project projectFromJsonImpl(const json &j, bool crossValidate) {
    try {
        if (j.value("format", std::string{}) != "openvlsi-project")
            throw ProjectError("project.format", "Unsupported project format");
        if (j.value("schema_version", 0) != Project::schemaVersion)
            throw ProjectError("project.schema", "Unsupported project schema version");
        Project p;
        p.identity = j.at("identity");
        p.name = j.at("name");
        p.grid = j.at("grid");
        p.units.nanometers_per_unit = j.at("units").at("nanometers_per_unit");
        p.units.denominator = j.at("units").at("denominator");
        if (j.contains("package_dependencies")) {
            for (const auto &dependency : j.at("package_dependencies")) {
                const auto name = dependency.get<std::string>();
                if (!name.empty() && std::find(p.packageDependencies.begin(), p.packageDependencies.end(), name) ==
                                         p.packageDependencies.end())
                    p.packageDependencies.push_back(name);
            }
        }
        if (j.contains("trusted_packages")) {
            for (const auto &package : j.at("trusted_packages")) {
                const auto name = package.get<std::string>();
                if (!name.empty() &&
                    std::find(p.trustedPackages.begin(), p.trustedPackages.end(), name) == p.trustedPackages.end())
                    p.trustedPackages.push_back(name);
            }
        }
        for (const auto &c : arrayMember(j, "schematic_cells")) {
            SchematicCell cell{c.at("id"), c.at("name")};
            cell.pdk = c.value("pdk", std::string{genericPdkId});
            if (cell.pdk.empty())
                cell.pdk = genericPdkId;
            const auto kind = c.value("kind", std::string{"drawn"});
            if (kind != "drawn" && kind != "text" && kind != "systemverilog")
                throw ProjectError("project.format",
                                   "Unknown schematic kind '" + kind + "' (expected drawn, text, or systemverilog)");
            cell.textSchematic = kind == "text";
            cell.systemVerilogSchematic = kind == "systemverilog";
            cell.spiceSourcePath = c.value("source_path", std::string{});
            if (kind == "text")
                cell.spiceText = c.value("source", std::string{});
            else if (kind == "systemverilog")
                cell.systemVerilogText = c.value("source", std::string{});
            if (c.contains("parameters")) {
                for (const auto &parameter : c.at("parameters"))
                    cell.parameters.push_back({parameter.at("id"), parameter.at("name"), parameter.at("value")});
            }
            for (const auto &s : arrayMember(c, "symbols")) {
                Symbol symbol{s.at("id"), s.at("name"), s.value("artwork", std::string{})};
                symbol.sourceCell = s.value("cell", ObjectId{0});
                if (s.contains("label") && s.at("label").is_object()) {
                    const auto &label = s.at("label");
                    symbol.label = SymbolLabel{label.value("x", Coordinate{0}), label.value("y", Coordinate{0})};
                }
                for (const auto &pin : arrayMember(s, "pins")) {
                    Pin parsedPin{pin.at("id"), pin.at("name"), pin.at("x"), pin.at("y"),
                                  parsePinDirection(pin.value("direction", "right"))};
                    parsedPin.width = pin.value("width", 1);
                    parsedPin.widthKnown = pin.value("width_known", true);
                    symbol.pins.push_back(std::move(parsedPin));
                }
                insertUnique(cell.symbols, symbol.id, std::move(symbol), "schematic symbol");
            }
            for (const auto &i : arrayMember(c, "instances")) {
                SchematicInstance instance{i.at("id"),   i.at("symbol"),
                                           i.at("name"), i.at("x"),
                                           i.at("y"),    parseOrientation(i.value("orientation", std::string{"r0"}))};
                if (i.contains("parameters")) {
                    for (const auto &parameter : i.at("parameters"))
                        instance.parameters.push_back(
                            {parameter.at("id"), parameter.at("name"), parameter.at("value")});
                }
                insertUnique(cell.instances, instance.id, std::move(instance), "schematic instance");
            }
            for (const auto &n : arrayMember(c, "nets")) {
                Net net{n.at("id"), n.at("name"), n.value("pins", std::vector<ObjectId>{}), n.value("x", 0),
                        n.value("y", 0)};
                if (n.contains("label_anchor") && n.at("label_anchor").is_object()) {
                    const auto &anchor = n.at("label_anchor");
                    NetLabelAnchor parsed;
                    parsed.fromPin = anchor.value("from_pin", ObjectId{0});
                    parsed.toPin = anchor.value("to_pin", ObjectId{0});
                    parsed.fraction = std::clamp(anchor.value("fraction", 0.5), 0.0, 1.0);
                    parsed.sideB = anchor.value("side_b", false);
                    if (parsed.fromPin != 0 && parsed.toPin != 0 && parsed.fromPin != parsed.toPin)
                        net.labelAnchor = parsed;
                }
                insertUnique(cell.nets, net.id, std::move(net), "schematic net");
            }
            if (c.contains("comments") && c.at("comments").is_array()) {
                for (const auto &cm : c.at("comments")) {
                    const auto id = cm.at("id").get<ObjectId>();
                    insertUnique(cell.comments, id,
                                 SchematicComment{id, cm.at("text"), cm.value("x", 0), cm.value("y", 0)},
                                 "schematic comment");
                }
            }
            insertUnique(p.schematicCells, cell.id, std::move(cell), "schematic cell");
        }
        for (const auto &l : arrayMember(j, "layers")) {
            const auto name = l.at("name").get<std::string>();
            Layer layer{l.at("id"),
                        name,
                        l.at("number"),
                        l.value("visible", true),
                        l.value("layout", ObjectId{0}),
                        l.value("pdk", std::string{}),
                        l.at("datatype").get<int>(),
                        l.value("color", std::string{}),
                        l.value("pattern", -1)};
            layer.stack = l.value("stack", std::string{});
            layer.minimumWidth = l.value("minimum_width", Coordinate{0});
            insertUnique(p.layers, layer.id, std::move(layer), "layer");
        }
        for (const auto &c : arrayMember(j, "layout_cells")) {
            LayoutCell cell{c.at("id"), c.at("name")};
            cell.pdk = c.value("pdk", std::string{genericPdkId});
            if (cell.pdk.empty())
                cell.pdk = genericPdkId;
            cell.stack = c.value("stack", std::string{});
            cell.library = c.value("library", false);
            cell.readOnly = c.value("read_only", false);
            if (c.contains("reference")) {
                const auto &reference = c.at("reference");
                cell.reference =
                    LayoutReference{reference.value("path", std::string{}), reference.value("format", std::string{}),
                                    reference.value("top_cell", std::string{})};
            }
            cell.device = c.value("device", std::string{});
            cell.generatedBy = c.value("generated_by", ObjectId{0});
            cell.schematicCell = c.value("schematic_cell", ObjectId{0});
            if (c.contains("parameters")) {
                for (const auto &parameter : c.at("parameters"))
                    cell.parameters.push_back({parameter.at("id"), parameter.at("name"), parameter.at("value")});
            }
            for (const auto &s : arrayMember(c, "shapes")) {
                const auto rectangle = s.value("rectangle", json::object());
                Shape shape{s.at("id"),
                            s.at("layer"),
                            s.contains("net") ? std::optional<ObjectId>(s.at("net")) : std::nullopt,
                            Rect{rectangle.value("x", Coordinate{0}), rectangle.value("y", Coordinate{0}),
                                 rectangle.value("width", Coordinate{0}), rectangle.value("height", Coordinate{0})},
                            {}};
                if (s.contains("polygon"))
                    for (const auto &point : s.at("polygon"))
                        shape.polygon.push_back({point.at("x"), point.at("y")});
                if (s.contains("centerline"))
                    for (const auto &point : s.at("centerline"))
                        shape.centerline.push_back({point.at("x"), point.at("y")});
                if (s.contains("segment_layers"))
                    for (const auto &layer : s.at("segment_layers"))
                        shape.segmentLayers.push_back(layer.get<ObjectId>());
                if (s.contains("point_vias"))
                    for (const auto &entry : s.at("point_vias")) {
                        std::vector<ObjectId> vias;
                        for (const auto &layer : entry)
                            vias.push_back(layer.get<ObjectId>());
                        shape.pointVias.push_back(std::move(vias));
                    }
                shape.width = s.value("width", Coordinate{0});
                if (s.contains("segment_widths"))
                    for (const auto &width : s.at("segment_widths"))
                        shape.segmentWidths.push_back(width.get<Coordinate>());
                if (shape.width <= 0 && !shape.segmentWidths.empty())
                    shape.width = *std::max_element(shape.segmentWidths.begin(), shape.segmentWidths.end());
                shape.text = s.value("text", std::string{});
                shape.name = s.value("name", std::string{});
                shape.textPolygon = s.value("text_polygon", false);
                shape.textGroup = s.value("text_group", ObjectId{0});
                shape.textSource = s.value("text_source", std::string{});
                shape.routedConnection = s.value("routed_connection", ObjectId{0});
                insertUnique(cell.shapes, shape.id, shape, "layout shape");
            }
            for (const auto &net : arrayMember(c, "nets")) {
                const auto id = net.at("id").get<ObjectId>();
                insertUnique(cell.nets, id, LayoutNet{id, net.at("name")}, "layout net");
            }
            for (const auto &port : arrayMember(c, "ports")) {
                const auto rectangle = port.value("rectangle", json::object());
                Port value{port.at("id"), port.at("name"), port.at("layer"),
                           Rect{rectangle.value("x", Coordinate{0}), rectangle.value("y", Coordinate{0}),
                                rectangle.value("width", Coordinate{0}), rectangle.value("height", Coordinate{0})}};
                const auto direction = parsePortDirection(port.at("direction").get<std::string>());
                const auto side = parsePortSide(port.at("side").get<std::string>());
                if (!direction || !side)
                    throw ProjectError("project.port", "Layout port has an unknown direction or side");
                value.direction = *direction;
                value.side = *side;
                value.net = port.value("net", ObjectId{0});
                value.label = port.value("label", std::string{});
                value.visible = port.value("visible", true);
                value.locked = port.value("locked", false);
                value.internal = port.value("internal", false);
                value.sourceInstance = port.value("source_instance", ObjectId{0});
                value.sourcePort = port.value("source_port", ObjectId{0});
                value.schematicInstance = port.value("schematic_instance", ObjectId{0});
                insertUnique(cell.ports, value.id, std::move(value), "layout port");
            }
            for (const auto &i : arrayMember(c, "instances")) {
                LayoutInstance instance{i.at("id"),
                                        i.at("cell"),
                                        i.at("name"),
                                        i.value("x", Coordinate{0}),
                                        i.value("y", Coordinate{0}),
                                        parseOrientation(i.value("orientation", std::string{"r0"}))};
                instance.schematicInstance = i.value("schematic_instance", ObjectId{0});
                insertUnique(cell.instances, instance.id, std::move(instance), "layout instance");
            }
            if (c.contains("planned_devices")) {
                for (const auto &d : arrayMember(c, "planned_devices")) {
                    PlannedDevice device;
                    device.id = d.at("id");
                    device.name = d.value("name", std::string{});
                    device.schematicInstance = d.value("schematic_instance", ObjectId{0});
                    device.x = d.value("x", Coordinate{0});
                    device.y = d.value("y", Coordinate{0});
                    device.width = d.value("width", Coordinate{0});
                    device.height = d.value("height", Coordinate{0});
                    device.device = d.value("device", std::string{});
                    device.model = d.value("model", std::string{});
                    if (const auto parameters = d.find("parameters"); parameters != d.end() && parameters->is_array()) {
                        for (const auto &parameter : *parameters) {
                            Parameter value;
                            value.id = parameter.value("id", ObjectId{0});
                            value.name = parameter.value("name", std::string{});
                            value.value = parameter.value("value", std::string{});
                            if (!value.name.empty())
                                device.parameters.push_back(std::move(value));
                        }
                    }
                    if (const auto terminals = d.find("terminals"); terminals != d.end() && terminals->is_object()) {
                        for (const auto &[terminal, netId] : terminals->items())
                            device.terminals[terminal] = netId.get<ObjectId>();
                    }
                    device.placeholder = d.value("placeholder", true);
                    insertUnique(cell.plannedDevices, device.id, std::move(device), "planned device");
                }
            }
            if (c.contains("planned_connections")) {
                for (const auto &connection : arrayMember(c, "planned_connections")) {
                    PlannedConnection planned;
                    planned.id = connection.at("id");
                    planned.from = connection.at("from").get<ObjectId>();
                    planned.to = connection.at("to").get<ObjectId>();
                    planned.net = connection.at("net").get<ObjectId>();
                    planned.fromPort = connection.value("from_port", ObjectId{0});
                    planned.toPort = connection.value("to_port", ObjectId{0});
                    planned.fromPin = connection.value("from_pin", std::string{});
                    planned.toPin = connection.value("to_pin", std::string{});
                    if (connection.contains("from_side"))
                        planned.fromSide = parsePortSide(connection.at("from_side").get<std::string>());
                    if (connection.contains("to_side"))
                        planned.toSide = parsePortSide(connection.at("to_side").get<std::string>());
                    planned.routed = connection.value("routed", false);
                    insertUnique(cell.plannedConnections, planned.id, std::move(planned), "planned connection");
                }
            }
            insertUnique(p.layoutCells, cell.id, std::move(cell), "layout cell");
        }
        if (j.contains("procedural_layouts")) {
            for (const auto &layout : j.at("procedural_layouts")) {
                ProceduralLayout entry;
                entry.id = layout.at("id");
                entry.name = layout.at("name");
                entry.pdk = layout.value("pdk", std::string{genericPdkId});
                if (entry.pdk.empty())
                    entry.pdk = genericPdkId;
                entry.stack = layout.value("stack", std::string{});
                entry.script = layout.value("script", std::string{});
                entry.generatedCell = layout.value("generated_cell", ObjectId{0});
                if (const auto parameters = layout.find("parameters");
                    parameters != layout.end() && parameters->is_array()) {
                    for (const auto &parameter : *parameters) {
                        Parameter value;
                        value.id = parameter.value("id", ObjectId{0});
                        value.name = parameter.value("name", std::string{});
                        value.value = parameter.value("value", std::string{});
                        if (value.id != 0 && !value.name.empty())
                            entry.parameters.push_back(std::move(value));
                    }
                }
                entry.generatedScriptHash = layout.value("generated_script_hash", std::string{});
                entry.generatedParameterHash = layout.value("generated_parameter_hash", std::string{});
                entry.generatedPdkVersion = layout.value("generated_pdk_version", std::string{});
                entry.generatedOutputHash = layout.value("generated_output_hash", std::string{});
                if (const auto quality = layout.find("generated_layout_quality");
                    quality != layout.end() && quality->is_object())
                    entry.generatedLayoutQuality = quality->dump();
                if (const auto plan = layout.find("generated_layout_plan"); plan != layout.end() && plan->is_object())
                    entry.generatedLayoutPlan = plan->dump();
                if (const auto review = layout.find("generated_layout_review");
                    review != layout.end() && review->is_object())
                    entry.generatedLayoutReview = review->dump();
                const auto layoutId = entry.id;
                insertUnique(p.proceduralLayouts, layoutId, std::move(entry), "procedural layout");
            }
        }
        if (j.contains("implementation_runs")) {
            for (const auto &run : j.at("implementation_runs")) {
                auto entry = implementationRunFromJson(run);
                const auto runId = entry.id;
                insertUnique(p.implementationRuns, runId, std::move(entry), "implementation run");
            }
        }
        if (j.contains("simulations")) {
            for (const auto &s : j.at("simulations")) {
                SimulationItem sim;
                sim.id = s.at("id");
                sim.name = s.at("name");
                sim.schematic = s.value("schematic", ObjectId{0});
                sim.simulator = s.value("simulator", std::string{"ngspice"});
                sim.analysis = s.value("analysis", std::string{"transient"});
                sim.start = s.value("start", 0.0);
                sim.stop = s.value("stop", 1.0);
                sim.step = s.value("step", 0.01);
                sim.use_initial_conditions = s.value("use_initial_conditions", false);
                sim.directives = s.value("directives", std::string{});
                sim.temperature = s.value("temperature", 27.0);
                sim.modelSection = s.value("model_section", std::string{});
                const auto readMap = [](const json &source, const char *key, std::map<std::string, double> &target) {
                    if (!source.contains(key) || !source.at(key).is_object())
                        return;
                    for (auto entry = source.at(key).begin(); entry != source.at(key).end(); ++entry) {
                        if (entry.value().is_number())
                            target[entry.key()] = entry.value().get<double>();
                    }
                };
                readMap(s, "parameters", sim.parameters);
                readMap(s, "source_overrides", sim.sourceOverrides);
                sim.dcSource = s.value("dc_source", std::string{});
                sim.dcStart = s.value("dc_start", 0.0);
                sim.dcStop = s.value("dc_stop", 1.0);
                sim.dcStep = s.value("dc_step", 0.01);
                sim.acVariation = s.value("ac_variation", std::string{"dec"});
                sim.acPoints = s.value("ac_points", 10);
                sim.acStart = s.value("ac_start", 1.0);
                sim.acStop = s.value("ac_stop", 1e6);
                sim.noiseOutput = s.value("noise_output", std::string{});
                sim.noiseInput = s.value("noise_input", std::string{});
                sim.noiseVariation = s.value("noise_variation", std::string{"dec"});
                sim.noisePoints = s.value("noise_points", 10);
                sim.noiseStart = s.value("noise_start", 1.0);
                sim.noiseStop = s.value("noise_stop", 1e6);
                sim.tfOutput = s.value("tf_output", std::string{});
                sim.tfSource = s.value("tf_source", std::string{});
                if (s.contains("corners") && s.at("corners").is_array()) {
                    for (const auto &cornerJson : s.at("corners")) {
                        SimulationCorner corner;
                        corner.name = cornerJson.value("name", std::string{"tt"});
                        corner.modelSection = cornerJson.value("model_section", std::string{});
                        corner.temperature = cornerJson.value("temperature", 27.0);
                        readMap(cornerJson, "source_overrides", corner.sourceOverrides);
                        readMap(cornerJson, "parameters", corner.parameters);
                        sim.corners.push_back(std::move(corner));
                    }
                }
                if (s.contains("sweeps") && s.at("sweeps").is_array()) {
                    for (const auto &sweepJson : s.at("sweeps")) {
                        SimulationSweep sweep;
                        sweep.parameter = sweepJson.value("parameter", std::string{});
                        if (sweepJson.contains("values") && sweepJson.at("values").is_array())
                            sweep.values = sweepJson.at("values").get<std::vector<double>>();
                        if (!sweep.parameter.empty() && !sweep.values.empty())
                            sim.sweeps.push_back(std::move(sweep));
                    }
                }
                if (s.contains("monte_carlo") && s.at("monte_carlo").is_object()) {
                    const auto &mc = s.at("monte_carlo");
                    sim.monteCarlo.enabled = mc.value("enabled", false);
                    sim.monteCarlo.samples = mc.value("samples", 20);
                    sim.monteCarlo.temperatureSigma = mc.value("temperature_sigma", 0.0);
                    sim.monteCarlo.supplySigmaPercent = mc.value("supply_sigma_percent", 0.0);
                    sim.monteCarlo.supplySource = mc.value("supply_source", std::string{"V1"});
                    sim.monteCarlo.supplyNominal = mc.value("supply_nominal", 1.0);
                    sim.monteCarlo.seed = mc.value("seed", std::uint32_t{1});
                    readMap(mc, "parameter_sigma_percent", sim.monteCarlo.parameterSigmaPercent);
                }
                if (s.contains("measurements") && s.at("measurements").is_array()) {
                    for (const auto &measurementJson : s.at("measurements")) {
                        SimulationMeasurementSpec measurement;
                        measurement.name = measurementJson.value("name", std::string{});
                        measurement.metric = measurementJson.value("metric", std::string{});
                        measurement.signal = measurementJson.value("signal", std::string{});
                        measurement.input = measurementJson.value("input", std::string{});
                        measurement.voltage = measurementJson.value("voltage", 0.0);
                        measurement.tolerance = measurementJson.value("tolerance", 0.02);
                        if (measurementJson.contains("threshold") && measurementJson.at("threshold").is_number())
                            measurement.threshold = measurementJson.at("threshold").get<double>();
                        if (!measurement.name.empty() && !measurement.metric.empty())
                            sim.measurements.push_back(std::move(measurement));
                    }
                }
                sim.captureSignals = s.value("signals", std::string{});
                if (s.contains("graphs")) {
                    for (const auto &g : s.at("graphs")) {
                        SimulationGraph graph;
                        graph.id = g.at("id");
                        graph.name = g.value("name", std::string{"Graph"});
                        graph.xAxis = g.value("x_axis", std::string{"time"});
                        for (const auto &signal : g.at("y_signals").get<std::vector<std::string>>()) {
                            if (!signal.empty() &&
                                std::find(graph.ySignals.begin(), graph.ySignals.end(), signal) == graph.ySignals.end())
                                graph.ySignals.push_back(signal);
                        }
                        if (const auto labels = g.find("signal_labels"); labels != g.end() && labels->is_object()) {
                            for (auto label = labels->begin(); label != labels->end(); ++label) {
                                if (label.value().is_string() && !label.value().get<std::string>().empty())
                                    graph.signalLabels[label.key()] = label.value().get<std::string>();
                            }
                        }
                        graph.yAxisLabel = g.value("y_axis_label", std::string{});
                        if (g.contains("x_min") && !g.at("x_min").is_null())
                            graph.xMin = g.at("x_min").get<double>();
                        if (g.contains("x_max") && !g.at("x_max").is_null())
                            graph.xMax = g.at("x_max").get<double>();
                        if (g.contains("y_min") && !g.at("y_min").is_null())
                            graph.yMin = g.at("y_min").get<double>();
                        if (g.contains("y_max") && !g.at("y_max").is_null())
                            graph.yMax = g.at("y_max").get<double>();
                        graph.view = g.value("view", std::string{"linear"});
                        if (const auto fft = g.find("fft"); fft != g.end() && fft->is_object()) {
                            graph.fft = fft->value("enabled", false);
                            graph.fftWindow = fft->value("window", std::string{"hann"});
                            graph.fftPoints = fft->value("points", 0);
                        }
                        graph.showMeasurements = g.value("show_measurements", true);
                        if (const auto derived = g.find("derived_traces"); derived != g.end() && derived->is_array()) {
                            for (const auto &entry : *derived) {
                                if (!entry.is_object())
                                    continue;
                                SimulationDerivedTrace trace;
                                trace.name = entry.value("name", std::string{});
                                trace.expression = entry.value("expression", std::string{});
                                if (!trace.expression.empty())
                                    graph.derivedTraces.push_back(std::move(trace));
                            }
                        }
                        if (const auto overlays = g.find("overlays"); overlays != g.end() && overlays->is_array()) {
                            for (const auto &entry : *overlays) {
                                if (!entry.is_object())
                                    continue;
                                SimulationOverlayRun overlay;
                                overlay.runId = entry.value("run_id", std::string{});
                                overlay.label = entry.value("label", std::string{});
                                if (!overlay.runId.empty())
                                    graph.overlays.push_back(std::move(overlay));
                            }
                        }
                        if (const auto markers = g.find("markers"); markers != g.end() && markers->is_array()) {
                            for (const auto &entry : *markers) {
                                if (!entry.is_object())
                                    continue;
                                SimulationGraphMarker marker;
                                marker.label = entry.value("label", std::string{});
                                marker.signal = entry.value("signal", std::string{});
                                marker.x = entry.value("x", 0.0);
                                if (entry.contains("y") && entry.at("y").is_number()) {
                                    marker.y = entry.at("y").get<double>();
                                    marker.hasY = true;
                                }
                                graph.markers.push_back(std::move(marker));
                            }
                        }
                        sim.graphs.push_back(std::move(graph));
                    }
                }
                insertUnique(p.simulations, sim.id, std::move(sim), "simulation");
            }
        }
        for (const auto &report : arrayMember(j, "simulation_scripts")) {
            ProjectReport entry;
            entry.id = report.at("id");
            entry.name = report.at("name");
            entry.path = report.at("path");
            insertUnique(p.reports, entry.id, std::move(entry), "simulation script");
        }
        if (crossValidate) {
            auto diagnostics = p.validate();
            for (const auto &d : diagnostics)
                if (d.severity == Diagnostic::Severity::error)
                    throw ProjectError(d.code, d.message);
        }
        return p;
    } catch (const ProjectError &) {
        throw;
    } catch (const std::exception &e) {
        throw ProjectError("project.parse", e.what());
    }
}

Project projectFromJson(const json &j) { return projectFromJsonImpl(j, true); }

} // namespace

Project Project::deserialize(const std::string &text) {
    try {
        return projectFromJson(json::parse(text));
    } catch (const ProjectError &) {
        throw;
    } catch (const std::exception &error) {
        throw ProjectError("project.parse", error.what());
    }
}

std::filesystem::path projectRootDirectory(const std::filesystem::path &path) {
    if (path.empty())
        throw ProjectError("project.path", "Project path must not be empty");
    std::error_code status;
    if (std::filesystem::is_directory(path, status) && !status)
        return path;
    if (path.extension() == ".ovpro" || path.filename() == "project.ovpro") {
        // A bare file name (for example `openvlsi-cli pex project.ovpro ...`) has an
        // empty parent_path; callers must still target the current directory
        // instead of trying to create an empty path.
        auto root = path.parent_path();
        return root.empty() ? std::filesystem::path{"."} : root;
    }
    return path;
}

namespace {

std::filesystem::path projectRoot(const std::filesystem::path &path) { return projectRootDirectory(path); }

std::string normalizedRoot(const std::filesystem::path &path) {
    std::error_code status;
    const auto canonical = std::filesystem::weakly_canonical(path, status);
    return (status ? path.lexically_normal() : canonical).string();
}
} // namespace

std::string hashTextSha256(const std::string &text) {
    unsigned char digest[EVP_MAX_MD_SIZE];
    unsigned int digestSize = 0;
    if (EVP_Digest(text.data(), text.size(), digest, &digestSize, EVP_sha256(), nullptr) != 1 || digestSize != 32)
        throw ProjectError("hash.failed", "Unable to compute SHA-256 digest");
    std::ostringstream output;
    output << std::hex << std::setfill('0');
    for (unsigned int i = 0; i < 32; ++i)
        output << std::setw(2) << static_cast<unsigned int>(digest[i]);
    return output.str();
}

std::string fileContentHash(const std::filesystem::path &path) {
    std::ifstream stream(path, std::ios::binary);
    if (!stream)
        throw ProjectError("project.load", "Unable to open file for hashing: " + path.string());
    std::ostringstream buffer;
    buffer << stream.rdbuf();
    if (stream.bad())
        throw ProjectError("project.load", "Unable to read file for hashing: " + path.string());
    return hashTextSha256(buffer.str());
}

std::string projectRevision(const std::filesystem::path &root) {
    std::vector<std::filesystem::path> files;
    const auto addDirectory = [&](const std::filesystem::path &directory, const std::string &extension) {
        std::error_code status;
        if (!std::filesystem::is_directory(directory, status) || status)
            return;
        for (std::filesystem::directory_iterator it(directory, status), end; !status && it != end;
             it.increment(status)) {
            if (it->is_regular_file() && it->path().extension() == extension)
                files.push_back(it->path());
        }
    };
    files.push_back(root / "project.ovpro");
    addDirectory(root / "sch", ".ovsch");
    addDirectory(root / "sch" / "artwork", ".svg");
    addDirectory(root / "lay", ".ovlay");
    addDirectory(root / "impl", ".ovimpl");
    addDirectory(root / "sim", ".ovsim");
    addDirectory(root / "scripts", ".py");
    std::sort(files.begin(), files.end());

    std::string material;
    for (const auto &file : files) {
        material += file.lexically_relative(root).generic_string();
        material.push_back('\0');
        std::error_code existsStatus;
        if (std::filesystem::is_regular_file(file, existsStatus))
            material += fileContentHash(file);
        else
            material += "missing";
        material.push_back('\n');
    }
    return hashTextSha256(material);
}

namespace {
std::map<std::string, std::string> collectFileHashes(const std::filesystem::path &root) {
    std::map<std::string, std::string> hashes;
    const auto record = [&](const std::filesystem::path &file) {
        std::error_code status;
        if (std::filesystem::is_regular_file(file, status))
            hashes[file.lexically_relative(root).generic_string()] = fileContentHash(file);
    };
    record(root / "project.ovpro");
    for (const auto &[dir, ext] : std::vector<std::pair<std::string, std::string>>{{"sch", ".ovsch"},
                                                                                   {"sch/artwork", ".svg"},
                                                                                   {"lay", ".ovlay"},
                                                                                   {"impl", ".ovimpl"},
                                                                                   {"sim", ".ovsim"},
                                                                                   {"scripts", ".py"}}) {
        std::error_code status;
        const auto path = root / dir;
        if (!std::filesystem::is_directory(path, status) || status)
            continue;
        for (std::filesystem::directory_iterator it(path, status), end; !status && it != end; it.increment(status))
            if (it->is_regular_file() && it->path().extension() == ext)
                record(it->path());
    }
    return hashes;
}

class ProjectLock {
  public:
    ProjectLock(const std::filesystem::path &root, bool exclusive) {
        std::error_code status;
        const auto lockDir = root / ".openvlsi" / "locks";
        std::filesystem::create_directories(lockDir, status);
        if (status)
            throw ProjectError("project.lock", "Unable to create project lock directory: " + lockDir.string());
        const auto path = lockDir / "project.lock";
#ifndef _WIN32
        descriptor_ = ::open(path.c_str(), O_CREAT | O_RDWR, 0666);
        if (descriptor_ < 0)
            throw ProjectError("project.lock", "Unable to open project lock file: " + path.string());
        const auto operation = exclusive ? LOCK_EX : LOCK_SH;
        while (::flock(descriptor_, operation) != 0) {
            if (errno == EINTR)
                continue;
            ::close(descriptor_);
            descriptor_ = -1;
            throw ProjectError("project.lock", "Unable to lock project directory: " + path.string());
        }
#else
        handle_ = CreateFileW(path.wstring().c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                              nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (handle_ == INVALID_HANDLE_VALUE)
            throw ProjectError("project.lock", "Unable to open project lock file: " + path.string());
        OVERLAPPED overlapped{};
        if (LockFileEx(handle_, exclusive ? LOCKFILE_EXCLUSIVE_LOCK : 0, 0, MAXDWORD, MAXDWORD, &overlapped) == 0) {
            CloseHandle(handle_);
            handle_ = INVALID_HANDLE_VALUE;
            throw ProjectError("project.lock", "Unable to lock project directory: " + path.string());
        }
#endif
    }
    ~ProjectLock() {
#ifndef _WIN32
        if (descriptor_ >= 0) {
            ::flock(descriptor_, LOCK_UN);
            ::close(descriptor_);
        }
#else
        if (handle_ != INVALID_HANDLE_VALUE) {
            OVERLAPPED overlapped{};
            UnlockFileEx(handle_, 0, MAXDWORD, MAXDWORD, &overlapped);
            CloseHandle(handle_);
        }
#endif
    }
    ProjectLock(const ProjectLock &) = delete;
    ProjectLock &operator=(const ProjectLock &) = delete;

  private:
#ifndef _WIN32
    int descriptor_ = -1;
#else
    HANDLE handle_ = INVALID_HANDLE_VALUE;
#endif
};

class ProjectSaveLock : public ProjectLock {
  public:
    explicit ProjectSaveLock(const std::filesystem::path &root) : ProjectLock(root, true) {}
};

class ProjectReadLock : public ProjectLock {
  public:
    explicit ProjectReadLock(const std::filesystem::path &root) : ProjectLock(root, false) {}
};

std::string recoveryHint() {
    return " Use non-destructive recovery (project_open recover=true or Project::load with recover=true) to inspect "
           "salvageable data without moving files, or run 'openvlsi-cli project-repair <project>' / project_repair "
           "to back up the original files and persist a repaired project.";
}

std::string safeFileStem(const std::string &name) {
    std::string stem;
    stem.reserve(name.size());
    for (const unsigned char character : name) {
        if (std::isalnum(character) || character == '-' || character == '_' || character == ' ' || character == '.')
            stem.push_back(static_cast<char>(character));
        else
            stem.push_back('_');
    }
    while (!stem.empty() && stem.front() == '.')
        stem.erase(stem.begin());
    if (stem.empty())
        stem = "cell";
    return stem;
}

std::string hashText16(const std::string &text) {
    constexpr std::uint64_t offset = 1469598103934665603ULL;
    constexpr std::uint64_t prime = 1099511628211ULL;
    std::uint64_t hash = offset;
    for (const unsigned char character : text) {
        hash ^= character;
        hash *= prime;
    }
    std::ostringstream output;
    output << std::hex << std::setfill('0') << std::setw(16) << hash;
    return output.str();
}

std::string artworkFileName(const std::string &name, const std::string &artwork) {
    auto stem = safeFileStem(name);
    std::replace(stem.begin(), stem.end(), ' ', '-');
    return stem + "-" + hashText16(artwork) + ".svg";
}

std::string readTextFile(const std::filesystem::path &path, const char *code, const std::string &what) {
    std::ifstream stream(path, std::ios::binary);
    if (!stream)
        throw ProjectError(code, what + ": " + path.string());
    std::ostringstream content;
    content << stream.rdbuf();
    if (stream.bad())
        throw ProjectError(code, what + ": " + path.string());
    return content.str();
}

std::filesystem::path writeTempFileNextTo(const std::filesystem::path &path, const std::string &content) {
    static std::atomic<unsigned long long> counter{0};
    const auto id = ++counter;
    std::filesystem::path temporary =
        path.parent_path() / ("." + path.filename().string() + ".tmp." +
#ifdef _WIN32
                              std::to_string(static_cast<unsigned long long>(GetCurrentProcessId()))
#else
                              std::to_string(static_cast<unsigned long long>(::getpid()))
#endif
                              + "." + std::to_string(id));
    {
        std::ofstream stream(temporary, std::ios::binary | std::ios::trunc);
        if (!stream)
            throw ProjectError("project.save", "Unable to open temporary file for writing: " + temporary.string());
        stream << content;
        stream.close();
        if (!stream) {
            std::error_code ignored;
            std::filesystem::remove(temporary, ignored);
            throw ProjectError("project.save", "Unable to write file: " + path.string());
        }
    }
#ifndef _WIN32
    const int fd = ::open(temporary.c_str(), O_RDONLY);
    if (fd >= 0) {
        ::fsync(fd);
        ::close(fd);
    }
#endif
    return temporary;
}

void renameReplacing(const std::filesystem::path &from, const std::filesystem::path &to) {
    std::error_code status;
#ifndef _WIN32
    std::filesystem::rename(from, to, status);
#else
    if (MoveFileExW(from.wstring().c_str(), to.wstring().c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) ==
        0)
        status = std::make_error_code(std::errc::io_error);
#endif
    if (status) {
        std::error_code ignored;
        std::filesystem::remove(from, ignored);
        throw ProjectError("project.save",
                           "Unable to replace file atomically: " + to.string() + " (" + status.message() + ")");
    }
}

void writeTextFileAtomically(const std::filesystem::path &path, const std::string &content) {
    const auto temporary = writeTempFileNextTo(path, content);
    renameReplacing(temporary, path);
}

json readJsonFile(const std::filesystem::path &path) {
    std::ifstream stream(path, std::ios::binary);
    if (!stream)
        throw ProjectError("project.load", "Unable to open file: " + path.string());
    try {
        return json::parse(stream);
    } catch (const std::exception &error) {
        throw ProjectError("project.parse", "Unable to parse " + path.string() + ": " + error.what());
    }
}

void writeJsonFile(const std::filesystem::path &path, const json &value) {
    writeTextFileAtomically(path, value.dump(2) + "\n");
}

std::set<std::string> referencedArtworkNames(const json &document) {
    std::set<std::string> result;
    for (const auto &cell : arrayMember(document, "schematic_cells")) {
        for (const auto &symbol : arrayMember(cell, "symbols")) {
            const auto artwork = symbol.find("artwork");
            if (artwork == symbol.end() || !artwork->is_string())
                continue;
            const auto svg = artwork->get<std::string>();
            if (!svg.empty())
                result.insert(artworkFileName(symbol.value("name", std::string{}), svg));
        }
    }
    return result;
}

void externalizeSchematicArtwork(json &envelope, const std::filesystem::path &root, std::set<std::string> &referenced) {
    auto symbols = envelope.find("symbols");
    if (symbols == envelope.end() || !symbols->is_array())
        return;
    const auto directory = root / "sch" / "artwork";
    for (auto &symbol : *symbols) {
        auto artwork = symbol.find("artwork");
        if (artwork == symbol.end())
            continue;
        if (!artwork->is_string())
            throw ProjectError("project.save", "Schematic symbol artwork must be an SVG string");
        const auto svg = artwork->get<std::string>();
        if (svg.empty()) {
            symbol.erase(artwork);
            continue;
        }
        const auto filename = artworkFileName(symbol.value("name", std::string{}), svg);
        std::filesystem::create_directories(directory);
        const auto path = directory / filename;
        const auto existing = [&] {
            std::ifstream stream(path, std::ios::binary);
            if (!stream)
                return false;
            std::ostringstream content;
            content << stream.rdbuf();
            return !stream.bad() && content.str() == svg;
        }();
        if (!existing)
            writeTextFileAtomically(path, svg);
        referenced.insert(filename);
        *artwork = "artwork/" + filename;
    }
}

void resolveSchematicArtwork(json &cell, const std::filesystem::path &cellDirectory,
                             const std::filesystem::path &root) {
    auto symbols = cell.find("symbols");
    if (symbols == cell.end() || !symbols->is_array())
        return;
    for (auto &symbol : *symbols) {
        auto artwork = symbol.find("artwork");
        if (artwork == symbol.end())
            continue;
        if (!artwork->is_string())
            throw ProjectError("project.parse", "Schematic symbol artwork must be a file path");
        const auto reference = artwork->get<std::string>();
        if (reference.empty()) {
            symbol.erase(artwork);
            continue;
        }
        const auto relative = std::filesystem::path(reference).lexically_normal();
        bool unsafe = relative.empty() || relative.is_absolute();
        for (const auto &part : relative)
            if (part == "..")
                unsafe = true;
        if (relative.extension() != ".svg")
            unsafe = true;
        if (unsafe)
            throw ProjectError("project.artwork", "Invalid symbol artwork path: " + reference);
        const auto path = (cellDirectory / relative).lexically_normal();
        const auto withinRoot = path.lexically_relative(root);
        if (withinRoot.empty() || withinRoot.is_absolute() || (!withinRoot.empty() && *withinRoot.begin() == ".."))
            throw ProjectError("project.artwork", "Symbol artwork must stay inside the project: " + reference);
        *artwork = readTextFile(path, "project.artwork", "Unable to read symbol artwork");
    }
}

void ensureDirectory(const std::filesystem::path &path) { std::filesystem::create_directories(path); }

// Removes stale sidecars only after the new metadata has been written. Readers
// that understand the inventory ignore unlisted files, so a crash between the
// metadata write and this cleanup leaves an openable project.
void pruneDirectory(const std::filesystem::path &path, const std::string &extension,
                    const std::set<std::string> &keep) {
    std::error_code status;
    for (std::filesystem::directory_iterator iterator(path, status), end; !status && iterator != end;
         iterator.increment(status)) {
        if (!iterator->is_regular_file() || iterator->path().extension() != extension)
            continue;
        if (!keep.contains(iterator->path().filename().string()))
            std::filesystem::remove(iterator->path(), status);
        status.clear();
    }
}

void ensureGitignore(const std::filesystem::path &root) {
    const auto path = root / ".gitignore";
    std::string text;
    {
        std::ifstream input(path);
        if (input)
            text.assign(std::istreambuf_iterator<char>(input), {});
    }
    const auto ensureLine = [&](const std::string &line) {
        if (text.find(line + "\n") == std::string::npos && text != line)
            text += (text.empty() || text.back() == '\n' ? "" : "\n") + line + "\n";
    };
    ensureLine("build/");
    ensureLine("/.openvlsi/");
    std::string original;
    {
        std::ifstream input(path, std::ios::binary);
        if (input)
            original.assign(std::istreambuf_iterator<char>(input), {});
    }
    if (original == text)
        return;
    writeTextFileAtomically(path, text);
}

std::string generatedAgentsGuidance() {
    return "<!-- OpenVLSI generated guidance: begin v=2 -->\n"
           "This directory is an OpenVLSI project. The text between these markers is refreshed automatically on save; "
           "edit freely outside the markers.\n\n"
           "- `project.ovpro` holds project metadata and sidecar inventory; `sch/*.ovsch` schematic cells; "
           "`sch/artwork/*.svg` external symbol artwork; `lay/*.ovlay` layouts and procedural layouts; "
           "`impl/*.ovimpl` RTL-to-GDS runs; `sim/*.ovsim` simulations; `scripts/*.py` simulation scripts; `build/` "
           "generated artifacts (git-ignored).\n"
           "- Never hand-edit `project.ovpro` or `*.ovsch`/`*.ovlay`/`*.ovimpl`/`*.ovsim` with file-write tools. Use "
           "`openvlsi-mcp` or `openvlsi-cli` so validation, schema stamps, inventory, and history stay correct.\n"
           "- Create and edit simulation scripts ONLY via MCP `simulation_script_create`/`simulation_script_write` or "
           "CLI `openvlsi-cli script-add`/`script-write` (or MCP `simulation_script_*` equivalents). Never write "
           "`scripts/*.py` directly with file tools: `simulation_scripts` metadata in `project.ovpro` must be "
           "registered "
           "or the script will not appear in `simulation_script_list`, runs, or the GUI.\n"
           "- Validate before simulating or claiming success: MCP `schematic_validate`/`schematic_validate_hierarchy`/"
           "`project_validate` (CLI `openvlsi-cli schematic-validate`/`openvlsi-cli project-validate`), and check "
           "`openvlsi-cli doctor --require <capability>` (`openvlsi_doctor` in MCP) for PDK/tool readiness.\n"
           "- Canonical MCP target parameters are `schematic` for `schematic_*` tools and `layout` for `layout_*` "
           "tools "
           "(create tools take `name` for the new cell name).\n"
           "- For corners/sweeps/Monte Carlo use built-in `simulation_update` (or "
           "`simulation-corner-*`/`simulation-sweep-*` "
           "CLI) with `simulation_experiment`. Use simulation scripts for custom metrics, comparisons, and graphs.\n"
           "- Do not silently substitute behavioral models for transistor-level requests; verify oscillators with "
           "measurements (frequency/period/amplitude), and never claim timing closure, DRC cleanliness, or GDS without "
           "produced reports/artifacts.\n"
           "- Discover current tools, schemas, and recipes live instead of guessing: MCP `openvlsi_help(topic='all')` "
           "or MCP `tools/list` and prompts, or `openvlsi-cli --help`. Check `openvlsi_version` (or `openvlsi-cli "
           "--version`) `commit` and `build_targets` to detect a stale server, and restart long-lived MCP clients "
           "after "
           "rebuilding or installing a new build.\n"
           "- Non-destructive recovery: `project_open` with `recover=true` loads salvageable data in memory without "
           "moving files; `project_repair` (or `openvlsi-cli project-repair`) backs up original files into "
           "`.openvlsi/recovery/` and atomically saves a repaired project.\n"
           "- To connect an external agent over stdio: run `openvlsi-mcp --project <absolute-project-dir>` (MCP "
           "JSON-RPC "
           "on stdin/stdout); sibling `openvlsi-cli` and `openvlsi-mcp` binaries sit next to each other.\n"
           "<!-- OpenVLSI generated guidance: end -->\n";
}

bool ensureAgentsFile(const std::filesystem::path &root, const std::string &projectName) {
    const auto path = root / "AGENTS.md";
    const std::string beginPrefix = "<!-- OpenVLSI generated guidance: begin";
    const std::string endSentinel = "<!-- OpenVLSI generated guidance: end -->";
    std::error_code status;
    const auto existing = std::filesystem::exists(path, status) && !status
                              ? readTextFile(path, "project.save", "Unable to read AGENTS.md")
                              : std::string{};
    if (existing.empty()) {
        writeTextFileAtomically(path, "# " + projectName + "\n\n" + generatedAgentsGuidance());
        return true;
    }
    const auto beginPos = existing.find(beginPrefix);
    if (beginPos == std::string::npos)
        return false;
    const auto beginEndPos = existing.find("-->", beginPos);
    if (beginEndPos == std::string::npos)
        return false;
    const auto endIdx = existing.find(endSentinel, beginEndPos);
    if (endIdx == std::string::npos)
        return false;
    const auto endPos = endIdx + endSentinel.size();
    std::string after = existing.substr(endPos);
    while (!after.empty() && (after.front() == '\n' || after.front() == '\r'))
        after.erase(after.begin());
    std::string updated = existing.substr(0, beginPos) + generatedAgentsGuidance();
    if (!after.empty())
        updated += "\n" + after;
    if (updated == existing)
        return false;
    writeTextFileAtomically(path, updated);
    return true;
}

std::string uniqueStem(const std::string &name, ObjectId id, std::set<std::string> &used) {
    auto stem = safeFileStem(name);
    if (used.insert(stem).second)
        return stem;
    auto candidate = stem + "-" + std::to_string(id);
    if (used.insert(candidate).second)
        return candidate;
    auto suffix = 2;
    while (!used.insert(candidate = stem + "-" + std::to_string(id) + "-" + std::to_string(suffix++)).second) {
    }
    return candidate;
}

} // namespace

void Project::save(const std::filesystem::path &path) const {
    ProjectSaveLock saveLock(projectRoot(path));
    saveUnlocked(path);
}

void Project::saveUnlocked(const std::filesystem::path &path) const {
    requireNoValidationErrors(*this);

    const auto root = projectRoot(path);
    if (!sourceRevision_.empty() && normalizedRoot(sourceRoot_) == normalizedRoot(root)) {
        const auto currentRevision = projectRevision(root);
        if (currentRevision != sourceRevision_)
            throw ProjectError("project.changed",
                               "Project files changed on disk since this project was loaded (another OpenVLSI process "
                               "may have saved). Reload the project before saving, or open it again with recovery "
                               "if repair is needed.");
    }
    const auto full = projectDocument(*this);
    json projectJson = full;
    const auto schematicCells = full.value("schematic_cells", json::array());
    const auto layoutCells = full.value("layout_cells", json::array());
    const auto proceduralLayouts = full.value("procedural_layouts", json::array());
    const auto implementationRuns = full.value("implementation_runs", json::array());
    const auto simulations = full.value("simulations", json::array());
    projectJson.erase("schematic_cells");
    projectJson.erase("layout_cells");
    projectJson.erase("procedural_layouts");
    projectJson.erase("implementation_runs");
    projectJson.erase("simulations");

    ensureDirectory(root);
    const auto schematicDir = root / "sch";
    const auto layoutDir = root / "lay";
    const auto implementationDir = root / "impl";
    const auto simulationDir = root / "sim";
    ensureDirectory(schematicDir);
    ensureDirectory(layoutDir);
    ensureDirectory(implementationDir);
    ensureDirectory(simulationDir);
    ensureDirectory(root / "scripts");
    ensureDirectory(root / "build");

    const auto envelopeFor = [](const char *format, const json &object) {
        json envelope = {{"format", format}, {"schema_version", Project::schemaVersion}};
        for (auto entry = object.begin(); entry != object.end(); ++entry)
            envelope[entry.key()] = entry.value();
        return envelope;
    };

    struct PendingFile {
        std::filesystem::path path;
        json document;
    };
    std::vector<PendingFile> pending;
    std::set<std::string> schematicFiles;
    std::set<std::string> layoutFiles;
    std::set<std::string> implementationFiles;
    std::set<std::string> simulationFiles;
    std::set<std::string> referencedArtwork = referencedArtworkNames(full);

    json inventory = json::object();
    const auto addInventory = [&](const char *kind, const std::string &file, ObjectId id) {
        if (!inventory.contains(kind))
            inventory[kind] = json::object();
        inventory[kind][file] = id;
    };

    std::set<std::string> usedSchematics;
    for (const auto &cell : schematicCells) {
        const auto id = cell.at("id").get<ObjectId>();
        const auto cellName = cell.value("name", std::string{});
        const auto filename = uniqueStem(cellName, id, usedSchematics) + ".ovsch";
        schematicFiles.insert(filename);
        addInventory("schematics", "sch/" + filename, id);
        auto envelope = envelopeFor("openvlsi-schematic", cell);
        externalizeSchematicArtwork(envelope, root, referencedArtwork);
        pending.push_back({schematicDir / filename, std::move(envelope)});
    }

    std::set<std::string> usedLayouts;
    for (const auto &cell : layoutCells) {
        const auto id = cell.at("id").get<ObjectId>();
        const auto cellName = cell.value("name", std::string{});
        const auto filename = uniqueStem(cellName, id, usedLayouts) + ".ovlay";
        layoutFiles.insert(filename);
        addInventory("layouts", "lay/" + filename, id);
        pending.push_back({layoutDir / filename, envelopeFor("openvlsi-layout", cell)});
    }
    for (const auto &layout : proceduralLayouts) {
        const auto id = layout.at("id").get<ObjectId>();
        const auto layoutName = layout.value("name", std::string{});
        const auto filename = uniqueStem(layoutName, id, usedLayouts) + ".ovlay";
        layoutFiles.insert(filename);
        addInventory("procedural_layouts", "lay/" + filename, id);
        pending.push_back({layoutDir / filename, envelopeFor("openvlsi-procedural-layout", layout)});
    }

    for (const auto &run : implementationRuns) {
        const auto id = run.at("id").get<ObjectId>();
        ImplementationRun summary;
        summary.id = id;
        summary.name = run.value("name", std::string{});
        const auto filename = implementationRunStem(summary) + ".ovimpl";
        implementationFiles.insert(filename);
        addInventory("implementation_runs", "impl/" + filename, id);
        pending.push_back({implementationDir / filename, envelopeFor("openvlsi-implementation", run)});
    }

    std::set<std::string> usedSimulations;
    for (const auto &simulation : simulations) {
        const auto id = simulation.at("id").get<ObjectId>();
        const auto simulationName = simulation.value("name", std::string{});
        const auto filename = uniqueStem(simulationName, id, usedSimulations) + ".ovsim";
        simulationFiles.insert(filename);
        addInventory("simulations", "sim/" + filename, id);
        pending.push_back({simulationDir / filename, envelopeFor("openvlsi-simulation", simulation)});
    }

    projectJson["inventory"] = std::move(inventory);
    ensureGitignore(root);
    ensureAgentsFile(root, name);

    // Stage all sidecar temp files first, then publish them, and publish project.ovpro last
    // as the commit point. Mid-stage failures (ENOSPC/permissions) leave prior files untouched.
    std::vector<std::pair<std::filesystem::path, std::filesystem::path>> staged;
    try {
        for (const auto &file : pending)
            staged.emplace_back(writeTempFileNextTo(file.path, file.document.dump(2) + "\n"), file.path);
        const auto metaTemp = writeTempFileNextTo(root / "project.ovpro", projectJson.dump(2) + "\n");
        staged.emplace_back(metaTemp, root / "project.ovpro");
        // Rename all sidecars before the metadata commit file.
        const auto metaIt = staged.end() - 1;
        for (auto it = staged.begin(); it != metaIt; ++it)
            renameReplacing(it->first, it->second);
        renameReplacing(metaIt->first, metaIt->second);
        staged.clear();
    } catch (...) {
        std::error_code ignored;
        for (const auto &[temp, target] : staged) {
            (void)target;
            std::filesystem::remove(temp, ignored);
        }
        throw;
    }
    pruneDirectory(schematicDir, ".ovsch", schematicFiles);
    pruneDirectory(layoutDir, ".ovlay", layoutFiles);
    pruneDirectory(implementationDir, ".ovimpl", implementationFiles);
    pruneDirectory(simulationDir, ".ovsim", simulationFiles);
    pruneDirectory(root / "sch" / "artwork", ".svg", referencedArtwork);
    sourceRoot_ = root;
    sourceRevision_ = projectRevision(root);
    fileHashes_ = collectFileHashes(root);
    spdlog::debug("Saved project {}", (root / "project.ovpro").string());
}

void Project::adoptSourceRevisionFrom(const Project &other) {
    sourceRoot_ = other.sourceRoot_;
    sourceRevision_ = other.sourceRevision_;
    fileHashes_ = other.fileHashes_;
}

std::filesystem::path Project::saveCellFile(ObjectId id) const {
    requireNoValidationErrors(*this);
    if (sourceRoot_.empty())
        throw ProjectError("project.save", "Project has not been saved to disk yet");

    const auto root = sourceRoot_;
    ProjectSaveLock saveLock(root);
    const auto previousHashes = fileHashes_;

    const bool schematic = schematicCells.contains(id);
    const bool layout = layoutCells.contains(id);
    const bool procedural = proceduralLayouts.contains(id);
    if (static_cast<int>(schematic) + static_cast<int>(layout) + static_cast<int>(procedural) != 1)
        throw ProjectError("project.save", "Project cell not found: " + std::to_string(id));

    const auto directory = root / (schematic ? "sch" : "lay");
    const auto extension = schematic ? std::string{".ovsch"} : std::string{".ovlay"};
    std::filesystem::create_directories(directory);

    // Reuse the existing file when the cell already has one. This keeps a
    // rename or move from leaving a stale duplicate in the project directory.
    const auto matches = [&](const std::filesystem::path &path) {
        try {
            return readJsonFile(path).value("id", ObjectId{0}) == id;
        } catch (...) {
            return false;
        }
    };
    std::filesystem::path path;
    std::set<std::string> usedStems;
    std::error_code status;
    for (std::filesystem::directory_iterator it(directory, status), end; !status && it != end; it.increment(status)) {
        if (!it->is_regular_file() || it->path().extension() != extension)
            continue;
        usedStems.insert(it->path().stem().string());
        if (matches(it->path())) {
            path = it->path();
            break;
        }
    }

    if (path.empty()) {
        // Existing files may still use an older stem after a rename. Reserve
        // them so a newly created cell cannot overwrite another cell's file.
        std::set<std::string> used = usedStems;
        if (schematic) {
            for (const auto &[cellId, cell] : schematicCells) {
                const auto stem = uniqueStem(cell.name, cellId, used);
                if (cellId == id) {
                    path = directory / (stem + extension);
                    break;
                }
            }
        } else {
            for (const auto &[cellId, cell] : layoutCells) {
                const auto stem = uniqueStem(cell.name, cellId, used);
                if (cellId == id) {
                    path = directory / (stem + extension);
                    break;
                }
            }
            if (path.empty()) {
                for (const auto &[cellId, cell] : proceduralLayouts) {
                    const auto stem = uniqueStem(cell.name, cellId, used);
                    if (cellId == id) {
                        path = directory / (stem + extension);
                        break;
                    }
                }
            }
        }
    }
    if (path.empty())
        throw ProjectError("project.save", "Unable to resolve the project file for cell " + std::to_string(id));

    const auto full = projectDocument(*this);
    std::optional<json> cell;
    const auto findCell = [&](const char *key) {
        const auto entries = full.find(key);
        if (entries == full.end() || !entries->is_array())
            return;
        for (const auto &entry : *entries) {
            if (entry.value("id", ObjectId{0}) == id) {
                cell = entry;
                return;
            }
        }
    };
    const char *format = nullptr;
    if (schematic) {
        format = "openvlsi-schematic";
        findCell("schematic_cells");
    } else if (layout) {
        format = "openvlsi-layout";
        findCell("layout_cells");
    } else {
        format = "openvlsi-procedural-layout";
        findCell("procedural_layouts");
    }
    if (!cell)
        throw ProjectError("project.save", "Unable to serialize project cell " + std::to_string(id));

    json envelope = {{"format", format}, {"schema_version", Project::schemaVersion}};
    for (auto entry = cell->begin(); entry != cell->end(); ++entry)
        envelope[entry.key()] = entry.value();
    std::set<std::string> referencedArtwork = referencedArtworkNames(full);
    if (schematic)
        externalizeSchematicArtwork(envelope, root, referencedArtwork);
    const auto relForGuard = path.lexically_relative(root).generic_string();
    if (const auto it = fileHashes_.find(relForGuard); it != fileHashes_.end() && !it->second.empty()) {
        if (std::filesystem::is_regular_file(path) && fileContentHash(path) != it->second)
            throw ProjectError(
                "project.changed",
                "File '" + relForGuard +
                    "' changed on disk externally since it was loaded; merge or reload before saving it.");
    }
    writeJsonFile(path, envelope);

    // Single-cell saves must also publish the sidecar in the project
    // inventory; otherwise the next load would treat it as a stale file.
    const char *kind = schematic ? "schematics" : (layout ? "layouts" : "procedural_layouts");
    const auto relative = path.lexically_relative(root).generic_string();
    auto metadata = readJsonFile(root / "project.ovpro");
    if (metadata.contains("inventory") && metadata.at("inventory").is_object()) {
        auto &inventory = metadata["inventory"];
        if (!inventory.contains(kind) || !inventory.at(kind).is_object())
            inventory[kind] = json::object();
        auto &cells = inventory[kind];
        for (auto entry = cells.begin(); entry != cells.end();) {
            if (entry.value().is_number_integer() && entry.value().get<ObjectId>() == id)
                entry = cells.erase(entry);
            else
                ++entry;
        }
        cells[relative] = id;
        writeJsonFile(root / "project.ovpro", metadata);
    }
    // Do not prune global SVG artwork on a single-cell save: another process
    // may own unrelated artwork. Advance the baseline only when all other
    // project files still match what this instance last loaded or saved.
    const auto currentHashes = collectFileHashes(root);
    bool externalChanges = false;
    for (const auto &[file, hash] : currentHashes) {
        if (file == relative || file == "project.ovpro")
            continue;
        const auto known = previousHashes.find(file);
        if (known == previousHashes.end()) {
            const std::filesystem::path path(file);
            if (path.parent_path() == std::filesystem::path("sch/artwork") &&
                referencedArtwork.contains(path.filename().string()))
                continue;
            externalChanges = true;
            break;
        }
        if (known->second != hash) {
            externalChanges = true;
            break;
        }
    }
    if (!externalChanges) {
        for (const auto &[file, hash] : previousHashes) {
            (void)hash;
            if (file != relative && file != "project.ovpro" && !currentHashes.contains(file)) {
                externalChanges = true;
                break;
            }
        }
    }
    if (!externalChanges) {
        fileHashes_ = currentHashes;
        sourceRevision_ = projectRevision(root);
    } else {
        fileHashes_[relative] = currentHashes.at(relative);
    }
    sourceRoot_ = root;
    return path;
}

Project Project::load(const std::filesystem::path &path) { return load(path, {}, nullptr); }

Project Project::load(const std::filesystem::path &path, const ProjectLoadOptions &options, ProjectLoadReport *report) {
    ProjectReadLock readLock(projectRoot(path));
    return loadUnlocked(path, options, report);
}

Project Project::loadUnlocked(const std::filesystem::path &path, const ProjectLoadOptions &options,
                              ProjectLoadReport *report) {
    const auto root = projectRoot(path);
    const auto metadataPath = root / "project.ovpro";
    json full;
    bool metadataValid = true;
    try {
        full = readJsonFile(metadataPath);
        if (full.value("format", std::string{}) != "openvlsi-project" ||
            full.value("schema_version", 0) != Project::schemaVersion)
            metadataValid = false;
    } catch (const std::exception &) {
        metadataValid = false;
    }
    if (!metadataValid) {
        const auto message = "Unable to load valid project metadata from '" + metadataPath.string() + "'";
        if (!options.recover)
            throw ProjectError("project.format", message + recoveryHint());
        if (report)
            report->warnings.push_back(message + " — reconstructed metadata from sidecars in memory");
        full = projectDocument(Project{});
        const auto fallbackName = safeFileStem(root.filename().string());
        full["identity"] = "project-" + fallbackName;
        full["name"] = fallbackName.empty() ? "recovered" : fallbackName;
        full["inventory"] = json::object();
    } else {
        if (!full.contains("identity") || !full.value("identity", std::string{}).size())
            full["identity"] = "project-" + safeFileStem(full.value("name", root.filename().string()));
        if (!full.contains("name"))
            full["name"] = safeFileStem(root.filename().string());
    }
    full["schematic_cells"] = json::array();
    full["layout_cells"] = json::array();
    full["procedural_layouts"] = json::array();
    full["implementation_runs"] = json::array();
    full["simulations"] = json::array();

    // Inventory-aware projects know exactly which sidecars they own. A project
    // without an inventory falls back to scanning the expected directories.
    struct InventoryEntry {
        ObjectId id = 0;
        std::filesystem::path file;
    };
    std::map<std::string, std::vector<InventoryEntry>> inventory;
    bool hasInventory = false;
    if (full.contains("inventory") && full.at("inventory").is_object()) {
        hasInventory = true;
        for (auto kind = full.at("inventory").begin(); kind != full.at("inventory").end(); ++kind) {
            if (!kind.value().is_object()) {
                const auto message = "Project inventory section '" + kind.key() + "' must be a mapping";
                if (!options.recover)
                    throw ProjectError("project.inventory", message + recoveryHint());
                if (report)
                    report->warnings.push_back(message + " (ignored during recovery)");
                continue;
            }
            for (auto entry = kind.value().begin(); entry != kind.value().end(); ++entry) {
                InventoryEntry parsed;
                parsed.file = entry.key();
                const bool bad = !entry.value().is_number_integer() || parsed.file.empty() ||
                                 parsed.file.is_absolute() || parsed.file.lexically_normal().string().starts_with("..");
                if (bad) {
                    const auto message = "Invalid project inventory entry '" + entry.key() + "'";
                    if (!options.recover)
                        throw ProjectError("project.inventory", message + recoveryHint());
                    if (report)
                        report->warnings.push_back(message + " (ignored during recovery)");
                    continue;
                }
                parsed.id = entry.value().get<ObjectId>();
                inventory[kind.key()].push_back(std::move(parsed));
            }
        }
    }

    const auto skipInMemory = [&](const std::filesystem::path &file, const std::string &message) {
        const auto relative = file.lexically_relative(root).generic_string();
        if (report) {
            report->skippedFiles.push_back(relative);
            report->warnings.push_back(message + " (skipped in memory; file left untouched on disk)");
        }
    };

    const auto readDirectory = [&](const std::filesystem::path &directory, const std::string &extension,
                                   const std::set<std::string> *expected, const auto &consume) {
        std::vector<std::filesystem::path> files;
        std::error_code status;
        if (std::filesystem::is_directory(directory, status) && !status) {
            for (std::filesystem::directory_iterator iterator(directory, status), end; !status && iterator != end;
                 iterator.increment(status)) {
                if (!iterator->is_regular_file() || iterator->path().extension() != extension)
                    continue;
                const auto relative = iterator->path().lexically_relative(root).generic_string();
                if (expected && !expected->contains(relative) && !options.recover) {
                    const auto message = "Unexpected project file outside the project inventory: '" + relative + "'";
                    throw ProjectError("project.inventory.extra", message + recoveryHint());
                }
                files.push_back(iterator->path());
            }
        }
        std::sort(files.begin(), files.end());
        for (const auto &file : files) {
            const auto relative = file.lexically_relative(root).generic_string();
            try {
                const auto document = readJsonFile(file);
                consume(document, file);
                if (options.recover && expected && !expected->contains(relative) && report) {
                    report->adoptedFiles.push_back(relative);
                    report->warnings.push_back("Adopted sidecar outside inventory during recovery: '" + relative + "'");
                }
            } catch (const std::exception &error) {
                const auto message = "Invalid project file '" + relative + "': " + error.what();
                if (!options.recover)
                    throw ProjectError("project.format", message + recoveryHint());
                skipInMemory(file, message);
            }
        }
    };

    const auto expectedFiles = [&](const char *kind) {
        std::set<std::string> files;
        const auto entries = inventory.find(kind);
        if (entries == inventory.end())
            return files;
        for (const auto &entry : entries->second) {
            std::error_code status;
            if (!std::filesystem::is_regular_file(root / entry.file, status) || status) {
                const auto message = "Project inventory is missing sidecar '" + entry.file.generic_string() + "'";
                if (!options.recover)
                    throw ProjectError("project.inventory.missing", message + recoveryHint());
                if (report)
                    report->warnings.push_back(message);
                continue;
            }
            files.insert(entry.file.generic_string());
        }
        return files;
    };
    const auto schematicExpected =
        hasInventory ? std::optional<std::set<std::string>>(expectedFiles("schematics")) : std::nullopt;
    const auto layoutExpected =
        hasInventory ? std::optional<std::set<std::string>>(expectedFiles("layouts")) : std::nullopt;
    const auto proceduralExpected =
        hasInventory ? std::optional<std::set<std::string>>(expectedFiles("procedural_layouts")) : std::nullopt;
    const auto implementationExpected =
        hasInventory ? std::optional<std::set<std::string>>(expectedFiles("implementation_runs")) : std::nullopt;
    const auto simulationExpected =
        hasInventory ? std::optional<std::set<std::string>>(expectedFiles("simulations")) : std::nullopt;

    // Layout cells and procedural layouts share lay/ but have separate
    // inventory sections, so merge their expected files for the directory read.
    std::optional<std::set<std::string>> layoutDirectoryExpected = layoutExpected;
    if (proceduralExpected) {
        if (!layoutDirectoryExpected)
            layoutDirectoryExpected.emplace();
        layoutDirectoryExpected->insert(proceduralExpected->begin(), proceduralExpected->end());
    }

    auto appendRecoverable = [&](auto &itemsJson, const std::vector<json> &candidates, const std::string &collectionKey,
                                 const std::vector<std::string> &filePaths) {
        for (std::size_t i = 0; i < candidates.size(); ++i) {
            const auto &item = candidates[i];
            // Structurally validate this sidecar alone (field types, required keys) without cross-collection checks.
            json one = full;
            one["schematic_cells"] = json::array();
            one["layout_cells"] = json::array();
            one["procedural_layouts"] = json::array();
            one["implementation_runs"] = json::array();
            one["simulations"] = json::array();
            if (collectionKey == "schematic_cells")
                one["schematic_cells"] = json::array({item});
            else if (collectionKey == "layout_cells")
                one["layout_cells"] = json::array({item});
            else if (collectionKey == "procedural_layouts")
                one["procedural_layouts"] = json::array({item});
            else if (collectionKey == "implementation_runs")
                one["implementation_runs"] = json::array({item});
            else if (collectionKey == "simulations")
                one["simulations"] = json::array({item});
            try {
                (void)projectFromJsonImpl(one, false);
            } catch (const std::exception &error) {
                if (report) {
                    const auto rel = i < filePaths.size() ? filePaths[i] : std::string{};
                    report->skippedFiles.push_back(rel);
                    report->warnings.push_back("Invalid sidecar '" + rel +
                                               "' skipped during recovery: " + error.what());
                }
                continue;
            }
            itemsJson.push_back(item);
        }
    };

    // Gather raw candidate JSON arrays and their source file paths first so recover mode can filter per sidecar.
    std::vector<json> schematicCand, layoutCand, procCand, implCand, simCand;
    std::vector<std::string> schematicFilesList, layoutFilesList, procFilesList, implFilesList, simFilesList;

    readDirectory(root / "sch", ".ovsch", schematicExpected ? &*schematicExpected : nullptr,
                  [&](const json &document, const std::filesystem::path &file) {
                      if (document.value("format", std::string{}) != "openvlsi-schematic")
                          throw ProjectError("project.format",
                                             "Invalid schematic file: expected format 'openvlsi-schematic'");
                      if (document.value("schema_version", 0) != Project::schemaVersion)
                          throw ProjectError("project.schema", "Unsupported schematic schema version");
                      auto cell = document;
                      cell.erase("format");
                      cell.erase("schema_version");
                      resolveSchematicArtwork(cell, file.parent_path(), root);
                      if (options.recover) {
                          schematicCand.push_back(std::move(cell));
                          schematicFilesList.push_back(file.lexically_relative(root).generic_string());
                      } else
                          full["schematic_cells"].push_back(std::move(cell));
                  });
    readDirectory(root / "lay", ".ovlay", layoutDirectoryExpected ? &*layoutDirectoryExpected : nullptr,
                  [&](const json &document, const std::filesystem::path &file) {
                      if (document.value("schema_version", 0) != Project::schemaVersion)
                          throw ProjectError("project.schema", "Unsupported layout schema version");
                      auto format = document.value("format", std::string{});
                      auto cell = document;
                      cell.erase("format");
                      cell.erase("schema_version");
                      const char *targetKey = nullptr;
                      std::vector<json> *targetVec = nullptr;
                      std::vector<std::string> *targetFiles = nullptr;
                      if (format == "openvlsi-layout") {
                          targetKey = "layout_cells";
                          targetVec = &layoutCand;
                          targetFiles = &layoutFilesList;
                      } else if (format == "openvlsi-procedural-layout") {
                          targetKey = "procedural_layouts";
                          targetVec = &procCand;
                          targetFiles = &procFilesList;
                      } else {
                          throw ProjectError(
                              "project.format",
                              "Invalid layout file: expected 'openvlsi-layout' or 'openvlsi-procedural-layout'");
                      }
                      if (options.recover) {
                          targetVec->push_back(std::move(cell));
                          targetFiles->push_back(file.lexically_relative(root).generic_string());
                      } else
                          full[targetKey].push_back(std::move(cell));
                  });
    readDirectory(root / "impl", ".ovimpl", implementationExpected ? &*implementationExpected : nullptr,
                  [&](const json &document, const std::filesystem::path &file) {
                      if (document.value("format", std::string{}) != "openvlsi-implementation")
                          throw ProjectError("project.format",
                                             "Invalid implementation file: expected format 'openvlsi-implementation'");
                      if (document.value("schema_version", 0) != Project::schemaVersion)
                          throw ProjectError("project.schema", "Unsupported implementation schema version");
                      auto run = document;
                      run.erase("format");
                      run.erase("schema_version");
                      if (options.recover) {
                          implCand.push_back(std::move(run));
                          implFilesList.push_back(file.lexically_relative(root).generic_string());
                      } else
                          full["implementation_runs"].push_back(std::move(run));
                  });
    readDirectory(root / "sim", ".ovsim", simulationExpected ? &*simulationExpected : nullptr,
                  [&](const json &document, const std::filesystem::path &file) {
                      if (document.value("format", std::string{}) != "openvlsi-simulation")
                          throw ProjectError("project.format",
                                             "Invalid simulation file: expected format 'openvlsi-simulation'");
                      if (document.value("schema_version", 0) != Project::schemaVersion)
                          throw ProjectError("project.schema", "Unsupported simulation schema version");
                      auto simulation = document;
                      simulation.erase("format");
                      simulation.erase("schema_version");
                      if (options.recover) {
                          simCand.push_back(std::move(simulation));
                          simFilesList.push_back(file.lexically_relative(root).generic_string());
                      } else
                          full["simulations"].push_back(std::move(simulation));
                  });

    if (options.recover) {
        appendRecoverable(full["schematic_cells"], schematicCand, "schematic_cells", schematicFilesList);
        appendRecoverable(full["layout_cells"], layoutCand, "layout_cells", layoutFilesList);
        appendRecoverable(full["procedural_layouts"], procCand, "procedural_layouts", procFilesList);
        appendRecoverable(full["implementation_runs"], implCand, "implementation_runs", implFilesList);
        appendRecoverable(full["simulations"], simCand, "simulations", simFilesList);
    }

    // An inventory that names an id which was not loaded indicates a corrupt
    // or misnamed sidecar. Without this check the project would silently lose
    // the cell while still looking healthy.
    const auto verifyInventory = [&](const char *kind, const json &loaded) {
        const auto entries = inventory.find(kind);
        if (!hasInventory || entries == inventory.end())
            return;
        std::set<ObjectId> loadedIds;
        for (const auto &entry : loaded)
            if (entry.contains("id"))
                loadedIds.insert(entry.at("id").get<ObjectId>());
        for (const auto &entry : entries->second) {
            if (loadedIds.contains(entry.id))
                continue;
            const auto message =
                "Project inventory sidecar '" + entry.file.generic_string() + "' does not contain the expected object";
            if (!options.recover)
                throw ProjectError("project.inventory.object", message + recoveryHint());
            if (report)
                report->warnings.push_back(message + " (rebuilt from salvaged sidecars on repair)");
        }
    };
    verifyInventory("schematics", full.at("schematic_cells"));
    verifyInventory("layouts", full.at("layout_cells"));
    verifyInventory("procedural_layouts", full.at("procedural_layouts"));
    verifyInventory("implementation_runs", full.at("implementation_runs"));
    verifyInventory("simulations", full.at("simulations"));

    if (!options.recover) {
        auto project = projectFromJson(full);
        project.sourceRoot_ = root;
        project.sourceRevision_ = projectRevision(root);
        project.fileHashes_ = collectFileHashes(root);
        return project;
    }

    // Recover mode: filter duplicate IDs and cross-reference errors deterministically on a Project assembly.
    const auto dedupeIds = [&](json &arr) {
        json kept = json::array();
        std::unordered_set<ObjectId> seen;
        for (const auto &entry : arr) {
            const auto id = entry.value("id", ObjectId{0});
            if (seen.insert(id).second)
                kept.push_back(entry);
            else if (report)
                report->warnings.push_back("Duplicate object id " + std::to_string(id) + " dropped during recovery");
        }
        arr = std::move(kept);
    };
    dedupeIds(full["schematic_cells"]);
    dedupeIds(full["layout_cells"]);
    dedupeIds(full["procedural_layouts"]);
    dedupeIds(full["implementation_runs"]);
    dedupeIds(full["simulations"]);

    Project project = projectFromJsonImpl(full, false);
    // Drop objects that still fail cross-object validation (missing parent cell, etc.) in bounded passes.
    for (int pass = 0; pass < 50 && hasErrors(project.validate()); ++pass) {
        const auto diagnostics = project.validate();
        bool removedAny = false;
        for (const auto &d : diagnostics) {
            if (d.severity != Diagnostic::Severity::error)
                continue;
            if (d.object) {
                const auto oid = *d.object;
                for (auto &[_, cell] : project.layoutCells) {
                    if (cell.instances.erase(oid) > 0) {
                        removedAny = true;
                        break;
                    }
                }
                if (removedAny)
                    continue;
                if (project.layoutCells.erase(oid) > 0 || project.proceduralLayouts.erase(oid) > 0 ||
                    project.implementationRuns.erase(oid) > 0 || project.simulations.erase(oid) > 0) {
                    removedAny = true;
                    continue;
                }
                for (auto &[_, cell] : project.schematicCells) {
                    if (cell.instances.erase(oid) > 0 || cell.nets.erase(oid) > 0 || cell.symbols.erase(oid) > 0) {
                        removedAny = true;
                        break;
                    }
                }
            }
            if (!removedAny) {
                // Name-based cross errors (e.g. duplicate names) -> rename or remove first offending item by code
                if (d.code.rfind("schematic.net", 0) == 0) {
                    for (auto &[_, cell] : project.schematicCells) {
                        for (auto it = cell.nets.begin(); it != cell.nets.end(); ++it) {
                            if (!d.message.empty() && d.message.find(cell.name) == std::string::npos)
                                continue;
                        }
                        if (!cell.nets.empty() && d.code == "schematic.net.multi_assign") {
                            // Clear the second-assigned pin from one net by removing conflicting duplicate assignments
                            std::unordered_set<ObjectId> owner;
                            for (auto it = cell.nets.begin(); it != cell.nets.end(); ++it) {
                                auto &pins = it->second.pins;
                                std::vector<ObjectId> cleaned;
                                for (auto pid : pins) {
                                    if (owner.insert(pid).second)
                                        cleaned.push_back(pid);
                                }
                                pins = std::move(cleaned);
                            }
                            for (auto it = cell.nets.begin(); it != cell.nets.end();) {
                                if (it->second.pins.size() < 2)
                                    it = cell.nets.erase(it);
                                else
                                    ++it;
                            }
                            removedAny = true;
                            break;
                        }
                        if (d.code == "schematic.net.duplicate_pin") {
                            for (auto &[_, net] : cell.nets) {
                                std::vector<ObjectId> uniq;
                                std::unordered_set<ObjectId> seen;
                                for (auto pid : net.pins)
                                    if (seen.insert(pid).second)
                                        uniq.push_back(pid);
                                net.pins = std::move(uniq);
                            }
                            removedAny = true;
                            break;
                        }
                    }
                }
            }
            if (!removedAny)
                break;
        }
        if (!removedAny)
            break;
    }
    // Clear any stale layout schematicInstance links referencing schematics dropped in salvage so save is clean.
    for (auto &[_, layout] : project.layoutCells) {
        if (layout.schematicCell != 0 && !project.schematicCells.contains(layout.schematicCell))
            layout.schematicCell = 0;
    }
    project.sourceRoot_ = root;
    project.sourceRevision_ = projectRevision(root);
    project.fileHashes_ = collectFileHashes(root);
    return project;
}

ProjectRepairResult repairProject(const std::filesystem::path &path) {
    ProjectRepairResult result;
    const auto root = projectRootDirectory(path);
    ProjectSaveLock saveLock(root);

    std::filesystem::path originalMeta;
    {
        const auto metaPath = root / "project.ovpro";
        if (std::filesystem::is_regular_file(metaPath))
            originalMeta = metaPath;
    }

    ProjectLoadReport report;
    Project salvaged;
    try {
        salvaged = Project::loadUnlocked(root, ProjectLoadOptions{true}, &report);
    } catch (const std::exception &error) {
        result.error = std::string("Salvage failed before any files were changed: ") + error.what();
        return result;
    }

    // Back up the complete pre-repair source tree (metadata, all sidecars, artwork, and scripts) first.
    std::error_code ec;
    std::filesystem::create_directories(root / ".openvlsi" / "recovery", ec);
    const auto nowTime = std::chrono::system_clock::now();
    const auto timeT = std::chrono::system_clock::to_time_t(nowTime);
    std::tm tmUtc{};
#ifdef _WIN32
    gmtime_s(&tmUtc, &timeT);
#else
    gmtime_r(&timeT, &tmUtc);
#endif
    std::ostringstream stamp;
    stamp << std::put_time(&tmUtc, "%Y%m%dT%H%M%SZ");
    std::filesystem::path backupDir = root / ".openvlsi" / "recovery" / stamp.str();
    for (int suffix = 1; std::filesystem::exists(backupDir, ec); ++suffix)
        backupDir = root / ".openvlsi" / "recovery" / (stamp.str() + "-" + std::to_string(suffix));

    try {
        std::filesystem::create_directories(backupDir, ec);
        const auto copyDirFiltered = [&](const std::filesystem::path &srcDir, const std::filesystem::path &dstDir,
                                         const std::set<std::string> &extensions) {
            if (!std::filesystem::is_directory(srcDir, ec))
                return;
            std::filesystem::create_directories(dstDir, ec);
            for (std::filesystem::directory_iterator it(srcDir, ec), end; !ec && it != end; it.increment(ec)) {
                if (it->is_regular_file() && extensions.contains(it->path().extension().string()))
                    std::filesystem::copy_file(it->path(), dstDir / it->path().filename(),
                                               std::filesystem::copy_options::overwrite_existing);
            }
        };
        if (std::filesystem::is_regular_file(root / "project.ovpro", ec))
            std::filesystem::copy_file(root / "project.ovpro", backupDir / "project.ovpro",
                                       std::filesystem::copy_options::overwrite_existing);
        copyDirFiltered(root / "sch", backupDir / "sch", {".ovsch"});
        copyDirFiltered(root / "sch" / "artwork", backupDir / "sch" / "artwork", {".svg"});
        copyDirFiltered(root / "lay", backupDir / "lay", {".ovlay"});
        copyDirFiltered(root / "impl", backupDir / "impl", {".ovimpl"});
        copyDirFiltered(root / "sim", backupDir / "sim", {".ovsim"});
        copyDirFiltered(root / "scripts", backupDir / "scripts", {".py"});
        if (!originalMeta.empty() && std::filesystem::is_regular_file(backupDir / "project.ovpro", ec))
            std::filesystem::copy_file(backupDir / "project.ovpro", backupDir / "project.ovpro.orig",
                                       std::filesystem::copy_options::overwrite_existing);
        else
            (void)originalMeta;

        json manifest = {{"created_at", stamp.str()},
                         {"warnings", report.warnings},
                         {"skipped_files", report.skippedFiles},
                         {"adopted_files", report.adoptedFiles}};
        writeJsonFile(backupDir / "manifest.json", manifest);
        if (!std::filesystem::is_regular_file(backupDir / "manifest.json", ec)) {
            result.error = "Backup verification failed; project files were not modified";
            return result;
        }
    } catch (const std::exception &error) {
        result.error = std::string("Unable to write recovery backup; project files were not modified: ") + error.what();
        return result;
    }

    try {
        requireNoValidationErrors(salvaged);
        salvaged.saveUnlocked(root);
    } catch (const std::exception &error) {
        result.backupDirectory = backupDir.string();
        result.warnings = report.warnings;
        result.error =
            std::string("Backed up original project, but could not persist salvaged model cleanly: ") + error.what();
        return result;
    }

    result.ok = true;
    result.quarantinedFiles = report.skippedFiles;
    result.adoptedFiles = report.adoptedFiles;
    result.warnings = report.warnings;
    result.backupDirectory = backupDir.string();
    return result;
}

std::string writeProjectReportSourceChecked(const std::filesystem::path &projectRoot, const std::string &relativePath,
                                            const std::string &source, const std::string &expectedHash, bool force) {
    const auto root = projectRootDirectory(projectRoot);
    std::filesystem::path rel(relativePath);
    if (rel.is_absolute() || rel.lexically_normal().string().starts_with(".."))
        throw ProjectError("project.path", "Invalid report script path: " + relativePath);
    const auto normalized = rel.lexically_normal();
    if (normalized.empty() || *normalized.begin() != "scripts")
        throw ProjectError("project.path", "Report script path must live under scripts/: " + relativePath);
    const auto fullPath = root / normalized;
    ProjectSaveLock lock(root);
    if (!force && !expectedHash.empty()) {
        std::error_code ec;
        if (std::filesystem::is_regular_file(fullPath, ec)) {
            const auto currentHash = fileContentHash(fullPath);
            if (currentHash != expectedHash)
                throw ProjectError("project.changed",
                                   "Report script '" + relativePath +
                                       "' changed on disk since it was loaded; reload or pass force to overwrite");
        }
    }
    std::filesystem::create_directories(fullPath.parent_path());
    writeTextFileAtomically(fullPath, source);
    return hashTextSha256(source);
}

ProjectSession::ProjectSession(Project project)
    : savedStateJson_(project.serialize()), project_(std::move(project)), historyStates_{project_} {
    savedStateJson_ = project_.serialize();
}

Project &ProjectSession::project() noexcept { return project_; }
const Project &ProjectSession::project() const noexcept { return project_; }
bool ProjectSession::dirty() const noexcept { return dirty_; }
const std::vector<std::string> &ProjectSession::history() const noexcept { return historyLabels_; }
std::size_t ProjectSession::historyPosition() const noexcept { return historyPosition_; }

void ProjectSession::updateDirtyFromBaseline() { dirty_ = (project_.serialize() != savedStateJson_); }

void ProjectSession::setLastHistoryLabel(std::string label) {
    if (transactionSnapshot_)
        transactionLabel_ = std::move(label);
    if (historyPosition_ > 0 && historyPosition_ <= historyLabels_.size())
        historyLabels_[historyPosition_ - 1] = std::move(label);
}

void ProjectSession::replaceProject(Project project, bool markDirty) {
    project_ = std::move(project);
    historyStates_.assign(1, project_);
    historyLabels_.clear();
    historyPosition_ = 0;
    transactionSnapshot_.reset();
    transactionLabel_.clear();
    transactionJson_.clear();
    if (!markDirty)
        savedStateJson_ = project_.serialize();
    dirty_ = markDirty ? true : (project_.serialize() != savedStateJson_);
    notify();
}

void ProjectSession::markDirty() {
    dirty_ = true;
    notify();
}

void ProjectSession::markCleanBaseline() {
    savedStateJson_ = project_.serialize();
    dirty_ = false;
    notify();
}

void ProjectSession::adoptExternalProject(Project mergedProject, const std::string &sourceRevision) {
    transactionSnapshot_.reset();
    transactionLabel_.clear();
    transactionJson_.clear();
    mergedProject.adoptSourceRevisionFrom(project_);
    if (!sourceRevision.empty()) {
        mergedProject.sourceRevision_ = sourceRevision;
        mergedProject.sourceRoot_ = project_.sourceRoot_;
    }
    project_ = std::move(mergedProject);
    // Record merged state as a new history point so subsequent undo never restores a pre-merge snapshot
    // that would discard external changes.
    historyLabels_.resize(historyPosition_);
    historyStates_.resize(historyPosition_ + 1);
    historyLabels_.push_back("External merge");
    historyStates_.push_back(project_);
    ++historyPosition_;
    constexpr std::size_t maxHistoryStates = 101;
    if (historyStates_.size() > maxHistoryStates) {
        const auto drop = historyStates_.size() - maxHistoryStates;
        historyStates_.erase(historyStates_.begin(), historyStates_.begin() + static_cast<std::ptrdiff_t>(drop));
        historyLabels_.erase(historyLabels_.begin(), historyLabels_.begin() + static_cast<std::ptrdiff_t>(drop));
        historyPosition_ = historyPosition_ >= drop ? historyPosition_ - drop : 0;
    }
    updateDirtyFromBaseline();
    notify();
}

void ProjectSession::subscribe(Observer observer) { observers_.push_back(std::move(observer)); }

void ProjectSession::beginTransaction(std::string label) {
    if (transactionSnapshot_)
        throw ProjectError("transaction.nested", "Nested transactions are not supported");
    transactionJson_ = project_.serialize();
    transactionSnapshot_ = project_;
    transactionLabel_ = std::move(label);
}

void ProjectSession::commitTransaction() {
    if (!transactionSnapshot_)
        throw ProjectError("transaction.missing", "No transaction is active");
    const auto nowJson = project_.serialize();
    if (nowJson != transactionJson_) {
        historyLabels_.resize(historyPosition_);
        historyStates_.resize(historyPosition_ + 1);
        historyLabels_.push_back(transactionLabel_.empty() ? "Edit" : transactionLabel_);
        historyStates_.push_back(project_);
        ++historyPosition_;

        // Keep current state plus 100 undoable steps (101 states total).
        constexpr std::size_t maxHistoryStates = 101;
        if (historyStates_.size() > maxHistoryStates) {
            const auto drop = historyStates_.size() - maxHistoryStates;
            historyStates_.erase(historyStates_.begin(), historyStates_.begin() + static_cast<std::ptrdiff_t>(drop));
            const auto labelDrop = std::min(drop, historyLabels_.size());
            historyLabels_.erase(historyLabels_.begin(),
                                 historyLabels_.begin() + static_cast<std::ptrdiff_t>(labelDrop));
            historyPosition_ = historyPosition_ >= drop ? historyPosition_ - drop : 0;
        }
        dirty_ = (nowJson != savedStateJson_);
        notify();
    }
    transactionSnapshot_.reset();
    transactionLabel_.clear();
    transactionJson_.clear();
}

void ProjectSession::rollbackTransaction() {
    if (!transactionSnapshot_)
        throw ProjectError("transaction.missing", "No transaction is active");
    project_ = *transactionSnapshot_;
    transactionSnapshot_.reset();
    transactionLabel_.clear();
    transactionJson_.clear();
    updateDirtyFromBaseline();
    notify();
}

void ProjectSession::execute(std::string label, const std::function<void(Project &)> &mutation) {
    beginTransaction(std::move(label));
    try {
        mutation(project_);
        requireNoValidationErrors(project_);
        commitTransaction();
    } catch (...) {
        if (transactionSnapshot_)
            rollbackTransaction();
        throw;
    }
}

bool ProjectSession::canUndo() const noexcept { return historyPosition_ > 0; }
bool ProjectSession::canRedo() const noexcept { return historyPosition_ < historyLabels_.size(); }

bool ProjectSession::undo() {
    if (!canUndo())
        return false;
    --historyPosition_;
    auto restored = historyStates_[historyPosition_];
    restored.adoptSourceRevisionFrom(project_);
    project_ = std::move(restored);
    updateDirtyFromBaseline();
    notify();
    return true;
}

bool ProjectSession::redo() {
    if (!canRedo())
        return false;
    ++historyPosition_;
    auto restored = historyStates_[historyPosition_];
    restored.adoptSourceRevisionFrom(project_);
    project_ = std::move(restored);
    updateDirtyFromBaseline();
    notify();
    return true;
}

void ProjectSession::save(const std::filesystem::path &path) {
    project_.save(path);
    markCleanBaseline();
}

void ProjectSession::notify() {
    for (const auto &observer : observers_)
        observer();
}
void SelectionModel::select(ObjectId id, std::vector<ObjectId> related) {
    primary_ = id;
    related_ = std::move(related);
}
void SelectionModel::clear() {
    primary_.reset();
    related_.clear();
}
std::optional<ObjectId> SelectionModel::primary() const noexcept { return primary_; }
const std::vector<ObjectId> &SelectionModel::related() const noexcept { return related_; }
std::string version() { return OPENVLSI_BUILD_VERSION_VALUE; }

BuildInfo buildInfo() {
    BuildInfo info;
    info.version = OPENVLSI_BUILD_VERSION_VALUE;
    info.commit = OPENVLSI_BUILD_COMMIT_VALUE;
    info.buildTime = OPENVLSI_BUILD_TIME_VALUE;
    info.buildType = OPENVLSI_BUILD_TYPE_VALUE;
    info.hasGui = (OPENVLSI_BUILD_HAS_GUI_VALUE != 0);
    info.hasPython = (OPENVLSI_BUILD_HAS_PYTHON_VALUE != 0);
    info.hasOpenroad = (OPENVLSI_BUILD_HAS_OPENROAD_VALUE != 0);
    info.features = {"project_repair",
                     "project_recovery",
                     "schematic_add_pin",
                     "text_schematic",
                     "schematic_cell_parameters",
                     "ngspice_log_capture",
                     "simulation_metrics",
                     "simulation_analyses",
                     "simulation_experiments",
                     "simulation_measurements",
                     "waveform_analysis",
                     "pdk_status",
                     "pdk_build",
                     "save_revision_guard",
                     "layout_ports",
                     "layout_port_hierarchy",
                     "layout_connectivity",
                     "layout_lef_def",
                     "layout_port_drc",
                     "layout_references",
                     "layout_pex",
                     "pex_device_extraction",
                     "polygon_device_extraction",
                     "systemverilog_cells",
                     "digital_hdl",
                     "vcd_graphs",
                     "hdl_hierarchy",
                     "hdl_instance_symbols",
                     "mixed_signal",
                     "mixed_signal_validation",
                     "hdl_real_ports",
                     "hdl_bus_flatten",
                     "agent_authoring",
                     "symbol_library_autofill",
                     "schematic_validation",
                     "spice_import",
                     "simulation_trace",
                     "dependency_delete",
                     "simulation_templates",
                     "implementation_runs",
                     "implementation_openroad_plan",
                     "implementation_toolchain",
                     "implementation_execute",
                     "implementation_import",
                     "implementation_prepare",
                     "implementation_map",
                     "implementation_update",
                     "implementation_gds",
                     "drc_gdscheck",
                     "digital_flow_help"};
    std::vector<std::string> unique;
    std::unordered_set<std::string> seen;
    for (auto &feature : info.features)
        if (seen.insert(feature).second)
            unique.push_back(std::move(feature));
    info.features = std::move(unique);
    return info;
}
} // namespace openvlsi
