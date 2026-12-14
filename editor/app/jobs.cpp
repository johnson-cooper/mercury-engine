#include "jobs.hpp"

namespace p2e {

bool Jobs::add(Job job)
{
    if (queue_.size() >= kQueued) return false;
    queue_.push_back(std::move(job));
    return true;
}

void Jobs::line(std::string text, const Log& log)
{
    if (!text.empty() && text.back() == '\r') text.pop_back();
    // A progress display redraws its line with carriage returns; keep the last.
    if (const std::size_t redraw = text.rfind('\r'); redraw != std::string::npos) text.erase(0, redraw + 1);
    if (text.size() > kLine) text.resize(kLine);
    if (lines_ < kLines) log("  " + text);
    else if (lines_ == kLines) log("  (more output not shown)");
    ++lines_;
}

void Jobs::poll(const Log& log)
{
    if (!running_) {
        if (queue_.empty()) return;
        job_ = std::move(queue_.front());
        queue_.pop_front();
        pending_.clear();
        lines_ = 0;
        std::string error;
        if (!process_.start(job_.args, job_.cwd, true, error)) {
            log(job_.title + ": cannot start " + job_.args.front() + ": " + error);
            if (job_.done) job_.done(false);
            return;
        }
        running_ = true;
        log(job_.title + ": started");
    }
    int code = 0;
    const bool finished = process_.poll(pending_, code);
    for (std::size_t end; (end = pending_.find('\n')) != std::string::npos; pending_.erase(0, end + 1))
        line(pending_.substr(0, end), log);
    if (pending_.size() > kLine) // drop what has been drawn over
        if (const std::size_t redraw = pending_.rfind('\r', pending_.size() - 2); redraw != std::string::npos)
            pending_.erase(0, redraw + 1);
    if (pending_.size() > kLine) { // a very long line
        line(pending_, log);
        pending_.clear();
    }
    if (!finished) return;
    if (!pending_.empty()) line(pending_, log);
    pending_.clear();
    running_ = false;
    log(job_.title + (code == 0 ? ": done" : ": FAILED (exit code " + std::to_string(code) + ")"));
    if (job_.done) job_.done(code == 0);
}

void Jobs::cancel(const Log& log)
{
    if (running_) log(job_.title + ": cancelled");
    shutdown();
}

void Jobs::shutdown()
{
    queue_.clear();
    process_.kill();
    running_ = false;
}

} // namespace p2e
