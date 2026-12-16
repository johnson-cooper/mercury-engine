#pragma once

#include <cstdint>
#include <vector>

namespace p2e {

// Texture handles follow PAK entry order. The source ID supports editor palettes.
class TextureSlots {
public:
    struct Slot {
        std::uint64_t assetId = 0;
        std::uint64_t hash = 0;
        unsigned handle = 0;
    };
    std::vector<Slot> slots;

    unsigned forEntry(std::uint32_t entry) const
    {
        return entry < slots.size() ? slots[entry].handle : 0;
    }

    unsigned forAsset(std::uint64_t id) const
    {
        for (const Slot& slot : slots)
            if (slot.handle && slot.assetId == id) return slot.handle;
        return 0;
    }
};

} // namespace p2e
