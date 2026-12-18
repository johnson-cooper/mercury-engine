# Streaming and big levels

A 3D level that does not fit in memory at once can be split into **sectors** loaded near the camera. The **World sectors** feature needs 3D.

## Authoring

1. Enable **World sectors** in **File > Project features**.
2. Put a **Sector** component on an entity and place the content below it. Set the box (half sizes, centred on the entity) and the **unload margin** in metres.
3. Scene rules: at most 16 sectors, none inside another; **Resident sectors** 1 to 4 (default 2) in memory at once; the scene needs a camera and
   no 2D player; the camera and player stay outside every sector.
4. Sectors that hold the start view load with the scene.

## Behaviour

- A sector is wanted while the camera is in its box and until it leaves the box grown by the margin. If more are wanted than slots, the nearest centres win.
- An unloaded sector's entities act disabled; state returns with it. Static collision and navigation always stay. Events to unloaded content are dropped.
- A failed read is tried three times, then the sector stays `FAILED` and is retried after it stops being wanted.
- Keep racing cars out of sectors.

## Scripting

`p2e_sector_state(w, e)`, `p2e_sector_pin(w, e, 1)` to load early, events `P2E_EVENT_SECTOR_LOADED` and `P2E_EVENT_SECTOR_RELEASED`.

```c
if (e->name == P2E_EVENT_SECTOR_LOADED) p2e_play(w, self->ref);
```

## Budget

`p2cook budget` shows `GAME.PAK` and "0 KiB of it streamed" for non-sector projects; sectors move data into the streamed part. Check **PS2 Budget > Memory**.

## Verification

From the gameplay guide's World sectors section. No sectored project was built for this page.

## Next

[Performance and profiling](profiling.html).
