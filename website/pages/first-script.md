# Your first script

**Verified with** the installed editor and compiler at `6a2a8be`: compiled the coin snippet,
attached it in a scratch platformer and launched the edited scene in Play. Listening for its
effect and walking through the attachment UI remain to be rerun. The stock PS2 build was tested
in the PCSX2 emulator only; not yet run on a console.

Components cover players, hazards, exits and doors without code. For anything else you write a
small C behaviour. The same file runs in Play and on the console.

Play mode compiles your scripts for you. On Windows the compiler comes with the editor; on
Linux and macOS, **Help > Set up tools** says if anything is missing and offers to install it.

## 1. Write it

In your project folder create `scripts/coin.c`:

```c
#include "p2e/game.h"

static void coin_contact(P2eWorld *w, P2eScript *self, int entered)
{
    if (!entered) return;                       /* only when the player arrives */
    p2e_set_var(w, 0, p2e_var(w, 0) + (int32_t)self->param[0]);
    p2e_play_sound(w, self->ref);               /* the sound chosen in the editor */
    p2e_despawn(w, self->entity);               /* the coin is gone */
}

P2E_REGISTER({.name = "coin", .contact = coin_contact});
```

`P2E_REGISTER` appears **once** in the whole project and lists every behaviour.

## 2. Attach it

1. Select a sprite that should be a coin.
2. **Add component > Trigger**, and set its kind to **Script only**.
3. **Add component > Script**. Type `coin` as the **Behaviour** (or pick it under
   **Registered** after the first Play), set the first number to `1`, and choose a sound as its
   reference.

## 3. Show the score

**Add > Text** and set it to `COINS {v0}`. `{v0}` shows variable 0; there are 256 of them, they
survive scene changes and are included in saves (use `{ui:key}` and `p2e_ui_*` for temporary HUD
or menu display values that do not need saving). The Inspector also lets you opt entities and
script state into saves. Tick **Fixed on screen (HUD)** so
it does not scroll.

## 4. Play

Press **Play**. Compiler errors appear in the **Console**. Change the code, stop, and Play again.

![A scripted game playing](img/lantern-play.png)

## Rules worth knowing

- Keep state in `self->state` (64 bytes per object) or in variables, never in C globals.
- There is no memory allocation: to create things, make disabled copies with a shared tag
  (**Make a pool of 8**) and `p2e_spawn` them.
- A bad array index will crash the game, on your computer and on the console.

The whole interface and the sample game's source: [Gameplay programming](gameplay.html).
