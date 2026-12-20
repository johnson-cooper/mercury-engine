/* Runtime UI bindings, progress bar sprites, non-destructive panel visibility,
 * and per-tag menu focus restoration. C99, fixed capacity, zero heap.
 *
 * Uses a fixed-capacity power-of-two open-addressing hash index table (<= 50%
 * load factor) with backward-shift deletion (zero tombstones) and an O(1) free
 * slot stack so lookups, updates, removals, and slot reuse remain O(1) even
 * when all P2E_UI_BINDINGS slots are active on PlayStation 2 EE hardware. */
#include <math.h>
#include <string.h>
#include "internal.h"

#if P2E_UI_BINDINGS <= 64u
#define UI_HASH_SIZE 128u
#elif P2E_UI_BINDINGS <= 128u
#define UI_HASH_SIZE 256u
#elif P2E_UI_BINDINGS <= 256u
#define UI_HASH_SIZE 512u
#elif P2E_UI_BINDINGS <= 512u
#define UI_HASH_SIZE 1024u
#else
#define UI_HASH_SIZE 2048u
#endif

#define UI_HASH_MASK (UI_HASH_SIZE - 1u)
#define UI_SLOT_EMPTY 0xFFFFu

/* Compile-time sanity checks for custom P2E_UI_BINDINGS overrides. */
typedef char p2e_ui_hash_pow2_ok[((UI_HASH_SIZE & UI_HASH_MASK) == 0u) ? 1 : -1];
typedef char p2e_ui_hash_load_ok[(UI_HASH_SIZE >= 2u * P2E_UI_BINDINGS) ? 1 : -1];
typedef char p2e_ui_bindings_cap_ok[(P2E_UI_BINDINGS > 0u && P2E_UI_BINDINGS < UI_SLOT_EMPTY) ? 1 : -1];

enum {
    UI_NONE = 0,
    UI_INT = 1,
    UI_FLOAT = 2,
    UI_TEXT = 3,
    UI_PROGRESS = 4
};

typedef struct P2eUiBinding {
    uint32_t key;   /* 0: unused slot */
    uint32_t group; /* 0: ungrouped, or p2e_hash(group) */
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
    uint32_t active_group;
    uint16_t binding_count;
    uint16_t alloc_hwm;
    uint16_t free_count;
    uint16_t bar_count;
    uint16_t focus_count;
    uint16_t pad;
    uint16_t hash_table[UI_HASH_SIZE];
    uint16_t free_stack[P2E_UI_BINDINGS];
    P2eUiBinding bindings[P2E_UI_BINDINGS];
    P2eUiBar bars[P2E_UI_BARS];
    P2eUiFocusSlot focus[P2E_UI_FOCUS_SLOTS];
};

static uint32_t hash_bucket(uint32_t key)
{
    uint32_t h = key;
    h ^= h >> 16;
    h *= 0x7feb352du;
    h ^= h >> 15;
    return h & UI_HASH_MASK;
}

/* Computes p2e_hash(s) and, in the same single pass, the hash of any non-empty
 * prefix before the first '.' character (for automatic dot-prefix grouping). */
static uint32_t hash_key_and_prefix(const char *s, uint32_t *prefix_group)
{
    uint32_t h = 2166136261u;
    uint32_t grp = 0u;
    int saw_dot = 0;
    const char *start = s;
    for (; *s; s++) {
        if (!saw_dot && *s == '.') {
            if (s > start) grp = h ? h : 1u;
            saw_dot = 1;
        }
        h ^= (uint8_t)*s;
        h *= 16777619u;
    }
    if (prefix_group) *prefix_group = grp;
    return h ? h : 1u;
}

static void ui_reset(struct P2eUi *ui)
{
    uint32_t i;
    ui->version = 0u;
    ui->active_group = 0u;
    ui->binding_count = 0u;
    ui->alloc_hwm = 0u;
    ui->free_count = 0u;
    ui->bar_count = 0u;
    ui->focus_count = 0u;
    ui->pad = 0u;
    memset(ui->hash_table, 0xFF, sizeof ui->hash_table);
    for (i = 0; i < P2E_UI_BARS; i++) {
        ui->bars[i].entity = P2E_NONE;
        ui->bars[i].key = 0u;
    }
    for (i = 0; i < P2E_UI_FOCUS_SLOTS; i++) {
        ui->focus[i].tag = 0u;
        ui->focus[i].entity = P2E_NONE;
    }
}

size_t p2e_ui_memory(void)
{
    return P2E_ROUND_UP(sizeof(struct P2eUi));
}

void p2e_ui_init(P2eWorld *w, uint8_t *arena)
{
    struct P2eUi *ui = (struct P2eUi *)arena;
    memset(ui, 0, sizeof *ui);
    ui_reset(ui);
    w->ui = ui;
}

/* Finds an existing binding in O(1) expected time, or allocates one when
 * `create` is nonzero. `group_hint` is assigned only on fresh creation when
 * `ui->active_group` is 0; otherwise `ui->active_group` wins. */
static P2eUiBinding *find_binding(struct P2eUi *ui, uint32_t key, int create, uint32_t group_hint)
{
    uint32_t pos;
    uint16_t slot;
    P2eUiBinding *b;
    if (!ui || !key) return NULL;
    pos = hash_bucket(key);
    for (;;) {
        slot = ui->hash_table[pos];
        if (slot == UI_SLOT_EMPTY) break;
        if (ui->bindings[slot].key == key) return &ui->bindings[slot];
        pos = (pos + 1u) & UI_HASH_MASK;
    }
    if (!create) return NULL;
    if (ui->free_count > 0u) {
        slot = ui->free_stack[--ui->free_count];
    } else if (ui->alloc_hwm < P2E_UI_BINDINGS) {
        slot = ui->alloc_hwm++;
    } else {
        return NULL;
    }
    b = &ui->bindings[slot];
    memset(b, 0, sizeof *b);
    b->key = key;
    b->group = ui->active_group ? ui->active_group : group_hint;
    ui->hash_table[pos] = slot;
    ui->binding_count++;
    return b;
}

static const P2eUiBinding *find_binding_const(const struct P2eUi *ui, uint32_t key)
{
    uint32_t pos;
    if (!ui || !key || ui->binding_count == 0u) return NULL;
    pos = hash_bucket(key);
    for (;;) {
        const uint16_t slot = ui->hash_table[pos];
        if (slot == UI_SLOT_EMPTY) return NULL;
        if (ui->bindings[slot].key == key) return &ui->bindings[slot];
        pos = (pos + 1u) & UI_HASH_MASK;
    }
}

static int remove_binding_id(P2eWorld *w, uint32_t key)
{
    struct P2eUi *ui;
    uint32_t pos, hole, cur, i;
    uint16_t slot = UI_SLOT_EMPTY;
    if (!w || !w->ui || !key) return 0;
    ui = w->ui;
    if (ui->binding_count == 0u) return 0;
    pos = hash_bucket(key);
    for (;;) {
        const uint16_t s = ui->hash_table[pos];
        if (s == UI_SLOT_EMPTY) return 0;
        if (ui->bindings[s].key == key) {
            slot = s;
            break;
        }
        pos = (pos + 1u) & UI_HASH_MASK;
    }
    /* Backward-shift deletion keeps probe chains intact with zero tombstones. */
    hole = pos;
    cur = (pos + 1u) & UI_HASH_MASK;
    ui->hash_table[hole] = UI_SLOT_EMPTY;
    while (ui->hash_table[cur] != UI_SLOT_EMPTY) {
        const uint16_t s = ui->hash_table[cur];
        const uint32_t home = hash_bucket(ui->bindings[s].key);
        if (((hole - home) & UI_HASH_MASK) < ((cur - home) & UI_HASH_MASK)) {
            ui->hash_table[hole] = s;
            ui->hash_table[cur] = UI_SLOT_EMPTY;
            hole = cur;
        }
        cur = (cur + 1u) & UI_HASH_MASK;
    }
    ui->bindings[slot].key = 0u;
    ui->bindings[slot].group = 0u;
    ui->bindings[slot].type = UI_NONE;
    ui->bindings[slot].text[0] = '\0';
    ui->free_stack[ui->free_count++] = slot;
    ui->binding_count--;
    if (ui->binding_count == 0u) {
        ui->alloc_hwm = 0u;
        ui->free_count = 0u;
    }
    ui->version++;
    /* Reset cached progress on any bar linked to this key so re-adding it re-syncs. */
    for (i = 0u; i < ui->bar_count; i++) {
        if (ui->bars[i].key == key) ui->bars[i].last_progress = -1.0f;
    }
    return 1;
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
    uint32_t i, entity_count;
    if (!w || !w->ui || w->ui->bar_count == 0u) return;
    entity_count = p2e_entity_count(w);
    for (i = 0u; i < w->ui->bar_count; i++) {
        P2eUiBar *bar = &w->ui->bars[i];
        if (bar->entity >= entity_count || bar->key != key) continue;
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

static int ui_set_int_impl(P2eWorld *w, uint32_t key, uint32_t group_hint, int32_t value)
{
    P2eUiBinding *b;
    if (!w || !w->ui || !key) return 0;
    b = find_binding(w->ui, key, 1, group_hint);
    if (!b) return 0;
    if (b->type == UI_INT && b->i == value) return 1;
    b->type = UI_INT;
    b->i = value;
    b->f = (float)value;
    format_int(b->text, value);
    w->ui->version++;
    return 1;
}

int p2e_ui_set_int_id(P2eWorld *w, uint32_t key, int32_t value)
{
    return ui_set_int_impl(w, key, 0u, value);
}

int p2e_ui_set_int(P2eWorld *w, const char *key, int32_t value)
{
    uint32_t group_hint = 0u, id;
    if (!key || !*key) return 0;
    id = hash_key_and_prefix(key, &group_hint);
    return ui_set_int_impl(w, id, group_hint, value);
}

static int ui_set_float_impl(P2eWorld *w, uint32_t key, uint32_t group_hint, float value, int decimals)
{
    P2eUiBinding *b;
    uint8_t dec;
    if (!w || !w->ui || !key || !isfinite(value)) return 0;
    if (decimals < 0) decimals = 0;
    if (decimals > 4) decimals = 4;
    dec = (uint8_t)decimals;
    b = find_binding(w->ui, key, 1, group_hint);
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

int p2e_ui_set_float_id(P2eWorld *w, uint32_t key, float value, int decimals)
{
    return ui_set_float_impl(w, key, 0u, value, decimals);
}

int p2e_ui_set_float(P2eWorld *w, const char *key, float value, int decimals)
{
    uint32_t group_hint = 0u, id;
    if (!key || !*key) return 0;
    id = hash_key_and_prefix(key, &group_hint);
    return ui_set_float_impl(w, id, group_hint, value, decimals);
}

static int ui_set_text_impl(P2eWorld *w, uint32_t key, uint32_t group_hint, const char *text)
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
    b = find_binding(w->ui, key, 1, group_hint);
    if (!b) return 0;
    if (b->type == UI_TEXT && strcmp(b->text, buf) == 0) return 1;
    b->type = UI_TEXT;
    b->i = 0;
    b->f = 0.0f;
    memcpy(b->text, buf, len + 1u);
    w->ui->version++;
    return 1;
}

int p2e_ui_set_text_id(P2eWorld *w, uint32_t key, const char *text)
{
    return ui_set_text_impl(w, key, 0u, text);
}

int p2e_ui_set_text(P2eWorld *w, const char *key, const char *text)
{
    uint32_t group_hint = 0u, id;
    if (!key || !*key) return 0;
    id = hash_key_and_prefix(key, &group_hint);
    return ui_set_text_impl(w, id, group_hint, text);
}

static int ui_set_progress_impl(P2eWorld *w, uint32_t key, uint32_t group_hint, float value)
{
    P2eUiBinding *b;
    const float clamped = clamp_progress(value);
    if (!w || !w->ui || !key) return 0;
    b = find_binding(w->ui, key, 1, group_hint);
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

int p2e_ui_set_progress_id(P2eWorld *w, uint32_t key, float value)
{
    return ui_set_progress_impl(w, key, 0u, value);
}

int p2e_ui_set_progress(P2eWorld *w, const char *key, float value)
{
    uint32_t group_hint = 0u, id;
    if (!key || !*key) return 0;
    id = hash_key_and_prefix(key, &group_hint);
    return ui_set_progress_impl(w, id, group_hint, value);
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

int p2e_ui_has_binding_id(const P2eWorld *w, uint32_t key)
{
    const P2eUiBinding *b = w ? find_binding_const(w->ui, key) : NULL;
    return b && b->type != UI_NONE ? 1 : 0;
}

int p2e_ui_has_binding(const P2eWorld *w, const char *key)
{
    if (!w || !key || !*key) return 0;
    return p2e_ui_has_binding_id(w, p2e_hash(key));
}

uint32_t p2e_ui_binding_count(const P2eWorld *w)
{
    return (w && w->ui) ? (uint32_t)w->ui->binding_count : 0u;
}

int p2e_ui_remove_binding_id(P2eWorld *w, uint32_t key)
{
    return remove_binding_id(w, key);
}

int p2e_ui_remove_binding(P2eWorld *w, const char *key)
{
    if (!key || !*key) return 0;
    return remove_binding_id(w, p2e_hash(key));
}

void p2e_ui_set_group_id(P2eWorld *w, uint32_t group)
{
    if (w && w->ui) w->ui->active_group = group;
}

void p2e_ui_set_group(P2eWorld *w, const char *group)
{
    if (!w || !w->ui) return;
    w->ui->active_group = (group && *group) ? p2e_hash(group) : 0u;
}

int p2e_ui_clear_group_id(P2eWorld *w, uint32_t group)
{
    uint32_t i, limit;
    int removed = 0;
    if (!w || !w->ui || !group || w->ui->binding_count == 0u) return 0;
    limit = w->ui->alloc_hwm;
    for (i = 0u; i < limit && w->ui->binding_count > 0u; i++) {
        if (w->ui->bindings[i].key != 0u && w->ui->bindings[i].group == group) {
            if (remove_binding_id(w, w->ui->bindings[i].key)) removed++;
        }
    }
    return removed;
}

int p2e_ui_clear_group(P2eWorld *w, const char *group)
{
    if (!group || !*group) return 0;
    return p2e_ui_clear_group_id(w, p2e_hash(group));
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
    for (i = 0u; i < w->ui->bar_count; i++) {
        if (w->ui->bars[i].entity == entity) {
            slot = &w->ui->bars[i];
            break;
        }
    }
    if (!slot) {
        if (w->ui->bar_count >= P2E_UI_BARS) return 0;
        slot = &w->ui->bars[w->ui->bar_count++];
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

int p2e_ui_unbind_bar(P2eWorld *w, uint32_t entity)
{
    uint32_t i;
    if (!w || !w->ui || entity == P2E_NONE) return 0;
    for (i = 0u; i < w->ui->bar_count; i++) {
        if (w->ui->bars[i].entity == entity) {
            const uint32_t last = (uint32_t)w->ui->bar_count - 1u;
            if (i != last) w->ui->bars[i] = w->ui->bars[last];
            w->ui->bars[last].entity = P2E_NONE;
            w->ui->bars[last].key = 0u;
            w->ui->bar_count--;
            return 1;
        }
    }
    return 0;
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

void p2e_ui_clear_focus(P2eWorld *w, uint32_t tag)
{
    uint32_t i;
    if (!w || !w->ui) return;
    if (tag == 0u) {
        for (i = 0u; i < w->ui->focus_count; i++) {
            w->ui->focus[i].tag = 0u;
            w->ui->focus[i].entity = P2E_NONE;
        }
        w->ui->focus_count = 0u;
        return;
    }
    for (i = 0u; i < w->ui->focus_count; i++) {
        if (w->ui->focus[i].tag == tag) {
            const uint32_t last = (uint32_t)w->ui->focus_count - 1u;
            if (i != last) w->ui->focus[i] = w->ui->focus[last];
            w->ui->focus[last].tag = 0u;
            w->ui->focus[last].entity = P2E_NONE;
            w->ui->focus_count--;
            return;
        }
    }
}

void p2e_ui_clear(P2eWorld *w)
{
    if (!w || !w->ui) return;
    ui_reset(w->ui);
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
    if (!ui || !tag) return NULL;
    for (i = 0u; i < ui->focus_count; i++) {
        if (ui->focus[i].tag == tag) return &ui->focus[i];
    }
    if (!create || ui->focus_count >= P2E_UI_FOCUS_SLOTS) return NULL;
    i = ui->focus_count++;
    ui->focus[i].tag = tag;
    ui->focus[i].entity = P2E_NONE;
    return &ui->focus[i];
}

static uint32_t ui_menu_update_impl(P2eWorld *w, uint32_t slot, uint32_t tag, const uint8_t highlight[4])
{
    P2eUiFocusSlot *saved;
    uint32_t activated, count;
    if (!w || !tag) return P2E_NONE;
    count = p2e_entity_count(w);
    saved = focus_slot(w->ui, tag, 1);
    if (saved && saved->entity != P2E_NONE) {
        if (saved->entity >= count || !p2e_has_tag(w, saved->entity, tag)) {
            saved->entity = P2E_NONE;
        } else if ((!p2e_enabled(w, w->menu_focus) || !p2e_has_tag(w, w->menu_focus, tag)) &&
                   p2e_enabled(w, saved->entity)) {
            w->menu_focus = saved->entity;
        }
    }
    activated = p2e_actor_menu_update(w, slot, tag, highlight);
    if (saved && w->menu_focus < count && p2e_enabled(w, w->menu_focus) && p2e_has_tag(w, w->menu_focus, tag)) {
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
