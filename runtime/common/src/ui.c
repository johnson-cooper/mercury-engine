/* Runtime UI bindings, progress bar sprites, non-destructive panel visibility,
 * and per-tag menu focus restoration. C99, fixed capacity, zero heap. */
#include <math.h>
#include <string.h>
#include "internal.h"

enum {
    UI_NONE = 0,
    UI_INT = 1,
    UI_FLOAT = 2,
    UI_TEXT = 3,
    UI_PROGRESS = 4
};

typedef struct P2eUiBinding {
    uint32_t key; /* 0: unused slot */
    uint8_t type;
    uint8_t decimals;
    uint8_t pad[2];
    int32_t i;
    float f;
    char text[P2E_UI_TEXT_BYTES];
} P2eUiBinding;

typedef struct P2eUiBar {
    uint32_t entity; /* P2E_NONE: unused */
    uint32_t key;
    float base_x;
    float base_scale_x;
    float base_size_x;
    float last_progress;
} P2eUiBar;

typedef struct P2eUiFocusSlot {
    uint32_t tag;    /* 0: unused */
    uint32_t entity; /* last focused entity for this tag */
} P2eUiFocusSlot;

struct P2eUi {
    uint32_t version;
    P2eUiBinding bindings[P2E_UI_BINDINGS];
    P2eUiBar bars[P2E_UI_BARS];
    P2eUiFocusSlot focus[P2E_UI_FOCUS_SLOTS];
};

size_t p2e_ui_memory(void)
{
    return P2E_ROUND_UP(sizeof(struct P2eUi));
}

void p2e_ui_init(P2eWorld *w, uint8_t *arena)
{
    uint32_t i;
    struct P2eUi *ui = (struct P2eUi *)arena;
    memset(ui, 0, sizeof *ui);
    for (i = 0; i < P2E_UI_BARS; i++) ui->bars[i].entity = P2E_NONE;
    for (i = 0; i < P2E_UI_FOCUS_SLOTS; i++) ui->focus[i].entity = P2E_NONE;
    w->ui = ui;
}

static P2eUiBinding *find_binding(struct P2eUi *ui, uint32_t key, int create)
{
    uint32_t i;
    P2eUiBinding *free_slot = NULL;
    if (!ui || !key) return NULL;
    for (i = 0; i < P2E_UI_BINDINGS; i++) {
        if (ui->bindings[i].key == key) return &ui->bindings[i];
        if (!free_slot && ui->bindings[i].key == 0) free_slot = &ui->bindings[i];
    }
    if (!create || !free_slot) return NULL;
    memset(free_slot, 0, sizeof *free_slot);
    free_slot->key = key;
    return free_slot;
}

static const P2eUiBinding *find_binding_const(const struct P2eUi *ui, uint32_t key)
{
    uint32_t i;
    if (!ui || !key) return NULL;
    for (i = 0; i < P2E_UI_BINDINGS; i++)
        if (ui->bindings[i].key == key) return &ui->bindings[i];
    return NULL;
}

static int format_uint(char *out, uint32_t value)
{
    char rev[10];
    int n = 0, i;
    do {
        rev[n++] = (char)('0' + (value % 10u));
        value /= 10u;
    } while (value);
    for (i = 0; i < n; i++) out[i] = rev[n - 1 - i];
    return n;
}

static void format_int(char out[P2E_UI_TEXT_BYTES], int32_t value)
{
    int n = 0;
    uint32_t mag;
    if (value < 0) {
        out[n++] = '-';
        mag = 0u - (uint32_t)value;
    } else {
        mag = (uint32_t)value;
    }
    n += format_uint(out + n, mag);
    out[n] = '\0';
}

static void format_float(char out[P2E_UI_TEXT_BYTES], float value, int decimals)
{
    static const uint32_t scales[5] = {1u, 10u, 100u, 1000u, 10000u};
    int n = 0, neg = 0, i;
    double abs_v, scaled_d;
    uint32_t whole, frac, scale;
    if (decimals < 0) decimals = 0;
    if (decimals > 4) decimals = 4;
    if (value < 0.0f) {
        neg = 1;
        abs_v = -(double)value;
    } else {
        abs_v = (double)value;
    }
    scale = scales[decimals];
    if (abs_v > 200000000.0) abs_v = 200000000.0;
    scaled_d = floor(abs_v * (double)scale + 0.5);
    whole = (uint32_t)(scaled_d / (double)scale);
    frac = (uint32_t)(scaled_d - (double)whole * (double)scale);
    if (neg && (whole > 0u || frac > 0u)) out[n++] = '-';
    n += format_uint(out + n, whole);
    if (decimals > 0) {
        char digits[4];
        out[n++] = '.';
        for (i = decimals - 1; i >= 0; i--) {
            digits[i] = (char)('0' + (frac % 10u));
            frac /= 10u;
        }
        for (i = 0; i < decimals; i++) out[n++] = digits[i];
    }
    out[n] = '\0';
}

static void format_percent(char out[P2E_UI_TEXT_BYTES], float progress)
{
    uint32_t pct = (uint32_t)(progress * 100.0f + 0.5f);
    int n;
    if (pct > 100u) pct = 100u;
    n = format_uint(out, pct);
    out[n++] = '%';
    out[n] = '\0';
}

static float clamp_progress(float value)
{
    if (!isfinite(value) || value <= 0.0f) return 0.0f;
    if (value >= 1.0f) return 1.0f;
    return value;
}

static const P2eSprite *sprite_of(const P2eWorld *w, uint32_t entity)
{
    const P2eSprite *sprites = (const P2eSprite *)p2e_section(w->scene, P2E_SEC_SPRITE);
    uint32_t i;
    for (i = 0; i < p2e_count(w->scene, P2E_SEC_SPRITE); i++)
        if (sprites[i].entity == entity) return &sprites[i];
    return NULL;
}

static void apply_bar_geometry(P2eWorld *w, uint32_t entity, float base_x, float base_scale_x, float base_size_x,
                               float progress)
{
    const float full_w = base_size_x * fabsf(base_scale_x);
    w->entities[entity].scale[0] = base_scale_x * progress;
    w->entities[entity].position[0] = base_x - (1.0f - progress) * 0.5f * full_w;
}

static void sync_bars_for_key(P2eWorld *w, uint32_t key, float progress)
{
    uint32_t i;
    if (!w || !w->ui) return;
    for (i = 0; i < P2E_UI_BARS; i++) {
        P2eUiBar *bar = &w->ui->bars[i];
        if (bar->entity == P2E_NONE || bar->key != key) continue;
        if (bar->last_progress == progress) continue;
        bar->last_progress = progress;
        apply_bar_geometry(w, bar->entity, bar->base_x, bar->base_scale_x, bar->base_size_x, progress);
    }
}

const char *p2e_ui_lookup_text(const P2eWorld *w, uint32_t key)
{
    const P2eUiBinding *b = w ? find_binding_const(w->ui, key) : NULL;
    return b && b->type != UI_NONE ? b->text : "";
}

int p2e_ui_set_int_id(P2eWorld *w, uint32_t key, int32_t value)
{
    P2eUiBinding *b;
    if (!w || !w->ui || !key) return 0;
    b = find_binding(w->ui, key, 1);
    if (!b) return 0;
    if (b->type == UI_INT && b->i == value) return 1;
    b->type = UI_INT;
    b->i = value;
    b->f = (float)value;
    format_int(b->text, value);
    w->ui->version++;
    return 1;
}

int p2e_ui_set_int(P2eWorld *w, const char *key, int32_t value)
{
    if (!key || !*key) return 0;
    return p2e_ui_set_int_id(w, p2e_hash(key), value);
}

int p2e_ui_set_float_id(P2eWorld *w, uint32_t key, float value, int decimals)
{
    P2eUiBinding *b;
    uint8_t dec;
    if (!w || !w->ui || !key || !isfinite(value)) return 0;
    if (decimals < 0) decimals = 0;
    if (decimals > 4) decimals = 4;
    dec = (uint8_t)decimals;
    b = find_binding(w->ui, key, 1);
    if (!b) return 0;
    if (b->type == UI_FLOAT && b->f == value && b->decimals == dec) return 1;
    b->type = UI_FLOAT;
    b->decimals = dec;
    b->f = value;
    b->i = (int32_t)value;
    format_float(b->text, value, decimals);
    w->ui->version++;
    return 1;
}

int p2e_ui_set_float(P2eWorld *w, const char *key, float value, int decimals)
{
    if (!key || !*key) return 0;
    return p2e_ui_set_float_id(w, p2e_hash(key), value, decimals);
}

int p2e_ui_set_text_id(P2eWorld *w, uint32_t key, const char *text)
{
    P2eUiBinding *b;
    char buf[P2E_UI_TEXT_BYTES];
    size_t len;
    if (!w || !w->ui || !key) return 0;
    if (!text) text = "";
    len = strlen(text);
    if (len >= P2E_UI_TEXT_BYTES) {
        len = P2E_UI_TEXT_BYTES - 1u;
        /* Avoid splitting a multi-byte UTF-8 sequence. */
        while (len > 0 && (((unsigned char)text[len]) & 0xC0u) == 0x80u) len--;
    }
    memcpy(buf, text, len);
    buf[len] = '\0';
    b = find_binding(w->ui, key, 1);
    if (!b) return 0;
    if (b->type == UI_TEXT && strcmp(b->text, buf) == 0) return 1;
    b->type = UI_TEXT;
    b->i = 0;
    b->f = 0.0f;
    memcpy(b->text, buf, len + 1u);
    w->ui->version++;
    return 1;
}

int p2e_ui_set_text(P2eWorld *w, const char *key, const char *text)
{
    if (!key || !*key) return 0;
    return p2e_ui_set_text_id(w, p2e_hash(key), text);
}

int p2e_ui_set_progress_id(P2eWorld *w, uint32_t key, float value)
{
    P2eUiBinding *b;
    const float clamped = clamp_progress(value);
    if (!w || !w->ui || !key) return 0;
    b = find_binding(w->ui, key, 1);
    if (!b) return 0;
    if (b->type == UI_PROGRESS && b->f == clamped) return 1;
    b->type = UI_PROGRESS;
    b->f = clamped;
    b->i = (int32_t)(clamped * 100.0f + 0.5f);
    format_percent(b->text, clamped);
    w->ui->version++;
    sync_bars_for_key(w, key, clamped);
    return 1;
}

int p2e_ui_set_progress(P2eWorld *w, const char *key, float value)
{
    if (!key || !*key) return 0;
    return p2e_ui_set_progress_id(w, p2e_hash(key), value);
}

int p2e_ui_get_int(const P2eWorld *w, const char *key, int32_t *out)
{
    const P2eUiBinding *b;
    if (!w || !key || !*key) return 0;
    b = find_binding_const(w->ui, p2e_hash(key));
    if (!b || b->type == UI_NONE) return 0;
    if (out) *out = b->i;
    return 1;
}

float p2e_ui_get_progress(const P2eWorld *w, const char *key)
{
    const P2eUiBinding *b;
    if (!w || !key || !*key) return 0.0f;
    b = find_binding_const(w->ui, p2e_hash(key));
    return (b && b->type == UI_PROGRESS) ? b->f : 0.0f;
}

const char *p2e_ui_get_text_id(const P2eWorld *w, uint32_t key)
{
    return p2e_ui_lookup_text(w, key);
}

const char *p2e_ui_get_text(const P2eWorld *w, const char *key)
{
    if (!w || !key || !*key) return "";
    return p2e_ui_lookup_text(w, p2e_hash(key));
}

int p2e_ui_bind_bar_id(P2eWorld *w, uint32_t entity, uint32_t key)
{
    const P2eEntity *orig;
    const P2eSprite *sp;
    P2eUiBar *slot = NULL;
    const P2eUiBinding *existing;
    uint32_t i;
    if (!w || !w->ui || !key || entity >= p2e_entity_count(w)) return 0;
    sp = sprite_of(w, entity);
    if (!sp) return 0;
    for (i = 0; i < P2E_UI_BARS; i++) {
        if (w->ui->bars[i].entity == entity) {
            slot = &w->ui->bars[i];
            break;
        }
        if (!slot && w->ui->bars[i].entity == P2E_NONE) slot = &w->ui->bars[i];
    }
    if (!slot) return 0;
    if (slot->entity == P2E_NONE) {
        orig = (const P2eEntity *)p2e_section(w->scene, P2E_SEC_ENTITY) + entity;
        slot->entity = entity;
        slot->base_x = orig->position[0];
        slot->base_scale_x = orig->scale[0];
        slot->base_size_x = sp->size[0];
    }
    slot->key = key;
    slot->last_progress = -1.0f;
    existing = find_binding_const(w->ui, key);
    if (existing && existing->type == UI_PROGRESS) {
        slot->last_progress = existing->f;
        apply_bar_geometry(w, entity, slot->base_x, slot->base_scale_x, slot->base_size_x, existing->f);
    }
    return 1;
}

int p2e_ui_bind_bar(P2eWorld *w, uint32_t entity, const char *key)
{
    if (!key || !*key) return 0;
    return p2e_ui_bind_bar_id(w, entity, p2e_hash(key));
}

int p2e_ui_set_bar(P2eWorld *w, uint32_t entity, float progress)
{
    const P2eEntity *orig;
    const P2eSprite *sp;
    const float clamped = clamp_progress(progress);
    if (!w || entity >= p2e_entity_count(w)) return 0;
    sp = sprite_of(w, entity);
    if (!sp) return 0;
    orig = (const P2eEntity *)p2e_section(w->scene, P2E_SEC_ENTITY) + entity;
    apply_bar_geometry(w, entity, orig->position[0], orig->scale[0], sp->size[0], clamped);
    return 1;
}

void p2e_ui_clear(P2eWorld *w)
{
    uint32_t i;
    if (!w || !w->ui) return;
    memset(w->ui, 0, sizeof *w->ui);
    for (i = 0; i < P2E_UI_BARS; i++) w->ui->bars[i].entity = P2E_NONE;
    for (i = 0; i < P2E_UI_FOCUS_SLOTS; i++) w->ui->focus[i].entity = P2E_NONE;
}

/* --- Non-destructive panel visibility ------------------------------------- */

void p2e_set_visible(P2eWorld *w, uint32_t entity, int visible)
{
    if (!w || entity >= p2e_entity_count(w)) return;
    if (visible) w->entities[entity].flags |= P2E_ENTITY_ENABLED;
    else w->entities[entity].flags &= ~P2E_ENTITY_ENABLED;
}

int p2e_visible(const P2eWorld *w, uint32_t entity)
{
    return w ? p2e_enabled(w, entity) : 0;
}

int p2e_ui_set_panel_visible_id(P2eWorld *w, uint32_t panel_tag, int visible)
{
    uint32_t entity = P2E_NONE;
    int updated = 0;
    if (!w || !panel_tag) return 0;
    while ((entity = p2e_find(w, panel_tag, entity)) != P2E_NONE) {
        p2e_set_visible(w, entity, visible);
        updated++;
    }
    return updated;
}

int p2e_ui_set_panel_visible(P2eWorld *w, const char *panel_tag, int visible)
{
    if (!panel_tag || !*panel_tag) return 0;
    return p2e_ui_set_panel_visible_id(w, p2e_hash(panel_tag), visible);
}

int p2e_ui_panel_visible_id(const P2eWorld *w, uint32_t panel_tag)
{
    uint32_t entity = P2E_NONE;
    if (!w || !panel_tag) return 0;
    while ((entity = p2e_find(w, panel_tag, entity)) != P2E_NONE) {
        if (p2e_enabled(w, entity)) return 1;
    }
    return 0;
}

int p2e_ui_panel_visible(const P2eWorld *w, const char *panel_tag)
{
    if (!panel_tag || !*panel_tag) return 0;
    return p2e_ui_panel_visible_id(w, p2e_hash(panel_tag));
}

/* --- Per-tag focus memory ------------------------------------------------- */

static P2eUiFocusSlot *focus_slot(struct P2eUi *ui, uint32_t tag, int create)
{
    uint32_t i;
    P2eUiFocusSlot *free_slot = NULL;
    if (!ui || !tag) return NULL;
    for (i = 0; i < P2E_UI_FOCUS_SLOTS; i++) {
        if (ui->focus[i].tag == tag) return &ui->focus[i];
        if (!free_slot && ui->focus[i].tag == 0) free_slot = &ui->focus[i];
    }
    if (!create || !free_slot) return NULL;
    free_slot->tag = tag;
    free_slot->entity = P2E_NONE;
    return free_slot;
}

static uint32_t ui_menu_update_impl(P2eWorld *w, uint32_t slot, uint32_t tag, const uint8_t highlight[4])
{
    P2eUiFocusSlot *saved;
    uint32_t activated;
    if (!w || !tag) return P2E_NONE;
    saved = focus_slot(w->ui, tag, 1);
    if (saved && saved->entity != P2E_NONE &&
        (!p2e_enabled(w, w->menu_focus) || !p2e_has_tag(w, w->menu_focus, tag)) &&
        p2e_enabled(w, saved->entity) && p2e_has_tag(w, saved->entity, tag)) {
        w->menu_focus = saved->entity;
    }
    activated = p2e_actor_menu_update(w, slot, tag, highlight);
    if (saved && p2e_enabled(w, w->menu_focus) && p2e_has_tag(w, w->menu_focus, tag)) {
        saved->entity = w->menu_focus;
    }
    return activated;
}

uint32_t p2e_ui_menu_update(P2eWorld *w, uint32_t tag, const uint8_t highlight[4])
{
    return ui_menu_update_impl(w, 0u, tag, highlight);
}

uint32_t p2e_ui_actor_menu_update(P2eWorld *w, uint32_t slot, uint32_t tag, const uint8_t highlight[4])
{
    return ui_menu_update_impl(w, slot, tag, highlight);
}
