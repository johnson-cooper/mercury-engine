# Import your own assets

Images, sounds and models enter a project through the **Assets** panel. The cooker converts them for the PS2.
In this walkthrough you import one of each, assign them, and read what each costs.

You need a small image (PNG or TGA), a PCM WAV and optionally a glTF or GLB model, all of which you have
permission to use. Never commit copyrighted assets to the repository.

## 1. Open a project

1. Create a project from **Platformer (sample)** for 2D or **3D first-person (sample game)** for 3D.
2. Press **Ctrl+S**. Imports are copied under the project's `assets/` folder, next to a `.meta` file that stores
   import settings.

## 2. Import

1. Choose **File > Import asset...** and pick the file, or drag it into the **Assets** panel.
2. It appears in **Assets**. Confirm the copy under `assets/` in your file manager.
3. Right-click an image in **Assets** to choose a texture format. **Use auto format** switches to a lossless
   indexed format when this does not change the picture.

## 3. Use an image

1. Select a scene object with a **SpriteRenderer** (2D) or a mesh with a material (3D).
2. In the Inspector pick your image in the texture picker.
3. Play and check it. Textures should be a power of two where possible.

## 4. Use a sound

1. Assign a WAV to a component that plays a sound (see [sound and music](sound-music.html)).
2. Small mono clips cost the least of the 1536 KiB of SPU2 memory.

## 5. Use a model

1. Assign a glTF or GLB to a **MeshRenderer**. Keep a glTF's companion files together.
2. Select the entity and read the Inspector's texture costs and warnings.
3. For animated models see [Import and preview a skinned model](model-animation.html).

## 6. Check the cost

1. Open **PS2 Budget**. **GS** lists each texture's size and format; **Audio** lists SPU2 use; **Scenes** shows
   triangles and texture switches.
2. Click **Show** on a warning to select the asset. Apply **Use auto format** if offered.
3. From a terminal: `p2cook budget <project>/project.p2proj`. A stock platformer prints `advice:` lines such as
   "tiles.tga (128x128) can be indexed without changing a pixel, saving 56 KiB of GS memory."

## 7. Save and move the project

The imported copy under `assets/` travels with the project. The original on your disk is not referenced.

## Limits

| What | Limit |
|---|---|
| GS texture memory | 1296 KiB beside the frame buffers; the cooker refuses more |
| SPU2 samples | 1536 KiB |
| `GAME.PAK` | 9 MiB |
| Skin | 32 joints, 16 clips, 1200 frames |

## Common mistakes

| What you see | What to check |
|---|---|
| A model is untextured | Keep glTF companion files together or use a GLB. |
| Import refused | Unsupported or corrupt file. OBJ is geometry only. |
| Export refused | A budget error above; read **PS2 Budget > Warnings**. |
| Texture blurry or large | Use a smaller image; pick a format in the context menu. |

## Verification

**Verified with** `p2cook budget` on the platformer and first-person templates (advice lines are from this page's
run, exit 0). The editor import clicks were not rerun for this page. Tested in the PCSX2 emulator only where PS2
checks exist; not yet run on a console.

## Next

[Check your PS2 budgets](check-budgets.html), [UI and fonts](ui-and-fonts.html) or the [assets guide](assets.html).
