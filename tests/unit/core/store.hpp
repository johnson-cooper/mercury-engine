// A save store in memory that can be made to fail.
#pragma once

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "p2e/save.h"

namespace play {

struct Store {
    std::map<std::string, std::vector<std::uint8_t>> files;
    int writeError = 0, readError = 0, keep = -1; // keep: bytes a write really stores
    int writes = 0;

    P2eStorage storage()
    {
        return {this,
                [](void* c, const char* name, void* data, int capacity) {
                    auto* s = static_cast<Store*>(c);
                    if (s->readError) return -s->readError;
                    const auto it = s->files.find(name);
                    if (it == s->files.end()) return 0;
                    const int n = std::min(capacity, static_cast<int>(it->second.size()));
                    std::memcpy(data, it->second.data(), n);
                    return n;
                },
                [](void* c, const char* name, const void* data, int size) {
                    auto* s = static_cast<Store*>(c);
                    if (s->writeError) return -s->writeError;
                    const auto* bytes = static_cast<const std::uint8_t*>(data);
                    s->files[name].assign(bytes, bytes + (s->keep < 0 ? size : std::min(size, s->keep)));
                    s->writes++;
                    return 0;
                }};
    }
};

} // namespace play
