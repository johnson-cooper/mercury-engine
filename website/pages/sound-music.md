# Add a sound effect and scene music

Sound effects play from scripts and triggers; scene music is a longer track named in the scene. The mixer
shares code between desktop Play and the PS2 SPU2 backend. In this walkthrough you change a jump sound,
set scene music and read the audio budget.

Use a fresh **Platformer (sample)** project. It includes `jump.wav`, `coin.wav`, `hurt.wav`, `goal.wav` and
`theme.wav` under `assets/`.

## 1. Create the project

1. **File > Close project**, name it **Sound Practice**, choose a folder, select the platformer and click **Create**.
2. Terminal equivalent: `p2cook new sound-practice "Sound Practice" platformer`.
3. Run `p2cook budget sound-practice/project.p2proj`. The stock project reports 112 KiB of SPU2 samples of
   1536 KiB, 144 KiB of GS textures and a 252 KiB `GAME.PAK`.

## 2. Change the jump sound

1. Select the **Player** in the Hierarchy.
2. In the Inspector find its jump sound reference. Change it to another short effect, for example `coin.wav`.
3. Press **Play** and jump. The chosen sound plays as the jump starts.
4. Press **Esc**.

## 3. Add your own effect

1. Choose **File > Import asset...** and pick a PCM WAV you have the right to use. Short, mono, low sample rate
   files cost the least SPU2 memory.
2. Select it in **Assets** and check the sound inspector, which shows its size.
3. Assign it to a component that plays one: a Trigger's sound, a Script's `ref`, or the player jump.
4. From C, `p2e_play_sound(w, self->ref)` plays it. `p2e_play_sound_ex(w, ref, volume, pan, priority)` takes
   volume 0 to 1, pan -1 to 1 and priority 0 to 255.

## 4. Set the scene music

1. Click empty space in the Hierarchy to edit scene properties.
2. Find **Music** and choose `theme.wav`. Set **Fade** seconds.
3. Save and play. Change scenes and listen: music restarts only when the next scene names a different track.
   Music fades out over the old scene's Fade and in over the new scene's.
4. A scene with no music (`P2E_NONE`) turns it off.

## 5. Loops

Tick **Loops** on a sound asset to make it repeat. From a script start it with `p2e_loop_sound` and keep the
handle in a game variable or `self->state`:

```c
loop = p2e_loop_sound(w, engine, 0.5f, 0.0f, 100);
p2e_loop_set_pitch(w, loop, 1.5f);   /* 0.5 to 2 times */
p2e_loop_stop(w, loop);
```

At most 8 loops run per scene. A scene change stops them all.

## 6. Voices and limits

| What | Detail |
|---|---|
| SPU2 sample memory | 1536 KiB; the cooker refuses more |
| Effect voices | 16; music uses voice 0 |
| Requests per frame | 8 |
| Allocation | free voice first, then lowest priority, then oldest; music is never taken |
| Volume | effects and music buses via `p2e_set_effects_volume` and `p2e_set_music_volume` |

Keep repeated effects short; put long tracks in the scene music slot.

## 7. Check the budget

1. Open **PS2 Budget > Audio** and read SPU2 samples and free IOP memory.
2. Or run `p2cook budget sound-practice/project.p2proj` after your import.

## 8. Listening sample

The repository has `samples/listening`, a project that plays 16 parts by itself and says what you should hear.
Open `samples/listening/project.p2proj` to compare your sounds with its loops, panning and music fades.

## Common mistakes

| What you see | What to check |
|---|---|
| No sound in Play | Desktop audio output, effects volume, or the sound is not assigned. |
| Music restarts each scene | Scenes use different music entries; share one entry to continue. |
| A voice cuts out | Priority is lower than competing sounds or 16 voices are busy. |
| Budget error | Sounds over 1536 KiB; shorten or resample. |
| Loop never stops | Handle lost; stop it with `p2e_loop_stop` or leave the scene. |

## Verification

**Verified with** `p2cook new`, `budget` and `cook` of the platformer template (the 112 KiB figure is from this
page's run, exit 0) and the `core.audio` CTest in the 10/10 batch. The audio backend page records PCSX2 evidence
that voice choices and registers match the host. **Nobody has listened to the output on a console or verified
audible quality**; the listening sample exists for that. Editor selection steps were not rerun for this page.

## Next

[Import your own assets](import-assets.html) or [the audio guide](audio.html).
