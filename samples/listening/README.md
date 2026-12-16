# Audio listening check

Plays by itself for about 50 seconds and then starts over. A caption names the part that is
playing. Quiet music (a four-note loop) plays throughout; parts 15 and 16 change it for a higher
tune and back. Use headphones or two separated speakers, in stereo.

The host tests and the PCSX2 check compare voice choices and volume registers, not sound. **This
check is the only one that does, and it needs a person.**

## Run it

- **Desktop Play:** open `project.p2proj` in Mercury Engine and press Play.
- **PCSX2:** open the same project and use **Build and Run**.

## What you should hear

| Part | Caption | You should hear |
|---|---|---|
| 1 | beeps in the CENTRE | Three beeps, one a second, equally in both ears |
| 2 | beeps on the LEFT only | Three beeps in the left ear only |
| 3 | beeps on the RIGHT only | Three beeps in the right ear only |
| 4 | QUIET beeps | Three beeps in the centre, clearly quieter than part 1 |
| 5 | beeps move LEFT to RIGHT | Six quick beeps that travel from the left ear to the right, loudest near the middle |
| 6 | beeps fade to SILENCE | Six quick beeps in the centre, each fainter; the sixth is not there |
| 7 | QUIET beeps, music as before | Three quiet beeps; the music is as loud as in part 1 |
| 8 | full beeps, FAINT music | Three beeps as loud as in part 1; the music is barely audible |
| 9 | tone dips, then returns | A two-note tone. After a second it goes quiet **while it plays**, a second later it is loud again, without starting over |
| 10 | tone KEEPS playing | The two-note tone starts, then a low hum joins it. The tone stays to its end |
| 11 | tone is CUT OFF | The same tone starts, and stops after about a second, when the hum comes in |
| 12 | a steady hum LOOPS | One steady hum for three seconds. Halfway it gets much quieter, **without starting again**. It stops at the end of the part |
| 13 | hum moves LEFT to RIGHT | The same hum starts towards the left ear and moves smoothly to the right, loudest near the middle |
| 14 | the hum rises in PITCH | The hum, in the centre, starts an octave low and rises smoothly to an octave high |
| 15 | music FADES to a new tune | A soft hum. After half a second the music fades to silence and the screen fades out; the hum stops when the new screen appears, and a higher four-note tune fades in |
| 16 | and FADES back | The soft hum again, then the same fade back to the first music |

Also listen for: clicks or restarts when a volume changes (there should be none), a tick or gap
each time the looping hum comes round, every 0.4 seconds, in parts 12 to 16 (there should be
none), steps in the music fades (they should be smooth), and a beep that cuts another off (there
should be none in parts 1 to 9).

## Record

Write down who listened, on what (desktop or PCSX2, which audio device), the commit, and anything
that differed. Until then the sound counts as **not heard**. PCSX2 is not a console: how it sounds
on a PS2 is a separate, pending check.

The sounds are synthesised tones, made for this project and released with the samples (CC0).
