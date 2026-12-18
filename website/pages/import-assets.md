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

**Verified with** the installed editor at `6a2a8be`: imported a TGA through the editor's
command-line import entry point, checked the copied file and launched Play. Drag-and-drop and
the model and WAV variants remain to be rerun. PS2 runtime coverage is tracked in
[development status](development-status.html).

## Next

[Formats and cooking rules](assets.html)
