# Add a sound effect and scene music

Open a copy of the platformer project. It includes jump effects and scene music you can reuse.

## Steps

1. Select the **Player** and inspect its jump sound. Change the selection to another short effect.
2. Press **Play** and jump. Listen for your selected sound as the jump starts.
3. Stop and click empty space in the Hierarchy. Inspect the scene's music and fade settings. Select the included theme.
4. Save, Play and change scenes. Listen for the music transition and inspect audio use in **PS2 Budget**.

## Common mistakes

Keep repeated effects short. Put longer background tracks in the scene music slot so the cooker can stream them.

## Verification

**Verified with** Mercury source at `f63a6a9` and the installed editor at `6a2a8be`: cooked the platformer with its short effects and theme WAV; listening check pending. PS2 runtime coverage is tracked in [development status](development-status.html). Where PS2 checks exist, they were tested in the PCSX2 emulator only; not yet run on a console.

## Next

[Audio pipeline and limits](audio.html)
