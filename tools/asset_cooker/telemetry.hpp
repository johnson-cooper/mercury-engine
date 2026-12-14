// Reads what the PS2 runtime reports: the emulator's log or a P2EPERF.TXT written
// on a console. The line format is in docs/INTERFACE_CONTRACTS.md.
#pragma once

#include <cstdint>
#include <deque>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>

namespace p2e {

// Numbers of one "key=value" line. `a=b/c` is stored as `a` and `a_limit`.
struct Fields {
    std::map<std::string, std::uint64_t, std::less<>> values;
    std::optional<std::uint64_t> get(std::string_view key) const;
};

struct Capture {
    std::string build, error;
    Fields memory;            // latest "P2E mem"
    std::deque<Fields> perf;  // "P2E perf", oldest first
    std::uint64_t dropped = 0; // lines beyond kMaxSamples

    static constexpr std::size_t kMaxSamples = 600; // ten minutes at 60 FPS

    void feed(std::string_view line); // any line; others are ignored
    void clear() { *this = {}; }
};

// Reads a whole report. Throws std::runtime_error if it cannot be opened.
Capture loadCapture(const std::filesystem::path& file);

// Follows a log that is still being written.
class LogTail {
public:
    // Ignores a file last written before `since`: it is an earlier run's.
    void open(std::filesystem::path file, std::filesystem::file_time_type since);
    void close() { path_.clear(); }
    bool active() const { return !path_.empty(); }
    const std::filesystem::path& path() const { return path_; }
    // Feeds new complete lines to the capture; starts over if the file shrank.
    void poll(Capture& capture);

private:
    std::filesystem::path path_;
    std::filesystem::file_time_type since_{};
    std::uintmax_t offset_ = 0;
    std::string pending_;
};

} // namespace p2e
