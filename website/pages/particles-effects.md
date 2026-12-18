# Particles and effects

The **Particles** feature (File > Project features) adds a **Particle emitter** component that throws small camera-facing squares:
smoke, sparks, dust, rain. It works in 3D (metres) and 2D (canvas pixels, +y down).

## Authoring

1. Enable **Particles** in **File > Project features**.
2. Add a **Particle emitter** to an entity. Set the fields below.
3. Press **Play** to see it. The Scene view shows world particles, not canvas ones.

| Setting | Meaning |
|---|---|
| Texture, Start/End colour, Start/End size | Look at birth and death; changes evenly. No texture is plain white |
| Additive | Adds light, for fire and sparks; otherwise alpha blended |
| Maximum | Live particles, 1 to 256 per emitter. A full emitter gives no birth |
| Rate | Births a second, up to 200. 0 leaves only bursts |
| Burst at start | Born at once when the emitter starts |
| Lifetime, Speed, each with +/- | Per-particle random range |
| Spread | Widest angle from up, 0 to 180 degrees |
| Gravity | Pulls down when positive, up when negative |

## Behaviour and limits

- A scene has at most 16 emitters and 512 particles together.
- Particles keep their own place (a moving emitter leaves a trail). No collision. Entity scale does not change them.
- They are not saved and not sent to other players. A disabled emitter has none.
- World particles are fogged and drawn with blended meshes, farthest emitter first. In PCSX2, 512 particles cost about 1.5 ms of EE time
  a frame; console GS cost is not measured. Keep large transparent particles few.

## From a script

```c
if (e->name == P2E_EVENT_DAMAGED) p2e_emit(w, self->entity, 24);   /* emitter with rate 0 */
p2e_emission(w, self->entity, 0);                                 /* stop births */
n = p2e_particle_count(w, self->entity);
```

## Other effects

| Feature | Where |
|---|---|
| Sky panorama | Scene setting **Sky**: an equirectangular image such as 512x256; **Tint**; costs its texture plus about 75 KiB |
| Marks on surfaces | See the gameplay guide, `p2e_place_on_surface` |
| Keyframes | Keyframe **Animation** on an entity; `p2e_play`, `p2e_stop` |

The racing template reports `Particles 96 of 512 in 4 of 16 emitters` in `p2cook budget`.

## Verification

Written from the gameplay guide and a budget run of the racing template. Emitter edits were not rerun in the editor here.

## Next

[Cameras](cameras.html), [Check your PS2 budgets](check-budgets.html).
