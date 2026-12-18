# Import and preview a skinned model

Use a 3D project and an original glTF or GLB model with a skin and at least one animation clip.

## Steps

1. Import the model. Select it in **MeshRenderer** on an entity and check that its geometry appears.
2. Select that entity and inspect its material and texture information. The Inspector reports texture costs and warnings.
3. Open **Animation clips** on the skinned entity. Preview a clip and scrub it in the Scene view. The pose follows the preview time.
4. Set the clip used by the entity and check it in Play. Use the animation reference if you need to change clips in C.

## Common mistakes

Use a format that includes skinning and animations. OBJ carries static geometry. Previewing an unused clip does not make it play in the game.

## Verification

**Verified with** Mercury Engine 0.4.0: 0.4.0 integration evidence R-083 includes a generated skinning fixture and installed-editor preview and scrub. This documentation pass has yet to rerun that fixture. PS2 runtime coverage is tracked in [development status](development-status.html). Where PS2 checks exist, they were tested in the PCSX2 emulator only; not yet run on a console.

## Next

[Skeletal animation](gameplay.html#skeletal-animation)
