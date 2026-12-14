// Runs extension programs one after another without blocking the editor.
#pragma once

#include <deque>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

#include "process.hpp"

namespace p2e {

class Jobs {
public:
    using Log = std::function<void(const std::string&)>;
    struct Job {
        std::string title;
        std::vector<std::string> args;
        std::filesystem::path cwd;
        std::function<void(bool succeeded)> done; // may be empty
    };

    // False when the queue is full.
    bool add(Job job);
    void poll(const Log& log); // once per frame
    void cancel(const Log& log);
    void shutdown();
    bool busy() const { return running_ || !queue_.empty(); }
    const std::string& current() const { return job_.title; }

private:
    static constexpr std::size_t kQueued = 64;
    static constexpr std::size_t kLine = 2000, kLines = 2000; // per job, so output cannot flood
    void line(std::string text, const Log& log);

    std::deque<Job> queue_;
    Job job_;
    Process process_;
    std::string pending_;
    std::size_t lines_ = 0;
    bool running_ = false;
};

} // namespace p2e
