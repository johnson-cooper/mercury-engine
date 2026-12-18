# Upgrading a project between versions

## What the engine does

- A project from an older version is upgraded when the editor opens it; the old file is kept as `.bak`.
- The PAK format has a version (14 as of this page's source). Cook and build the runtime with the **same engine version**; PAK files are not migrated.
- A model imported by an older version has no image files in `assets/`: import it again.

## Steps

1. Commit or copy the project folder.
2. Open it in the new editor. Read the **Console** for upgrade notes. Keep the `.bak`.
3. Run `p2cook budget project.p2proj` and `p2cook cook ... GAME.PAK`.
4. Rebuild the ELF with the same version (**F5** or `p2cook export ... --elf`).
5. Play. If a save from the old version loads wrong, see [Test save and load](save-load.html): variable order and scene removal break saves.
6. Check [Release notes](release-notes.html) and [Known issues](known-issues.html).

## Not migrated

Exported PAK files, native extensions built for another version, and your C scripts if the API changed (read the release notes).

## Verification

From Getting Started and the asset pipeline guide. No cross-version upgrade was run for this page.

## Next

[Project, scene and PAK files](project-formats.html).
