# Import your own assets

Open a template and have a small image, model or PCM WAV that you have permission to use.

## Steps

1. Drag the file into the editor. Confirm it appears in **Assets**.
2. Select a scene object and choose the imported asset in the matching component. Use a texture on a SpriteRenderer, a model in MeshRenderer or a sound in a component that plays one.
3. Play and verify the result, then open **PS2 Budget** and look for any new warnings.
4. Save the project and make sure the imported copy under `assets/` travels with it.

## Common mistakes

When importing glTF with external files, keep its companion files together. A self-contained GLB makes this easier.

## Verification

**Verified with** Mercury Engine 0.4.0: cooked the generated template assets; drag-and-drop verification pending. PS2 runtime coverage is tracked in [development status](development-status.html). Where PS2 checks exist, they were tested in the PCSX2 emulator only; not yet run on a console.

## Next

[Formats and cooking rules](assets.html)
