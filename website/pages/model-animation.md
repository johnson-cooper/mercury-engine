# Import and preview a skinned model

A skinned model carries a skeleton, vertex weights and animation clips. Mercury cooks it to a compact format
with per-frame sampled poses. In this walkthrough you import a glTF or GLB model, read its cost, preview
clips and play one from a script.

You need a 3D project and an original glTF or GLB model with a skin and at least one animation clip that you
have permission to use. OBJ carries static geometry only.

## 1. Make a 3D project and import

1. Create a project from **3D first-person (sample game)** or an empty 3D project.
2. Choose **File > Import asset...** and select the `.glb` file, or drag it into the **Assets** panel.
3. The model appears in **Assets**. Keep a glTF's companion files in the same folder; a self-contained GLB
   avoids this.
4. Press **Ctrl+S**.

## 2. Put it in the scene

1. In the Hierarchy use **Add** to add an entity, or select an existing one.
2. Add a **MeshRenderer** and choose the imported model in its picker. The geometry appears in Scene.
3. Add a **Skin** component. It lists the model's clips.
4. Move the entity onto the floor with **W**.

## 3. Read the cost

1. Select the entity. The Inspector reports the model's materials, textures and their cooked costs, with
   warnings.
2. Open **PS2 Budget**. The **GS** tab shows each texture's size and format; the **Scenes** tab shows
   triangles in view.
3. Limits: a skin has at most 32 joints, 16 clips and 1200 sampled frames (40 seconds at 30 a second); a scene
   has at most 16 skinned entities and 12288 skinned vertices together. The cook refuses a mesh that exceeds a limit.

## 4. Preview a clip

1. In the Skin component open **Animation clips**.
2. Pick a clip and press preview. Drag the scrub bar in the Scene view; the pose follows time.
3. Set the clip the entity starts with. A clip you only previewed does not play in the game.
4. Optionally add animation events (up to 8 per Skin; names 1 to 31 bytes). The game receives each as an event
   when playback crosses it.
5. For a character that walks, tick **Root motion** so the model stays on its entity and a script reads the
   step with `p2e_skin_root_motion`.

## 5. Play a clip from C

```c
static void actor_update(P2eWorld *w, P2eScript *self, float dt)
{
    (void)dt;
    if (p2e_pressed(w) & P2E_PAD_CROSS)
        p2e_skin_play(w, self->entity, p2e_hash("attack"), 0.1f, 0);
    if (p2e_skin_finished(w, self->entity))
        p2e_skin_play(w, self->entity, p2e_hash("idle"), 0.2f, 1);
}
```

`p2e_skin_play(world, entity, clip, blend_seconds, loop)` blends from the current clip over the given time.
`p2e_skin_set_speed` takes 0 to 16. A name that is not in the model returns 0.

## 6. Test

1. Register the behaviour in `P2E_REGISTER`, set it on the entity as the **Script** behaviour.
2. Press **Play** and Cross. The attack plays then idle returns.

## 7. Attach something to a joint

A scene may attach up to 16 entities to joints. Select the child entity, set its joint attachment, and it
follows the bone. See the gameplay guide section "Holding things: joints".

## Common mistakes

| What you see | What to check |
|---|---|
| Import has no skin | The file is OBJ or lacks a skin; use glTF or GLB. |
| The model is white | Texture files were not kept beside a glTF. |
| Preview works, game does not | The clip was previewed but not set on the Skin or called from C. |
| Cook refuses the mesh | Joint, clip, frame or vertex limits above. |
| The character slides | Root motion setting and the script's use of the step disagree. |

## Verification

**Verified with** the R-083 installed-editor evidence for preview and scrub and the `core.skinning` CTest
(10/10 batch noted in the progress file). The code block above was compiled with the other
[scripting examples](scripting-examples.html). A fresh import and preview was not rerun for this page. Tested
in the PCSX2 emulator only where PS2 checks exist; not yet run on a console.

## Next

[Cameras](cameras.html) or [import your own assets](import-assets.html).
