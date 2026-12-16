#ifndef P2E_DIALOGUE_REPLAY_H
#define P2E_DIALOGUE_REPLAY_H
#include <stdio.h>
#include "p2e/game.h"
#include "p2e/save.h"

enum { DIALOGUE_REPLAY_STEPS = 120 };

static P2eInput dialogue_input(unsigned step)
{
    P2eInput input = {0, 0, 0, 0, 0};
    switch (step) {
    case 4: input.buttons = P2E_PAD_SQUARE; break;
    case 65: case 69: case 73: input.buttons = P2E_PAD_CROSS; break;
    case 77: input.buttons = P2E_PAD_TRIANGLE; break;
    case 85: input.buttons = P2E_PAD_CIRCLE; break;
    case 100: input.buttons = P2E_PAD_START; break;
    }
    return input;
}

static int dialogue_result(const P2eWorld *w, char *out, size_t capacity)
{
    const uint32_t item = p2e_hash("lantern");
    const uint32_t held = p2e_item_count(w, item);
    const uint32_t stage = p2e_quest_stage(w, p2e_hash("find_road"));
    uint32_t equipped = 0;
    const int gear = p2e_equipped(w, P2E_SLOT_ACCESSORY, &equipped) && equipped == item;
    const int ends = p2e_var(w, 1), value = p2e_var(w, 0), open = p2e_dialogue_open(w);
    const uint32_t status = p2e_save_status(w);
    (void)snprintf(out, capacity, "held=%u quest=%u equipped=%d ends=%d value=%d open=%d status=%u",
                   (unsigned)held, (unsigned)stage, gear, ends, value, open, (unsigned)status);
    return held == 1 && stage == 255 && gear && ends == 1 && value == 11 && !open && status == P2E_SAVE_OK;
}
#endif
