#include "p2e/game.h"

static void update_keeper(P2eWorld *w, P2eScript *self, float dt)
{
    static const uint8_t focus[4] = {255, 201, 94, 255};
    const uint32_t lantern = p2e_hash("lantern"), quest = p2e_hash("find_road");
    const uint32_t tag = p2e_hash("choice"), buttons = p2e_pressed(w);
    uint32_t entity, count, index = 0;
    (void)dt;
    if (buttons & P2E_PAD_SQUARE) p2e_dialogue_start(w, self->entity, p2e_hash("keeper"));
    count = p2e_dialogue_choices(w);
    for (entity = p2e_find(w, tag, P2E_NONE); entity != P2E_NONE; entity = p2e_find(w, tag, entity)) {
        if (index++ < count) {
            if (!p2e_enabled(w, entity)) p2e_activate(w, entity);
        } else if (p2e_enabled(w, entity)) {
            p2e_despawn(w, entity);
        }
    }
    if (count) {
        const uint32_t selected = p2e_menu_update(w, tag, focus);
        if (selected != P2E_NONE) {
            index = 0;
            for (entity = p2e_find(w, tag, P2E_NONE); entity != selected; entity = p2e_find(w, tag, entity))
                ++index;
            p2e_dialogue_choose(w, index);
        }
    } else if (buttons & P2E_PAD_CROSS) {
        p2e_dialogue_advance(w);
    }
    if (buttons & P2E_PAD_TRIANGLE) {
        p2e_equip(w, lantern);
        p2e_request_save(w, 0);
    }
    if (buttons & P2E_PAD_CIRCLE) {
        p2e_item_take(w, lantern, 255);
        p2e_set_quest_stage(w, quest, 0);
        p2e_set_var(w, 0, 0);
        p2e_load_scene(w, P2E_NONE);
    }
    if (buttons & P2E_PAD_START) p2e_request_load(w, 0);
}

static void keeper_event(P2eWorld *w, P2eScript *self, const P2eEvent *event)
{
    (void)self;
    if (event->name == P2E_EVENT_DIALOGUE_END) p2e_set_var(w, 1, p2e_var(w, 1) + 1);
}

P2E_REGISTER({"keeper", 0, update_keeper, 0, keeper_event, 0});
