#include "net_playtest.hpp"

#include <charconv>

namespace p2e {

bool NetPlaytest::start(const std::vector<std::string>& server, const std::vector<std::string>& client,
                        const std::filesystem::path& cwd, int count, std::string& error)
{
    if (running() || count < 2 || count > maxClients || client.empty()) {
        error = running() ? "A network playtest is already running." : "Invalid network playtest client count or command.";
        return false;
    }
    clientCommand_ = client;
    directory_ = cwd;
    count_ = count;
    pending_.clear();
    log_.clear();
    stats_.clear();
    if (!server_.start(server, cwd, true, error)) {
        status_ = "Server launch failed.";
        append(error);
        return false;
    }
    waiting_ = true;
    deadline_ = std::chrono::steady_clock::now() + std::chrono::seconds(15);
    status_ = "Waiting for the server to listen...";
    return true;
}

void NetPlaytest::append(std::string_view text)
{
    if (text.size() >= logLimit) {
        log_.assign(text.substr(text.size() - logLimit));
        return;
    }
    if (log_.size() + text.size() > logLimit) log_.erase(0, log_.size() + text.size() - logLimit);
    log_ += text;
}

void NetPlaytest::launchClients(unsigned port)
{
    waiting_ = false;
    clientCommand_.insert(clientCommand_.end(), {"--port", std::to_string(port)});
    for (int i = 0; i < count_; ++i) {
        std::string error;
        if (!clients_[i].start(clientCommand_, directory_, true, error)) {
            append("Client " + std::to_string(i + 1) + " could not start: " + error + "\n");
            stop();
            status_ = "Client launch failed.";
            return;
        }
    }
    status_ = "Running";
}

void NetPlaytest::serverOutput(std::string_view text)
{
    // The child can write partial lines. Only use complete, bounded lines for status.
    for (const char c : text) {
        if (c == '\n') {
            std::string_view line(pending_);
            if (line.starts_with("stats tick ") && line.find(" tick us ") != line.npos) {
                stats_ = std::string(line.substr(0, line.find(" received ")));
            }
            if (waiting_ && running() && line.starts_with("listening on ")) {
                const auto colon = line.find(':');
                const auto space = line.find(' ', colon);
                if (colon != line.npos && space != line.npos) {
                    unsigned port = 0;
                    const char* end = line.data() + space;
                    const auto parsed = std::from_chars(line.data() + colon + 1, end, port);
                    if (parsed.ptr == end && parsed.ec == std::errc{} && port > 0 && port <= 65535) launchClients(port);
                }
            }
            pending_.clear();
        } else if (c != '\r' && pending_.size() < 2048) {
            pending_ += c;
        }
    }
}

void NetPlaytest::poll()
{
    if (!running()) return;
    std::string output;
    int code = 0;
    const bool ended = server_.poll(output, code, logLimit);
    append(output);
    if (waiting_ || !output.empty()) serverOutput(output);
    if (ended) {
        stop();
        status_ = "Server exited (" + std::to_string(code) + ").";
        return;
    }
    if (waiting_ && std::chrono::steady_clock::now() >= deadline_) {
        stop();
        status_ = "Server did not start listening in time.";
        return;
    }
    for (int i = 0; i < count_; ++i) {
        output.clear();
        const bool exited = clients_[i].poll(output, code, logLimit / maxClients);
        if (!output.empty()) {
            append("Client " + std::to_string(i + 1) + ": ");
            append(output);
            append("\n");
        }
        if (exited) append("Client " + std::to_string(i + 1) + " exited (" + std::to_string(code) + ").\n");
    }
}

int NetPlaytest::liveClients() const
{
    int count = 0;
    for (const auto& client : clients_) if (client.running()) ++count;
    return count;
}

void NetPlaytest::stop()
{
    const bool active = running() || waiting_ || liveClients() > 0;
    for (auto& client : clients_) client.kill();
    server_.kill();
    waiting_ = false;
    if (active) status_ = "Stopped";
}

} // namespace p2e
