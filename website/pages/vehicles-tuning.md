# Vehicles tuning

The **Vehicles** feature (needs 3D) adds arcade cars, a track with laps, a computer driver and a chase camera.

## Car settings

| Setting | Meaning | Default |
|---|---|---|
| Driver | Pad, Computer or Script; only one pad-driven vehicle | Pad |
| Top speed, Reverse speed | m/s; top 1 to 100 | 30, 8 |
| Acceleration, Braking, Coasting drag | m/s every second | 12, 30, 4 |
| Steering, Left at top speed | degrees a second; share left at top speed | 120, 0.5 |
| Grip, Handbrake grip | sideways-speed decay a second | 8, 1.5 |
| Collision radius | 0.1 to 10 m | 0.9 |
| Ride height | height above ground | 0.5 |
| Skill | computer driver speed scale 0.1 to 1 | 0.8 |

## Tuning loop

1. Open the racing template ([Drive Sunspur Circuit](racing.html)). Select a car and edit one setting at a time.
2. Press **Play** and drive the same lap. Raise **Grip** for a sticky feel; lower it for slides. Raise **Steering** for sharper turns;
   **Left at top speed** controls high-speed steering.
3. Compare **Skill** values on computer cars; the same inputs give the same race on the same build.
4. A scene has at most 8 vehicles. Give a car and its children no colliders: the radius is its collision.

## Track

3 to 128 **Track point** components numbered without gaps, 2 to 32 checkpoints, point 0 is the line. **Laps** 1 to 99 (default 3).
Regenerate the Sunspur circuit from `data/track.txt` with `p2cook racetrack <project.p2proj>`; back up first.
Give a tight corner several points. The computer driver does not avoid obstacles.

## Physics model

One sphere on the ground; ground is within about 53 degrees of level; curbs and ramps to about 0.4 of the radius are driven over. No jumps, suspension or tyre model.

## Script

`p2e_vehicle`, `p2e_vehicle_drive`, `p2e_vehicle_control` (for countdowns), `p2e_vehicle_speed`, `p2e_race_laps`. Events `P2E_EVENT_CHECKPOINT`, `LAP`, `FINISH`.

## Cost

Racing template budget: 1014 KiB loaded data, a 1204 KiB `GAME.PAK`, 110 KiB arena. In PCSX2 eight computer cars cost about 0.4 ms of EE time a frame (emulator figure).

## Verification

From the gameplay guide and a racing budget run. Setting edits were not rerun interactively here.

## Next

[Cameras](cameras.html).
