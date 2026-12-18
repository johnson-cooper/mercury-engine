# Drive Sunspur Circuit

Create **Racing (sample game)** to get the track, three computer drivers and a lap timer.

## Steps

1. Press **Play**, then Enter. Wait for the countdown.
2. Accelerate and brake with W and S, steer with A and D and use Space for the handbrake. Brake before a tight turn to avoid losing speed against the wall.
3. Finish three laps. The results show the race outcome. Backspace returns to the menu.
4. Stop and select a rival car. Inspect **Vehicle > Skill**, change it, then start another race to compare.

## Common mistakes

The cooker regenerates the objects beneath **Track (generated)** when you rebuild the circuit. Place your scenery elsewhere.

![Sunspur Circuit's start screen in desktop Play](img/racing.png)

## 1. Set up a test you can repeat

1. Choose **File > Close project** if another project is open. In **Projects** enter a name
   and an empty folder, choose **Racing (sample game)**, then click **Create**.
2. Check the Hierarchy for the car entities and **Track (generated)**. The startup scene is
   Sunspur Circuit. Sunspur Online is the separate scene for the hosted version.
3. Press **Play**. The title appears over the track. For a baseline, leave the car and track
   settings at their defaults and note the best lap display before starting.
4. Press **Enter** to start. The countdown ends before the automatic drivers start racing.
   On a pad, Cross or Start can begin a race from the menu.
5. When you see results, note the place, the quickest lap and whether you hit a wall. Use
   **Backspace** (Select on a pad) to return to the menu. A single lap is a useful first
   steering check. Complete all three when comparing results or saving a new best lap.

You can create a second stock copy from a terminal with the cooker available. In the commands
below, the folder name `sunspur-practice` is relative to your current directory.

```text
p2cook new sunspur-practice "Manual Practice" racing
```

Open its `project.p2proj` using **Open project file...**. Use one copy for your edits and keep
the other for comparing the default settings.

## 2. Learn what the controls change

| Action | Desktop | Pad | What to watch |
|---|---|---|---|
| Accelerate | W or Up | Cross | The car gains speed until you release or reach the vehicle's top speed. |
| Brake and reverse | S or Down | Square | Braking slows a forward-moving car before it starts reversing. |
| Steer | A/D or Left/Right | Left stick or D-pad | The chassis and camera follow the track through the turn. |
| Handbrake | Space | Circle | The car can slide more readily while turning. |
| Return to the menu | Backspace | Select | The race view gives way to the title and you can try a fresh start. |

1. Pull away on the starting straight and let the first corner come into view.
2. Release the accelerator and begin braking before you turn. Turn while entering, then
   apply power as you straighten out. Watch the gap to the wall on the outside of the exit.
3. On a later lap, apply the handbrake briefly as you turn. Compare the angle of the car
   with the normal braking run. Use the width of the track to leave room for the slide.
4. If you hit a wall and the controls feel briefly inactive, let the car settle before
   applying power again. A hard wall impact can stall a car for three quarters of a second.
5. Keep following the circuit through the checkpoint sequence. Passing the finish is the
   lap boundary once the car has passed the required checkpoints.

The best lap is the quickest completed lap. A good race result also depends on consistency:
two quick laps and one heavy wall hit can still produce a worse finishing place.

## 3. Tune one opponent

1. Stop Play. Select a computer-controlled car in the Hierarchy and scroll to **Vehicle**.
   Read the **Driver** setting. **Skill** appears on cars whose driver is **Computer**.
2. Record **Skill**, **Top speed (m/s)** and **Steering (deg/s)** before changing anything.
   Those fields change different parts of the same lap: decision and control, straight-line
   speed, and how quickly the car can turn.
3. Reduce **Skill** slightly on the selected car. Save, Play and start the same race again.
   Compare that car's cornering and finishing position with the baseline before you tune the
   other cars. Keep the player car and all rivals' top speeds unchanged for this comparison.
4. Stop and undo the edit if you want to restore stock opponents. To tune the player, select
   the car tagged `car0` and change one value at a time there.
5. If you change the lap count, click empty space in the Hierarchy and find **Laps** in the
   scene Inspector. Change the menu's **Subtitle** text separately so the stated lap count
   matches the rule. Run through the new number of laps and check when results appear.

Changing the car's speed can make it reach a corner earlier without making the corner easier.
Compare the braking point and exit line before concluding that more speed makes a rival harder.

## 4. Regenerate the circuit safely

1. Save your project before touching the track file. Close the project in the editor so an
   open scene cannot later overwrite regenerated objects.
2. Open `data/track.txt` in a text editor and inspect its points. Each non-comment
   record represents an `x z` point on the centre line in metres. The cars start on the
   stretch before the first point and drive from it toward the second.
3. First run the regeneration command on the stock points. The project should reopen with
   a working track, grid and chase camera. This gives you a baseline for detecting a bad edit.

```text
p2cook racetrack sunspur-practice/project.p2proj
```

4. Make a small change in a copy of the project. Keep the layout inside its generation
   rules. A lap is 150 to 1000 metres, turns need a radius of at least 11 metres, and
   separate parts of the circuit need space of roughly 21 metres.
5. Run the regeneration command again. If the input fails a rule, read the first message,
   revise the line and run the command again. A rejected track leaves the scene as it was.
6. Open the project and inspect the first corner and starting grid. Start a race, drive a
   full lap in order and watch for a lap increment. If the lap still feels narrow or a
   computer car keeps hitting the same wall, revisit that turn rather than tuning every car.
7. Add any custom scenery outside **Track (generated)**. Keep manually authored entities
   separate from the generation output so your changes survive the next track build.

When you change the track, the stock script starts a new best-lap record for that circuit.
Run a new full race before treating a blank or changed best-lap display as a save problem.

## 5. Cook the changed race

Save and run the project cooker from the directory above the project. You should get a
budget report and a PAK containing the cooked race assets.

```text
p2cook budget sunspur-practice/project.p2proj
p2cook cook sunspur-practice/project.p2proj sunspur-practice/GAME.PAK
```

Review scene memory, visible triangle work and texture use. Compare like for like between
two runs. A longer track can add pieces of road and wall even if the view from the title
looks almost the same. See [PS2 Budget tools](budgets.html) for interpreting the output.

If you export to PS2 and race in PCSX2, check the timing report separately from the desktop
run. Observe the start countdown and the results transition as well as on-track driving.
The stock script saves a new record at the results or when leaving a race that produced one.

## Troubleshooting the race

| What you see | What to check |
|---|---|
| The car waits on the grid | Let the countdown complete, then check that the Game view has input focus. |
| Steering feels inactive after a wall hit | Allow the stall interval to finish and try braking earlier at that corner. |
| A lap fails to count | Drive through the checkpoints in order and finish in the track's forward direction. |
| Skill is missing in the vehicle Inspector | Inspect whether the selected car is computer-controlled. |
| The baked track appears unchanged after reopening | Check which project's `data/track.txt` you changed and the scene the cooker regenerated. |
| The title says three laps after an edit | Update the Subtitle text as well as the scene's Laps setting. |
| A prop disappears after rebuilding the track | Move authored scenery outside the generated track hierarchy. |
| You want more than one human driver | Use the separate [network playtest workflow](host-game.html). |

## Verification

**Verified with** the installed Mercury build at `6a2a8be`. Created, cooked and
budget-checked the stock circuit, opened it in Play and regenerated the stock centre line
successfully. Complete driving and interactive editor edits remain to be rerun. The PS2
race was tested in the PCSX2 emulator only; not yet run on a console.

## Next

[Edit the track centre line](tutorials.html#change-the-track)
