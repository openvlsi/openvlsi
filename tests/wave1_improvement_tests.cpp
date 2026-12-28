#include "doctest/doctest.h"

#include "openvlsilib/agent_api.hpp"
#include "openvlsilib/core.hpp"
#include "openvlsilib/measure.hpp"
#include "openvlsilib/operations.hpp"

#include <filesystem>
#include <set>

namespace {

openvlsi::Project makeResistorPairProject(openvlsi::ObjectId &cellId, openvlsi::ObjectId &r1, openvlsi::ObjectId &r2) {
    openvlsi::Project project;
    project.identity = "ops";
    project.name = "ops";
    cellId = openvlsi::createSchematicCell(project, "top");
    r1 = openvlsi::addSchematicComponent(project, cellId, {"resistor", "", "R1", 0, 0, {}, openvlsi::Orientation::r0})
             .instance;
    r2 = openvlsi::addSchematicComponent(project, cellId, {"resistor", "", "R2", 40, 0, {}, openvlsi::Orientation::r0})
             .instance;
    return project;
}

std::vector<openvlsi::ObjectId> pinsOf(const openvlsi::SchematicCell &cell, openvlsi::ObjectId instId) {
    const auto &inst = cell.instances.at(instId);
    std::vector<openvlsi::ObjectId> out;
    for (const auto &pin : cell.symbols.at(inst.symbol).pins)
        out.push_back(pin.id);
    return out;
}

} // namespace

TEST_CASE("addNet rejects cross-net pin conflicts and supports merge") {
    openvlsi::ObjectId cell = 0, r1 = 0, r2 = 0;
    auto project = makeResistorPairProject(cell, r1, r2);
    auto &c = project.schematicCells.at(cell);
    const auto p1 = pinsOf(c, r1);
    const auto p2 = pinsOf(c, r2);

    const auto n1 = openvlsi::addNet(project, cell, "net_a", {p1[0], p1[0], p2[0]});
    CHECK(c.nets.at(n1).pins.size() == 2);

    try {
        openvlsi::addNet(project, cell, "net_b", {p2[0], p2[1]});
        CHECK(false);
    } catch (const openvlsi::ProjectError &e) {
        CHECK(e.code() == "schematic.net.pin_conflict");
    }

    // merge=true merges both nets into one.
    const auto merged = openvlsi::addNet(project, cell, "merged", {p2[0], p1[1]}, 0, 0, true);
    CHECK(merged == n1);
    CHECK(c.nets.size() == 1);
    CHECK(c.nets.at(merged).pins.size() == 3);
    CHECK(!(openvlsi::hasErrors(project.validate())));

    openvlsi::removeSchematicNet(project, cell, merged);
    CHECK(c.nets.empty());
}

TEST_CASE("schematic instance update, removal and orientation are clean and undoable") {
    openvlsi::ObjectId cell = 0, r1 = 0, r2 = 0;
    auto project = makeResistorPairProject(cell, r1, r2);
    openvlsi::ProjectSession session(project);

    session.execute("rotate", [&](openvlsi::Project &p) {
        openvlsi::updateSchematicInstances(p, cell, {{r1, 120, 80, openvlsi::Orientation::r90}});
    });
    CHECK(session.dirty());
    CHECK(session.canUndo());
    const auto &inst = session.project().schematicCells.at(cell).instances.at(r1);
    CHECK(inst.x == 120);
    CHECK(inst.y == 80);
    CHECK(inst.orientation == openvlsi::Orientation::r90);

    REQUIRE(session.undo());
    CHECK(!(session.dirty()));
    CHECK(session.canRedo());
    CHECK(session.project().schematicCells.at(cell).instances.at(r1).orientation == openvlsi::Orientation::r0);

    REQUIRE(session.redo());
    CHECK(session.project().schematicCells.at(cell).instances.at(r1).x == 120);

    const auto &c = session.project().schematicCells.at(cell);
    const auto p1 = pinsOf(c, r1);
    openvlsi::addNet(session.project(), cell, "link", {p1[0], p1[1]});
    // Direct addNet bypassed execute so manually wrap removal in session.execute:
    session.execute("remove instances",
                    [&](openvlsi::Project &p) { openvlsi::removeSchematicInstances(p, cell, {r1}); });
    CHECK(session.project().schematicCells.at(cell).instances.size() == 1);
    CHECK(session.project().schematicCells.at(cell).nets.empty());
    CHECK(!(openvlsi::hasErrors(session.project().validate())));
}

TEST_CASE("warnings never block project save, load, or session execute") {
    const auto root = std::filesystem::temp_directory_path() / "openvlsi-warning-nonfatal-test";
    std::filesystem::remove_all(root);
    openvlsi::ObjectId cell = 0, r1 = 0, r2 = 0;
    auto project = makeResistorPairProject(cell, r1, r2);
    const auto layout = openvlsi::createLayoutFromSchematic(project, cell);
    openvlsi::ObjectId d1 = 0, d2 = 0;
    for (const auto &entry : project.layoutCells.at(layout).plannedDevices) {
        if (d1 == 0)
            d1 = entry.first;
        else
            d2 = entry.first;
    }
    REQUIRE(d1 != 0 && d2 != 0);
    // Bind both layout devices to the same schematic instance r1 -> duplicate link warning.
    openvlsi::ProjectSession session(project);
    session.execute("bind duplicates", [&](openvlsi::Project &p) {
        openvlsi::bindLayoutDevice(p, layout, d1, cell, r1);
        openvlsi::bindLayoutDevice(p, layout, d2, cell, r1);
    });
    CHECK(openvlsi::hasErrors(session.project().validate()) == false);
    CHECK(!session.project().validate().empty());
    session.save(root);

    // Now load from disk (has warning on disk -> must still load!) and execute a second mutation.
    auto loaded = openvlsi::Project::load(root);
    openvlsi::ProjectSession session2{loaded};
    session2.execute("metadata", [](openvlsi::Project &p) { p.name = "still_saveable"; });
    session2.save(root);
    CHECK(openvlsi::Project::load(root).name == "still_saveable");
    // Undo and redo work despite warnings present.
    CHECK(session2.undo());
    session2.save(root);
    CHECK(session2.redo());
    session2.save(root);
    std::filesystem::remove_all(root);
}
