# Troubleshooting by symptom

Open your project and identify which action failed: opening, cooking, desktop Play, emulator
boot or a network session.

## 1. Match the symptom

| Symptom | What to check |
|---|---|
| Build and Run cannot find PS2Build | Open tool setup and check the resolved executable. |
| PCSX2 starts but cannot open GAME.PAK | Enable HostFs for host boot and check that the intended data package was cooked. |
| The game opens the wrong scene | Set the intended startup scene using the Scene menu. |
| Play fails before the game starts | Read the Console for a compiler or cooker error. |
| Resources disappear in another copy of the project | Carry the project's imported assets with it. |
| The cooker says a scene cannot fit | Open PS2 Budget and follow the blocking warning. |
| A bot cannot reach the player | Inspect cooked collision and use Path probe. |
| A client cannot join | Check the server is listening, the profile supports the seats and the client uses matching data. |
| The editor crashed | Reopen and check for recovery. Read the previous log from the Help menu. |
| The PS2 game shows an exception | Capture the entire screen and retain the matching build. |

## 2. Recreate the smallest case

Try the same action in a fresh copy of the template. If it works, compare the first change that
causes the problem. Record the mode, engine version and error text with the smallest project
that shows the issue.

## Common mistakes

Check the engine version before applying fixes from older releases. Check the [known issues](known-issues.html)
before diagnosing a documented implementation limit.

## Next

[Crash report walkthrough](debug-crash.html) and [release notes](release-notes.html).
