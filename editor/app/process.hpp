// A child program run without a shell and, on Windows, without a console window
// of its own. Polled: nothing here waits for the program.
#pragma once

#include <filesystem>
#include <limits>
#include <string>
#include <vector>

namespace p2e {

class Process {
public:
    Process() = default;
    Process(const Process&) = delete;
    Process& operator=(const Process&) = delete;
    ~Process() { release(); }

    // `args[0]` is the program, found on PATH when it has no directory. With
    // `capture`, its output and error streams are collected by poll(). Returns
    // false with the reason in `error`.
    bool start(const std::vector<std::string>& args, const std::filesystem::path& cwd, bool capture, std::string& error);
    bool running() const { return handle_ != nullptr; }
    // Appends new output. True once the program has ended, with its exit code;
    // the object is then free to start another.
    bool poll(std::string& output, int& exitCode,
              std::size_t readLimit = std::numeric_limits<std::size_t>::max());
    void kill();    // ends it and, on Windows, what it started
    void release(); // forgets it; the program keeps running

private:
    void* handle_ = nullptr; // HANDLE on Windows, SDL_Process elsewhere
    void* job_ = nullptr;
    void* pipe_ = nullptr;
};

} // namespace p2e
