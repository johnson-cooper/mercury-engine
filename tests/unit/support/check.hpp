// The whole test harness: CHECK, counted so that a refactor can show none was lost.
// Standard library only, so the headless test can use it too.
#pragma once

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

struct CheckState {
    int failures = 0;
    std::map<std::string, long> runs; // expression -> times evaluated
    // With P2E_CHECK_LOG set, writes "count<TAB>expression" lines there on exit.
    ~CheckState()
    {
        const char* file = std::getenv("P2E_CHECK_LOG");
        if (!file) return;
        if (std::FILE* out = std::fopen(file, "w")) {
            for (const auto& r : runs) std::fprintf(out, "%ld\t%s\n", r.second, r.first.c_str());
            std::fclose(out);
        }
    }
};
inline CheckState checkState;

#define CHECK(x)                                                        \
    do {                                                                \
        checkState.runs[#x]++;                                          \
        if (!(x)) {                                                     \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #x);    \
            checkState.failures++;                                      \
        }                                                               \
    } while (0)

inline int checkResult()
{
    if (checkState.failures) std::printf("%d check(s) failed\n", checkState.failures);
    else std::printf("all checks passed\n");
    return checkState.failures ? 1 : 0;
}

struct alignas(16) Block { unsigned char b[16]; };

inline std::vector<Block> aligned(const std::vector<std::uint8_t>& bytes)
{
    std::vector<Block> out((bytes.size() + 15) / 16);
    if (!bytes.empty()) std::memcpy(out.data(), bytes.data(), bytes.size());
    return out;
}
