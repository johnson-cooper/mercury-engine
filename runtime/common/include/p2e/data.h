/* Resident P2DT blob. Tables follow the header in the order shown by P2eData.
 * String offsets are relative to the string table. Node links are local to
 * their dialogue; 0xffff ends it. Operations use indices, never name hashes. */
#ifndef P2E_DATA_H
#define P2E_DATA_H

#include "p2e/format.h"

#define P2E_DATA_MAGIC 0x54443250u
#define P2E_DATA_ITEMS 128u
#define P2E_DATA_QUESTS 32u
#define P2E_DATA_DIALOGUES 64u
#define P2E_DATA_NODES 512u
#define P2E_DATA_LOCAL_NODES 64u
#define P2E_DATA_STAGES 8u
#define P2E_DATA_CHOICES 4u
#define P2E_DATA_OPERATIONS 2u
#define P2E_DATA_STRING 127u
#define P2E_DATA_STRINGS 32768u
#define P2E_DATA_END 65535u

enum { P2E_SLOT_NONE, P2E_SLOT_WEAPON, P2E_SLOT_ARMOR, P2E_SLOT_ACCESSORY };
enum { P2E_ITEM_AT_LEAST = 1, P2E_STAGE_EQUAL, P2E_STAGE_AT_LEAST, P2E_VAR_EQUAL, P2E_VAR_AT_LEAST };
enum { P2E_GIVE_ITEM = 1, P2E_TAKE_ITEM, P2E_SET_STAGE, P2E_SET_VAR, P2E_ADD_VAR };

typedef struct P2eDataHeader {
    uint32_t magic;
    uint16_t items, quests, dialogues, nodes, string_bytes, reserved;
} P2eDataHeader;

typedef struct P2eDataKey {
    uint64_t id;
    uint32_t hash;
    uint16_t reserved[2];
} P2eDataKey;

typedef struct P2eDataItem {
    P2eDataKey key;
    uint16_t title, description;
    uint8_t maximum, slot;
    uint16_t reserved;
} P2eDataItem;

typedef struct P2eDataQuest {
    P2eDataKey key;
    uint16_t title, stages;
    uint16_t journal[P2E_DATA_STAGES];
    uint32_t reserved;
} P2eDataQuest;

typedef struct P2eDataDialogue {
    P2eDataKey key;
    uint16_t first_node, nodes;
    uint32_t reserved;
} P2eDataDialogue;

typedef struct P2eDataOperation {
    int32_t value;
    uint16_t target;
    uint8_t kind, reserved;
} P2eDataOperation;

typedef struct P2eDataChoice {
    P2eDataOperation conditions[P2E_DATA_OPERATIONS], effects[P2E_DATA_OPERATIONS];
    uint16_t text, next;
    uint8_t condition_count, effect_count;
    uint16_t reserved;
} P2eDataChoice;

typedef struct P2eDataNode {
    P2eDataOperation effects[P2E_DATA_OPERATIONS];
    P2eDataChoice choices[P2E_DATA_CHOICES];
    uint16_t speaker, text, next;
    uint8_t effect_count, choice_count;
} P2eDataNode;

typedef struct P2eData {
    const P2eDataHeader *header;
    const P2eDataItem *items;
    const P2eDataQuest *quests;
    const P2eDataDialogue *dialogues;
    const P2eDataNode *nodes;
    const char *strings;
} P2eData;

P2E_STATIC_ASSERT(data_header, sizeof(P2eDataHeader) == 16);
P2E_STATIC_ASSERT(data_key, sizeof(P2eDataKey) == 16);
P2E_STATIC_ASSERT(data_item, sizeof(P2eDataItem) == 24);
P2E_STATIC_ASSERT(data_quest, sizeof(P2eDataQuest) == 40);
P2E_STATIC_ASSERT(data_dialogue, sizeof(P2eDataDialogue) == 24);
P2E_STATIC_ASSERT(data_operation, sizeof(P2eDataOperation) == 8);
P2E_STATIC_ASSERT(data_choice, sizeof(P2eDataChoice) == 40);
P2E_STATIC_ASSERT(data_node, sizeof(P2eDataNode) == 184);

#endif
