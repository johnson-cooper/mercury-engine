#ifndef PS2_CARD_H
#define PS2_CARD_H

#include "p2e/save.h"

// Once at boot. Returns NULL if the ROM card service could not be started.
const P2eStorage *card_init(const P2ePakHeader *header);

#endif
