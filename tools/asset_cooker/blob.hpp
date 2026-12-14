// Building cooked blobs: aligned appends into a byte vector.
#pragma once

#include <cstdint>
#include <cstring>
#include <vector>

#include "p2e/format.h"

namespace p2e {

using Bytes = std::vector<std::uint8_t>;

inline void align(Bytes& b) { b.resize((b.size() + P2E_ALIGN - 1) & ~std::size_t(P2E_ALIGN - 1), 0); }

template <class T> std::uint32_t append(Bytes& b, const T* items, std::size_t count)
{
    align(b);
    const auto offset = static_cast<std::uint32_t>(b.size());
    const auto* p = reinterpret_cast<const std::uint8_t*>(items);
    b.insert(b.end(), p, p + count * sizeof(T));
    return offset;
}

template <class T> void put(Bytes& b, std::size_t at, const T& value) { std::memcpy(b.data() + at, &value, sizeof value); }

} // namespace p2e
