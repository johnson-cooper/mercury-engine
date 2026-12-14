// Editor document operations: hierarchy, undo/redo, save and autosave recovery.
#include <cstdio>
#include <filesystem>

#include "document.hpp"

namespace fs = std::filesystem;

static int failures = 0;
#define CHECK(x)                                                     \
    do {                                                             \
        if (!(x)) {                                                  \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #x); \
            failures++;                                              \
        }                                                            \
    } while (0)

int main()
{
    const fs::path dir = fs::temp_directory_path() / ("p2e-doc-" + p2e::idToString(p2e::newId()));
    p2e::createProject(dir, "Doc");
    p2e::Document d;
    d.open(dir / "project.p2proj");
    CHECK(!d.dirty() && !d.canUndo());

    const p2e::Id parent = d.add(p2e::NewEntity::Cube, 0);
    const p2e::Id child = d.add(p2e::NewEntity::Sprite, parent);
    CHECK(d.dirty() && d.scene.entities.size() == 5);
    CHECK(!d.reparent(parent, child)); // cycle
    CHECK(!d.reparent(parent, parent));

    const p2e::Id copy = d.duplicate(parent);
    CHECK(d.scene.entities.size() == 7 && d.scene.find(copy));
    d.remove(parent);
    CHECK(d.scene.entities.size() == 5 && !d.scene.find(child));
    d.undo();
    CHECK(d.scene.entities.size() == 7 && d.scene.find(child));
    d.redo();
    CHECK(d.scene.entities.size() == 5);

    d.scene.name = "Renamed";
    d.touch();
    d.undo(); // commits the pending edit, then reverts it
    CHECK(d.scene.name == "Main");

    d.redo();
    d.autosave();
    CHECK(d.hasAutosave());
    {
        p2e::Document other; // simulates a restart after a crash
        other.open(dir / "project.p2proj");
        CHECK(other.scene.name == "Main" && other.hasAutosave());
        other.recover();
        CHECK(other.scene.name == "Renamed" && other.dirty() && other.canUndo());
    }
    d.save();
    CHECK(!d.dirty() && !d.hasAutosave());
    d.open(dir / "project.p2proj");
    CHECK(d.scene.name == "Renamed" && d.scene.entities.size() == 5);

    fs::remove_all(dir);
    std::printf(failures ? "%d check(s) failed\n" : "all checks passed\n", failures);
    return failures ? 1 : 0;
}
