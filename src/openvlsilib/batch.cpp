#include "openvlsilib/batch.hpp"

#include "openvlsilib/agent_api.hpp"
#include "openvlsilib/operations.hpp"

#include <algorithm>
#include <chrono>
#include <fstream>
#include <set>
#include <sstream>

namespace openvlsi {
namespace {

using nlohmann::json;

[[noreturn]] void fail(const std::string &code, const std::string &message) { throw ProjectError(code, message); }

std::string requireString(const json &args, const char *key) {
    if (!args.contains(key) || !args.at(key).is_string() || args.at(key).get<std::string>().empty())
        fail("batch.argument", std::string("Operation argument '") + key + "' must be a non-empty string");
    return args.at(key).get<std::string>();
}

std::string optionalString(const json &args, const char *key, const std::string &fallback = {}) {
    if (!args.contains(key) || args.at(key).is_null())
        return fallback;
    if (!args.at(key).is_string())
        fail("batch.argument", std::string("Operation argument '") + key + "' must be a string");
    return args.at(key).get<std::string>();
}

Coordinate reqInt(const json &args, const char *key) {
    if (!args.contains(key) || !args.at(key).is_number_integer())
        fail("batch.argument", std::string("Operation argument '") + key + "' must be an integer");
    return args.at(key).get<Coordinate>();
}

Coordinate optInt(const json &args, const char *key, Coordinate fallback = 0) {
    if (!args.contains(key) || args.at(key).is_null())
        return fallback;
    if (!args.at(key).is_number())
        fail("batch.argument", std::string("Operation argument '") + key + "' must be a number");
    return static_cast<Coordinate>(args.at(key).get<double>());
}

double optDouble(const json &args, const char *key, double fallback = 0.0) {
    if (!args.contains(key) || args.at(key).is_null())
        return fallback;
    if (!args.at(key).is_number())
        fail("batch.argument", std::string("Operation argument '") + key + "' must be a number");
    return args.at(key).get<double>();
}

template <typename Map>
ObjectId resolveNamed(const Map &map, const json &value, const std::string &kind, const std::string &notFoundCode) {
    if (value.is_number_integer()) {
        const auto id = value.get<ObjectId>();
        if (map.find(id) == map.end())
            fail(notFoundCode, "Unknown " + kind + " id " + std::to_string(id));
        return id;
    }
    if (value.is_string()) {
        const auto text = value.get<std::string>();
        for (const auto &[id, obj] : map)
            if (obj.name == text)
                return id;
        fail(notFoundCode, "No " + kind + " named '" + text + "'");
    }
    fail("batch.argument", kind + " reference must be an id or name");
}

ObjectId resolveCellId(const Project &project, const json &value, bool layout) {
    if (layout)
        return resolveNamed(project.layoutCells, value, "layout", "layout.not_found");
    return resolveNamed(project.schematicCells, value, "schematic", "schematic.not_found");
}

ObjectId resolveLayoutTarget(const Project &project, const json &args) {
    if (args.contains("layout"))
        return resolveCellId(project, args.at("layout"), true);
    if (args.contains("cell"))
        return resolveCellId(project, args.at("cell"), true);
    fail("batch.argument", "Operation requires 'layout' (id or name)");
}

ObjectId resolveSchematicTarget(const Project &project, const json &args) {
    if (args.contains("schematic"))
        return resolveCellId(project, args.at("schematic"), false);
    if (args.contains("cell"))
        return resolveCellId(project, args.at("cell"), false);
    fail("batch.argument", "Operation requires 'schematic' or 'cell' (id or name)");
}

ObjectId resolveInstanceId(const SchematicCell &cell, const json &value) {
    if (value.is_number_integer()) {
        const auto id = value.get<ObjectId>();
        if (!cell.instances.contains(id))
            fail("schematic.instance", "Unknown instance id " + std::to_string(id));
        return id;
    }
    if (value.is_string()) {
        const auto text = value.get<std::string>();
        for (const auto &[id, inst] : cell.instances)
            if (inst.name == text)
                return id;
        fail("schematic.instance", "No instance named '" + text + "' in schematic '" + cell.name + "'");
    }
    fail("batch.argument", "Instance reference must be an id or name");
}

ObjectId resolveNetId(const SchematicCell &cell, const json &value) {
    if (value.is_number_integer()) {
        const auto id = value.get<ObjectId>();
        if (!cell.nets.contains(id))
            fail("schematic.net", "Unknown net id " + std::to_string(id));
        return id;
    }
    if (value.is_string()) {
        const auto text = value.get<std::string>();
        for (const auto &[id, net] : cell.nets)
            if (net.name == text)
                return id;
        fail("schematic.net", "No net named '" + text + "' in schematic '" + cell.name + "'");
    }
    fail("batch.argument", "Net reference must be an id or name");
}

std::vector<ObjectId> resolvePinList(const SchematicCell &cell, const json &value) {
    if (!value.is_array())
        fail("batch.argument", "Pin list must be an array of pin ids, '<instance>.<pin>', or unique pin names");
    std::vector<ObjectId> pins;
    for (const auto &entry : value) {
        if (entry.is_number_integer())
            pins.push_back(entry.get<ObjectId>());
        else if (entry.is_string())
            pins.push_back(resolveSchematicPin(cell, entry.get<std::string>()));
        else
            fail("batch.argument", "Each pin entry must be an integer id or string");
    }
    return pins;
}

Orientation parseOrientation(const json &args) {
    const auto text = optionalString(args, "orientation", "r0");
    return parseOrientationName(text);
}

std::vector<Parameter> parseParameters(const json &args) {
    std::vector<Parameter> params;
    if (!args.contains("parameters") || args.at("parameters").is_null())
        return params;
    const auto &p = args.at("parameters");
    if (p.is_object()) {
        for (auto it = p.begin(); it != p.end(); ++it) {
            if (!it.value().is_string() && !it.value().is_number() && !it.value().is_boolean())
                fail("batch.argument", "Parameter values must be strings or numbers");
            std::string value = it.value().is_string() ? it.value().get<std::string>() : it.value().dump();
            params.push_back({0, it.key(), value});
        }
    } else if (p.is_array()) {
        for (const auto &entry : p) {
            if (!entry.is_object() || !entry.contains("name") || !entry.contains("value"))
                fail("batch.argument", "Parameter entries must have 'name' and 'value'");
            params.push_back(
                {0, entry.at("name").get<std::string>(),
                 entry.at("value").is_string() ? entry.at("value").get<std::string>() : entry.at("value").dump()});
        }
    } else {
        fail("batch.argument", "'parameters' must be an object or array of {name, value}");
    }
    return params;
}

ObjectId resolveLayerId(Project &project, ObjectId layoutId, const json &args) {
    auto &layout = project.layoutCells.at(layoutId);
    json layerRef;
    if (args.contains("layer"))
        layerRef = args.at("layer");
    else if (args.contains("layer_name"))
        layerRef = args.at("layer_name");
    else if (args.contains("layer_number"))
        layerRef = args.at("layer_number");
    else
        fail("batch.argument", "Operation requires 'layer' (name, GDS number, or layer id)");

    if (layerRef.is_string()) {
        const auto name = layerRef.get<std::string>();
        for (const auto &[id, layer] : project.layers)
            if (layer.name == name && (layer.layout == 0 || layer.layout == layoutId))
                return id;
        if (args.value("create", false)) {
            const int number = args.value("layer_number", 1);
            return addLayer(project, name, number, layoutId, layout.pdk);
        }
        fail("layout.layer", "No layer named '" + name + "' is available for this layout");
    }
    if (layerRef.is_number_integer()) {
        const auto number = layerRef.get<int>();
        for (const auto &[id, layer] : project.layers)
            if (layer.number == number && (layer.layout == 0 || layer.layout == layoutId) &&
                layer.datatype == args.value("datatype", 0))
                return id;
        if (project.layers.contains(static_cast<ObjectId>(number)))
            return static_cast<ObjectId>(number);
        if (args.value("create", true))
            return addLayer(project, "Layer " + std::to_string(number), number, layoutId, layout.pdk,
                            args.value("datatype", 0));
        fail("layout.layer", "No layer with number " + std::to_string(number) + " exists");
    }
    fail("batch.argument", "'layer' must be a layer name string or layer/GDS number");
}

Rect parseRect(const json &args) {
    Rect r{reqInt(args, "x"), reqInt(args, "y"), reqInt(args, "width"), reqInt(args, "height")};
    if (r.width <= 0 || r.height <= 0)
        fail("batch.argument", "Rectangle width and height must be positive");
    return r;
}

std::vector<Parameter> parametersFromUpdate(const json &args) { return parseParameters(args); }

json applyBatchOperation(Project &project, const std::string &op, const json &args) {
    if (op == "schematic_create_cell") {
        const auto name = requireString(args, "name");
        const auto kind = optionalString(args, "kind", "drawn");
        const auto pdk = optionalString(args, "pdk", genericPdkId);
        ObjectId id = 0;
        if (kind == "drawn")
            id = createSchematicCell(project, name, pdk);
        else if (kind == "text")
            id = createTextSchematicCell(project, name, pdk, optionalString(args, "source"),
                                         optionalString(args, "source_path"));
        else if (kind == "systemverilog")
            id = createSystemVerilogCell(project, name, pdk, optionalString(args, "source"));
        else
            fail("batch.argument", "Unknown schematic kind '" + kind + "' (expected drawn, text, or systemverilog)");
        return {{"cell", id}, {"name", project.schematicCells.at(id).name}, {"kind", kind}};
    }
    if (op == "schematic_import_spice") {
        const auto name = requireString(args, "name");
        const auto source = optionalString(args, "source");
        const auto pdk = optionalString(args, "pdk", genericPdkId);
        const bool drawn = args.value("drawn", false);
        const auto imported = createSchematicFromSpice(project, name, pdk, source, drawn);
        return {{"cell", imported.cell}, {"warnings", imported.warnings}};
    }
    if (op == "schematic_set_source") {
        const auto cellId = resolveSchematicTarget(project, args);
        const auto kind = optionalString(args, "kind");
        bool sv = false;
        if (kind == "systemverilog") {
            sv = true;
        } else if (kind == "text" || kind == "spice") {
            sv = false;
        } else {
            const auto &cell = project.schematicCells.at(cellId);
            sv = cell.systemVerilogSchematic;
        }
        const auto res = setSchematicSourceText(project, cellId, sv, optionalString(args, "source"),
                                                optionalString(args, "source_path"), args.value("convert", false));
        return {{"cell", cellId},
                {"converted", res.converted},
                {"added_pins", res.addedPins},
                {"removed_pins", res.removedPins},
                {"notes", res.notes}};
    }
    if (op == "schematic_add_component") {
        const auto cellId = resolveSchematicTarget(project, args);
        ComponentRequest req;
        req.type = optionalString(args, "type");
        req.symbol = optionalString(args, "symbol");
        req.name = optionalString(args, "name");
        req.x = optInt(args, "x", 0);
        req.y = optInt(args, "y", 0);
        req.parameters = parseParameters(args);
        req.orientation = parseOrientation(args);
        if (req.type.empty() && req.symbol.empty())
            fail("batch.argument", "schematic_add_component requires 'type' or 'symbol'");
        const auto placed = addSchematicComponent(project, cellId, req);
        json pins = json::array();
        for (const auto &pin : placed.pins)
            pins.push_back({{"id", pin.id}, {"name", pin.name}});
        return {{"instance", placed.instance},
                {"symbol", placed.symbol},
                {"name", placed.instanceName},
                {"symbol_name", placed.symbolName},
                {"pins", pins}};
    }
    if (op == "schematic_add_circuit") {
        const auto cellId = resolveSchematicTarget(project, args);
        if (!args.contains("components") || !args.at("components").is_array())
            fail("batch.argument", "schematic_add_circuit requires a 'components' array");
        CircuitRequest req;
        for (const auto &c : args.at("components")) {
            ComponentRequest cr;
            cr.type = optionalString(c, "type");
            cr.symbol = optionalString(c, "symbol");
            cr.name = optionalString(c, "name");
            cr.x = optInt(c, "x", 0);
            cr.y = optInt(c, "y", 0);
            cr.parameters = parseParameters(c);
            cr.orientation = parseOrientation(c);
            req.components.push_back(std::move(cr));
        }
        if (args.contains("nets") && args.at("nets").is_array()) {
            for (const auto &n : args.at("nets")) {
                CircuitNetRequest nr;
                nr.name = optionalString(n, "name");
                nr.x = optInt(n, "x", 0);
                nr.y = optInt(n, "y", 0);
                if (n.contains("pins") && n.at("pins").is_array())
                    for (const auto &p : n.at("pins"))
                        nr.pins.push_back(p.get<std::string>());
                req.nets.push_back(std::move(nr));
            }
        }
        const auto placed = addSchematicCircuit(project, cellId, req);
        json comps = json::array(), nets = json::array();
        for (const auto &c : placed.components)
            comps.push_back({{"instance", c.instance}, {"name", c.instanceName}, {"symbol", c.symbol}});
        for (const auto id : placed.nets)
            nets.push_back(id);
        return {{"instances", comps}, {"nets", nets}};
    }
    if (op == "schematic_add_instance") {
        const auto cellId = resolveSchematicTarget(project, args);
        ObjectId symbolId = 0;
        if (args.contains("symbol_id"))
            symbolId = args.at("symbol_id").get<ObjectId>();
        else {
            const auto &cell = project.schematicCells.at(cellId);
            const auto symName = requireString(args, "symbol");
            for (const auto &[id, sym] : cell.symbols)
                if (sym.name == symName) {
                    symbolId = id;
                    break;
                }
            if (symbolId == 0)
                fail("schematic.symbol", "Symbol '" + symName + "' is not present in schematic '" + cell.name + "'");
        }
        const auto instId = addSchematicInstance(project, cellId, symbolId, optionalString(args, "name"),
                                                 optInt(args, "x", 0), optInt(args, "y", 0), parseOrientation(args));
        return {{"instance", instId}, {"symbol", symbolId}};
    }
    if (op == "schematic_set_parameter") {
        const auto cellId = resolveSchematicTarget(project, args);
        const auto &cell = project.schematicCells.at(cellId);
        const auto name = requireString(args, "name");
        std::string value = args.contains("value") && args.at("value").is_string()
                                ? args.at("value").get<std::string>()
                                : (args.contains("value") ? args.at("value").dump() : "");
        if (value.empty() && args.contains("value") == false)
            fail("batch.argument", "schematic_set_parameter requires 'value'");
        if (args.contains("instance") || args.contains("instance_name")) {
            const auto instId =
                resolveInstanceId(cell, args.contains("instance") ? args.at("instance") : args.at("instance_name"));
            setSchematicParameter(project, cellId, instId, name, value);
            return {{"instance", instId}, {"name", name}, {"value", value}};
        }
        setSchematicCellParameter(project, cellId, name, value);
        return {{"cell", cellId}, {"name", name}, {"value", value}};
    }
    if (op == "schematic_add_comment") {
        const auto cellId = resolveSchematicTarget(project, args);
        const auto id = addSchematicComment(project, cellId, requireString(args, "text"), optInt(args, "x", 0),
                                            optInt(args, "y", 0));
        return {{"comment", id}};
    }
    if (op == "schematic_add_net") {
        const auto cellId = resolveSchematicTarget(project, args);
        auto &cell = project.schematicCells.at(cellId);
        std::vector<ObjectId> pins;
        if (args.contains("pins"))
            pins = resolvePinList(cell, args.at("pins"));
        const auto id = addNet(project, cellId, optionalString(args, "name"), std::move(pins), optInt(args, "x", 0),
                               optInt(args, "y", 0), args.value("merge", false));
        return {{"net", id}, {"name", cell.nets.at(id).name}, {"pins", cell.nets.at(id).pins}};
    }
    if (op == "schematic_remove_net") {
        const auto cellId = resolveSchematicTarget(project, args);
        const auto netId = resolveNetId(project.schematicCells.at(cellId), args.at("net"));
        removeSchematicNet(project, cellId, netId);
        return {{"removed_net", netId}};
    }
    if (op == "schematic_update_net") {
        const auto cellId = resolveSchematicTarget(project, args);
        auto &cell = project.schematicCells.at(cellId);
        const auto netId = resolveNetId(cell, args.at("net"));
        std::vector<ObjectId> addPins, removePins;
        if (args.contains("add_pins"))
            addPins = resolvePinList(cell, args.at("add_pins"));
        if (args.contains("remove_pins"))
            removePins = resolvePinList(cell, args.at("remove_pins"));
        updateSchematicNet(project, cellId, netId, optionalString(args, "name"), addPins, removePins);
        return {{"net", netId}, {"name", cell.nets.at(netId).name}, {"pins", cell.nets.at(netId).pins}};
    }
    if (op == "schematic_merge_nets") {
        const auto cellId = resolveSchematicTarget(project, args);
        auto &cell = project.schematicCells.at(cellId);
        const auto target = resolveNetId(cell, args.contains("target") ? args.at("target") : args.at("into"));
        const auto sourceKey = args.contains("source") ? "source" : "from";
        const auto source = resolveNetId(cell, args.at(sourceKey));
        mergeSchematicNets(project, cellId, source, target);
        return {{"net", target}, {"merged_net", source}};
    }
    if (op == "schematic_split_net") {
        const auto cellId = resolveSchematicTarget(project, args);
        const auto netId = resolveNetId(project.schematicCells.at(cellId), args.at("net"));
        const auto fromPin = resolvePinList(project.schematicCells.at(cellId), json::array({args.at("from_pin")}))[0];
        const auto toPin = resolvePinList(project.schematicCells.at(cellId), json::array({args.at("to_pin")}))[0];
        const auto split = splitSchematicNet(project, cellId, netId, fromPin, toPin, {});
        return {{"changed", split.changed}, {"original_net", split.originalNetId}, {"new_net", split.newNetId}};
    }
    if (op == "schematic_remove_instances") {
        const auto cellId = resolveSchematicTarget(project, args);
        const auto &cell = project.schematicCells.at(cellId);
        if (!args.contains("instances") || !args.at("instances").is_array())
            fail("batch.argument", "schematic_remove_instances requires an 'instances' array");
        std::vector<ObjectId> ids;
        for (const auto &entry : args.at("instances"))
            ids.push_back(resolveInstanceId(cell, entry));
        removeSchematicInstances(project, cellId, ids);
        return {{"removed_instances", ids}};
    }
    if (op == "schematic_update_instances") {
        const auto cellId = resolveSchematicTarget(project, args);
        const auto &cell = project.schematicCells.at(cellId);
        std::vector<SchematicInstanceUpdate> updates;
        if (args.contains("updates") && args.at("updates").is_array()) {
            for (const auto &u : args.at("updates")) {
                SchematicInstanceUpdate item;
                item.instance = resolveInstanceId(cell, u.at("instance"));
                if (u.contains("x") && !u.at("x").is_null())
                    item.x = u.at("x").get<Coordinate>();
                if (u.contains("y") && !u.at("y").is_null())
                    item.y = u.at("y").get<Coordinate>();
                if (u.contains("orientation") && u.at("orientation").is_string())
                    item.orientation = parseOrientationName(u.at("orientation").get<std::string>());
                updates.push_back(item);
            }
        } else if (args.contains("instances") && args.at("instances").is_array()) {
            for (const auto &entry : args.at("instances")) {
                SchematicInstanceUpdate item;
                item.instance = resolveInstanceId(cell, entry);
                if (args.contains("x"))
                    item.x = optInt(args, "x");
                if (args.contains("y"))
                    item.y = optInt(args, "y");
                if (args.contains("orientation"))
                    item.orientation = parseOrientation(args);
                updates.push_back(item);
            }
        } else {
            fail("batch.argument", "schematic_update_instances requires 'updates' or 'instances'");
        }
        updateSchematicInstances(project, cellId, updates);
        return {{"updated", updates.size()}};
    }
    if (op == "schematic_wrap_instances") {
        const auto cellId = resolveSchematicTarget(project, args);
        const auto &cell = project.schematicCells.at(cellId);
        std::vector<ObjectId> ids;
        for (const auto &entry : args.at("instances"))
            ids.push_back(resolveInstanceId(cell, entry));
        const auto wrapped = wrapSchematicInstances(project, cellId, ids, optionalString(args, "child_name"));
        return {{"cell", wrapped.cell}, {"instance", wrapped.instance}, {"symbol", wrapped.symbol}};
    }
    if (op == "schematic_remove_cell") {
        const auto cellId = resolveSchematicTarget(project, args);
        if (args.value("cascade", false))
            removeSchematicCascade(project, cellId);
        else
            removeSchematicCell(project, cellId);
        return {{"removed_cell", cellId}};
    }

    // Layout operations.
    if (op == "layout_create_cell") {
        const auto name = requireString(args, "name");
        const auto pdk = optionalString(args, "pdk", genericPdkId);
        const auto id = createLayoutCell(project, name, pdk, optionalString(args, "stack"));
        return {{"layout", id}, {"name", project.layoutCells.at(id).name}};
    }
    if (op == "layout_from_schematic") {
        const auto schId = resolveSchematicTarget(project, args);
        const auto id =
            createLayoutFromSchematic(project, schId, optionalString(args, "name"), optionalString(args, "stack"));
        return {{"layout", id}, {"name", project.layoutCells.at(id).name}};
    }
    if (op == "layout_link_schematic") {
        const auto layId = resolveLayoutTarget(project, args);
        const auto schId = resolveSchematicTarget(project, args);
        linkLayoutToSchematic(project, layId, schId);
        return {{"layout", layId}, {"schematic", schId}};
    }
    if (op == "layout_add_layer") {
        const auto layId = resolveLayoutTarget(project, args);
        const auto id = addLayer(project, requireString(args, "name"), static_cast<int>(reqInt(args, "number")), layId,
                                 optionalString(args, "pdk"), static_cast<int>(optInt(args, "datatype", 0)));
        return {{"layer_id", id}, {"number", project.layers.at(id).number}, {"name", project.layers.at(id).name}};
    }
    if (op == "layout_add_rect" || op == "layout_add_rectangle") {
        const auto layId = resolveLayoutTarget(project, args);
        const auto layerId = resolveLayerId(project, layId, args);
        const auto id = addRectangle(project, layId, layerId, parseRect(args));
        return {{"shape", id}, {"layer_id", layerId}};
    }
    if (op == "layout_add_polygon") {
        const auto layId = resolveLayoutTarget(project, args);
        const auto layerId = resolveLayerId(project, layId, args);
        std::vector<LayoutPoint> points;
        if (!args.contains("points") || !args.at("points").is_array() || args.at("points").size() < 3)
            fail("batch.argument", "layout_add_polygon requires at least 3 'points' [[x,y], ...]");
        for (const auto &p : args.at("points")) {
            if (!p.is_array() || p.size() < 2)
                fail("batch.argument", "Each point must be [x, y]");
            points.push_back({p.at(0).get<Coordinate>(), p.at(1).get<Coordinate>()});
        }
        const auto id = addPolygon(project, layId, layerId, points);
        return {{"shape", id}, {"layer_id", layerId}};
    }
    if (op == "layout_add_text") {
        const auto layId = resolveLayoutTarget(project, args);
        const auto layerId = resolveLayerId(project, layId, args);
        const auto id = addText(project, layId, layerId, optInt(args, "x", 0), optInt(args, "y", 0),
                                requireString(args, "text"), optInt(args, "height", 1000));
        return {{"shape", id}};
    }
    if (op == "layout_add_port") {
        const auto layId = resolveLayoutTarget(project, args);
        const auto layerId = resolveLayerId(project, layId, args);
        const auto dir = parsePortDirection(optionalString(args, "direction", "inout"));
        const auto side = parsePortSide(optionalString(args, "side", "left"));
        if (!dir || !side)
            fail("batch.argument", "Invalid port direction or side");
        const auto id = addPort(project, layId, requireString(args, "name"), layerId, parseRect(args), *dir, *side);
        return {{"port", id}};
    }
    if (op == "layout_add_instance") {
        const auto parentId = resolveLayoutTarget(project, args);
        const auto childId = resolveCellId(project, args.at("child"), true);
        const auto id = addLayoutInstance(project, parentId, childId, optionalString(args, "name"),
                                          optInt(args, "x", 0), optInt(args, "y", 0), parseOrientation(args));
        return {{"instance", id}};
    }
    if (op == "layout_bind_device") {
        const auto layId = resolveLayoutTarget(project, args);
        const auto schId = resolveSchematicTarget(project, args);
        const auto instId = resolveInstanceId(project.schematicCells.at(schId), args.at("schematic_instance"));
        bindLayoutDevice(project, layId, reqInt(args, "layout_object"), schId, instId);
        return {{"layout", layId}, {"layout_object", reqInt(args, "layout_object")}, {"schematic_instance", instId}};
    }
    if (op == "layout_unbind_device") {
        const auto layId = resolveLayoutTarget(project, args);
        unbindLayoutDevice(project, layId, reqInt(args, "layout_object"));
        return {{"layout", layId}, {"layout_object", reqInt(args, "layout_object")}};
    }
    if (op == "layout_move_shapes") {
        const auto layId = resolveLayoutTarget(project, args);
        const auto ids = args.at("shapes").get<std::vector<ObjectId>>();
        const auto dx = optInt(args, "dx", 0), dy = optInt(args, "dy", 0);
        for (const auto id : ids)
            moveRectangle(project, layId, id, dx, dy);
        return {{"moved", ids.size()}};
    }
    if (op == "layout_remove_item" || op == "layout_delete_cell") {
        const auto id = op == "layout_delete_cell" ? resolveLayoutTarget(project, args) : reqInt(args, "id");
        removeLayoutItem(project, id);
        return {{"removed", id}};
    }

    // Simulation metadata operations.
    if (op == "simulation_create") {
        SimulationItem item;
        item.id = project.nextId();
        item.name = requireString(args, "name");
        requireUniqueSimulationName(project, item.name);
        item.schematic =
            args.contains("schematic") || args.contains("cell") ? resolveSchematicTarget(project, args) : 0;
        item.simulator = optionalString(args, "simulator", "ngspice");
        item.analysis = optionalString(args, "analysis", "transient");
        item.start = optDouble(args, "start", 0.0);
        item.stop = optDouble(args, "stop", 1.0);
        item.step = optDouble(args, "step", 0.01);
        item.directives = optionalString(args, "directives");
        item.captureSignals = optionalString(args, "capture_signals");
        item.modelSection = optionalString(args, "model_section");
        item.temperature = optDouble(args, "temperature", 27.0);
        if (args.contains("parameters") && args.at("parameters").is_object())
            item.parameters = args.at("parameters").get<std::map<std::string, double>>();
        const auto id = item.id;
        project.simulations.emplace(id, std::move(item));
        return {{"simulation", id}, {"name", project.simulations.at(id).name}};
    }
    if (op == "simulation_update") {
        const ObjectId id = [&] {
            if (args.contains("simulation") && args.at("simulation").is_number_integer())
                return args.at("simulation").get<ObjectId>();
            const auto name = args.value("simulation", std::string{});
            for (const auto &[sid, s] : project.simulations)
                if (s.name == name || s.name == optionalString(args, "name"))
                    return sid;
            fail("simulation.not_found", "Unknown simulation reference");
        }();
        auto &item = project.simulations.at(id);
        if (args.contains("new_name")) {
            const auto nn = requireString(args, "new_name");
            requireUniqueSimulationName(project, nn, id);
            item.name = nn;
        }
        if (args.contains("analysis"))
            item.analysis = optionalString(args, "analysis");
        if (args.contains("directives"))
            item.directives = optionalString(args, "directives");
        if (args.contains("capture_signals"))
            item.captureSignals = optionalString(args, "capture_signals");
        if (args.contains("stop"))
            item.stop = optDouble(args, "stop", item.stop);
        if (args.contains("step"))
            item.step = optDouble(args, "step", item.step);
        if (args.contains("start"))
            item.start = optDouble(args, "start", item.start);
        if (args.contains("schematic") || args.contains("cell"))
            item.schematic = resolveSchematicTarget(project, args);
        return {{"simulation", id}, {"name", item.name}};
    }
    if (op == "simulation_remove") {
        ObjectId id = 0;
        if (args.contains("simulation") && args.at("simulation").is_number_integer())
            id = args.at("simulation").get<ObjectId>();
        else {
            const auto name = optionalString(args, "simulation", optionalString(args, "name"));
            for (const auto &[sid, s] : project.simulations)
                if (s.name == name)
                    id = sid;
        }
        if (id == 0 || !project.simulations.contains(id))
            fail("simulation.not_found", "Unknown simulation to remove");
        removeSimulationItem(project, id);
        return {{"removed_simulation", id}};
    }

    fail("batch.unknown_op", "Unknown batch operation '" + op +
                                 "'. See docs/user/automation/cli.md for the supported batch operation list.");
}

constexpr const char *kSourceDirs[] = {"sch", "lay", "impl", "sim", "scripts"};

std::filesystem::path checkpointsRoot(const std::filesystem::path &root) { return root / "build" / ".checkpoints"; }

struct JournalEntry {
    std::filesystem::path path;
    std::uint64_t seq = 0;
    std::string label;
};

std::vector<JournalEntry> listEntries(const std::filesystem::path &dir) {
    std::vector<JournalEntry> out;
    std::error_code ec;
    if (!std::filesystem::is_directory(dir, ec))
        return out;
    for (const auto &entry : std::filesystem::directory_iterator(dir, ec)) {
        if (!entry.is_directory())
            continue;
        const auto name = entry.path().filename().string();
        const auto dash = name.find('-');
        try {
            const auto seq = std::stoull(dash == std::string::npos ? name : name.substr(0, dash));
            JournalEntry item{entry.path(), seq, ""};
            std::ifstream meta(entry.path() / "checkpoint.json");
            if (meta) {
                const auto j = json::parse(meta, nullptr, false);
                if (j.is_object() && j.contains("label") && j.at("label").is_string())
                    item.label = j.at("label").get<std::string>();
            }
            if (item.label.empty())
                item.label = dash == std::string::npos ? name : name.substr(dash + 1);
            out.push_back(std::move(item));
        } catch (...) {
        }
    }
    std::sort(out.begin(), out.end(), [](const auto &a, const auto &b) { return a.seq < b.seq; });
    return out;
}

std::string slugify(const std::string &text) {
    std::string out;
    for (unsigned char ch : text) {
        if (std::isalnum(ch) || ch == '-' || ch == '_')
            out.push_back(static_cast<char>(ch));
        else if (!out.empty() && out.back() != '-')
            out.push_back('-');
        if (out.size() >= 48)
            break;
    }
    while (!out.empty() && out.back() == '-')
        out.pop_back();
    return out.empty() ? "checkpoint" : out;
}

void copySourceTree(const std::filesystem::path &fromRoot, const std::filesystem::path &toRoot) {
    std::error_code ec;
    std::filesystem::create_directories(toRoot, ec);
    std::filesystem::copy_file(fromRoot / "project.ovpro", toRoot / "project.ovpro",
                               std::filesystem::copy_options::overwrite_existing, ec);
    for (const char *dirName : kSourceDirs) {
        const auto src = fromRoot / dirName;
        if (!std::filesystem::exists(src, ec))
            continue;
        const auto dst = toRoot / dirName;
        std::filesystem::remove_all(dst, ec);
        std::filesystem::copy(src, dst, std::filesystem::copy_options::recursive, ec);
    }
}

std::string createSnapshot(const std::filesystem::path &root, const std::string &stackName, const std::string &label) {
    const auto stackDir = checkpointsRoot(root) / stackName;
    std::filesystem::create_directories(stackDir);
    auto maxSeq = std::uint64_t{0};
    for (const auto &e : listEntries(stackDir))
        maxSeq = std::max(maxSeq, e.seq);
    for (const auto &e : listEntries(checkpointsRoot(root) / (stackName == "undo" ? "redo" : "undo")))
        maxSeq = std::max(maxSeq, e.seq);

    for (std::uint64_t candidate = maxSeq + 1; candidate < maxSeq + 100000; ++candidate) {
        const auto finalDir = stackDir / (std::to_string(candidate) + "-" + slugify(label));
        const auto staging = stackDir / (".tmp-" + std::to_string(candidate));
        std::error_code ec;
        std::filesystem::remove_all(staging, ec);
        std::filesystem::create_directories(staging, ec);
        copySourceTree(root, staging);
        {
            std::ofstream meta(staging / "checkpoint.json");
            meta << json{{"label", label},
                         {"seq", candidate},
                         {"created_ms", std::chrono::duration_cast<std::chrono::milliseconds>(
                                            std::chrono::system_clock::now().time_since_epoch())
                                            .count()}}
                        .dump(2);
        }
        if (std::filesystem::create_directory(finalDir, ec)) {
            // Rename staging content into the atomically created finalDir.
            for (const auto &item : std::filesystem::directory_iterator(staging)) {
                std::filesystem::rename(item.path(), finalDir / item.path().filename(), ec);
            }
            std::filesystem::remove_all(staging, ec);
            return label;
        }
        std::filesystem::remove_all(staging, ec);
    }
    return {};
}

void restoreSnapshotFiles(const std::filesystem::path &snapshotDir, const std::filesystem::path &root) {
    std::error_code ec;
    // Restore sidecar directories by replacing them from staged copies, then project.ovpro last.
    for (const char *dirName : kSourceDirs) {
        const auto src = snapshotDir / dirName;
        const auto dst = root / dirName;
        if (std::filesystem::exists(src, ec)) {
            const auto tmp = root / ("." + std::string(dirName) + ".restore-tmp");
            std::filesystem::remove_all(tmp, ec);
            std::filesystem::copy(src, tmp, std::filesystem::copy_options::recursive, ec);
            std::filesystem::remove_all(dst, ec);
            std::filesystem::rename(tmp, dst, ec);
        } else {
            std::filesystem::remove_all(dst, ec);
        }
    }
    std::filesystem::create_directories(root, ec);
    const auto tmpPro = root / ".project.ovpro.restore-tmp";
    std::filesystem::copy_file(snapshotDir / "project.ovpro", tmpPro, std::filesystem::copy_options::overwrite_existing,
                               ec);
    if (ec)
        fail("project.checkpoint", "Checkpoint is missing project.ovpro: " + snapshotDir.string());
    std::filesystem::rename(tmpPro, root / "project.ovpro", ec);
    if (ec)
        fail("project.checkpoint", "Unable to publish restored project.ovpro: " + ec.message());
}

ProjectCheckpointResult restoreFromStack(const std::filesystem::path &root, const std::string &fromStack,
                                         const std::string &toStack, const std::string &emptyMessage) {
    ProjectCheckpointResult result;
    try {
        const auto entries = listEntries(checkpointsRoot(root) / fromStack);
        if (entries.empty()) {
            result.error = emptyMessage;
            return result;
        }
        const auto entry = entries.back();
        const auto label = entry.label;
        // Snapshot current on-disk state onto the opposite stack first (never clearing stacks mid-restore).
        createSnapshot(root, toStack, label);
        restoreSnapshotFiles(entry.path, root);
        std::error_code ec;
        std::filesystem::remove_all(entry.path, ec);
        result.ok = true;
        result.label = label;
        return result;
    } catch (const std::exception &e) {
        result.error = e.what();
        return result;
    }
}

} // namespace

nlohmann::json ProjectBatchResult::toJson() const {
    json arr = json::array();
    for (const auto &item : results) {
        json entry{{"op", item.op}, {"ok", item.ok}};
        if (item.ok)
            entry["result"] = item.result;
        if (!item.error.empty())
            entry["error"] = item.error;
        if (!item.code.empty())
            entry["code"] = item.code;
        arr.push_back(std::move(entry));
    }
    json out{{"ok", ok}, {"dry_run", dryRun}, {"rolled_back", rolledBack}, {"results", std::move(arr)}};
    if (!error.empty())
        out["error"] = error;
    if (!code.empty())
        out["code"] = code;
    return out;
}

ProjectBatchResult executeProjectBatch(ProjectSession &session, const nlohmann::json &batchSpec, bool dryRun) {
    ProjectBatchResult result;
    result.dryRun = dryRun;
    std::string label = "Batch edit";
    json ops;
    if (batchSpec.is_array()) {
        ops = batchSpec;
    } else if (batchSpec.is_object() && batchSpec.contains("operations") && batchSpec.at("operations").is_array()) {
        ops = batchSpec.at("operations");
        label = optionalString(batchSpec, "label", "Batch edit");
    } else {
        result.ok = false;
        result.code = "batch.spec";
        result.error = "Batch spec must be a JSON array of operations or an object with an 'operations' array";
        return result;
    }

    Project candidate = session.project();
    for (std::size_t index = 0; index < ops.size(); ++index) {
        const auto &entry = ops.at(index);
        BatchOperationResult step;
        step.op = entry.is_object() && entry.contains("op") && entry.at("op").is_string()
                      ? entry.at("op").get<std::string>()
                      : "";
        try {
            if (step.op.empty())
                fail("batch.op", "Operation #" + std::to_string(index + 1) + " is missing a string 'op' field");
            json args = json::object();
            if (entry.contains("args") && !entry.at("args").is_null()) {
                if (!entry.at("args").is_object())
                    fail("batch.argument", "'args' must be an object for operation '" + step.op + "'");
                args = entry.at("args");
            }
            step.result = applyBatchOperation(candidate, step.op, args);
            step.ok = true;
            result.results.push_back(std::move(step));
        } catch (const ProjectError &e) {
            step.ok = false;
            step.code = e.code();
            step.error = e.what();
            result.results.push_back(step);
            result.ok = false;
            result.rolledBack = true;
            result.code = step.code;
            result.error = "Operation #" + std::to_string(index + 1) + " (" + step.op + ") failed: " + step.error;
            return result;
        } catch (const std::exception &e) {
            step.ok = false;
            step.code = "batch.exception";
            step.error = e.what();
            result.results.push_back(step);
            result.ok = false;
            result.rolledBack = true;
            result.code = step.code;
            result.error = "Operation #" + std::to_string(index + 1) + " (" + step.op + ") failed: " + step.error;
            return result;
        }
    }

    if (!dryRun)
        session.execute(std::move(label), [&](Project &target) { target = std::move(candidate); });
    result.ok = true;
    return result;
}

std::string pushProjectUndoCheckpoint(const std::filesystem::path &projectRoot, const std::string &label) {
    std::error_code ec;
    if (!std::filesystem::is_regular_file(projectRoot / "project.ovpro", ec))
        return {};
    std::string resolvedLabel = label;
    if (resolvedLabel.empty()) {
        try {
            const auto loaded = Project::load(projectRoot);
            resolvedLabel = "Before edit of " + loaded.name;
        } catch (...) {
            resolvedLabel = "Before edit";
        }
    }
    const auto savedLabel = createSnapshot(projectRoot, "undo", resolvedLabel);
    if (savedLabel.empty())
        return {};
    const auto redoDir = checkpointsRoot(projectRoot) / "redo";
    std::filesystem::remove_all(redoDir, ec);
    std::filesystem::create_directories(redoDir, ec);
    return savedLabel;
}

ProjectCheckpointResult restorePreviousCheckpoint(const std::filesystem::path &projectRoot) {
    return restoreFromStack(projectRoot, "undo", "redo", "Nothing to undo");
}

ProjectCheckpointResult restoreNextCheckpoint(const std::filesystem::path &projectRoot) {
    return restoreFromStack(projectRoot, "redo", "undo", "Nothing to redo");
}

} // namespace openvlsi
