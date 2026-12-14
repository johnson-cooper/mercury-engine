#include "telemetry.hpp"

#include <algorithm>
#include <fstream>
#include <stdexcept>

namespace p2e {
namespace {

// Digits from `at`; nothing on anything else or on overflow.
std::optional<std::uint64_t> number(std::string_view text, std::size_t& at)
{
    const std::size_t first = at;
    std::uint64_t v = 0;
    for (; at < text.size() && text[at] >= '0' && text[at] <= '9' && at - first < 19; at++) v = v * 10 + std::uint64_t(text[at] - '0');
    if (at == first) return std::nullopt;
    return v;
}

Fields fields(std::string_view text)
{
    Fields out;
    std::size_t at = 0;
    while (at < text.size() && out.values.size() < 64) {
        const std::size_t end = std::min(text.find(' ', at), text.size());
        const std::string_view token = text.substr(at, end - at);
        at = end + 1;
        const std::size_t equals = token.find('=');
        if (equals == std::string_view::npos || !equals || equals > 32) continue;
        const std::string key(token.substr(0, equals));
        std::size_t p = equals + 1;
        const auto value = number(token, p);
        if (!value) continue;
        if (p == token.size()) {
            out.values[key] = *value;
        } else if (token[p] == '/') {
            p++;
            const auto limit = number(token, p);
            if (limit && p == token.size()) {
                out.values[key] = *value;
                out.values[key + "_limit"] = *limit;
            }
        }
    }
    return out;
}

} // namespace

std::optional<std::uint64_t> Fields::get(std::string_view key) const
{
    const auto it = values.find(key);
    return it == values.end() ? std::nullopt : std::optional(it->second);
}

void Capture::feed(std::string_view line)
{
    const std::size_t start = line.find("P2E ");
    if (start == std::string_view::npos || line.size() > 2048) return;
    line.remove_prefix(start + 4);
    while (!line.empty() && (line.back() == '\r' || line.back() == '\n' || line.back() == ' ')) line.remove_suffix(1);
    const auto rest = [&](std::string_view tag) -> std::optional<std::string_view> {
        if (line.substr(0, tag.size()) != tag) return std::nullopt;
        return line.substr(tag.size());
    };
    if (const auto text = rest("build ")) {
        // A new run: the console restarted or another build booted.
        clear();
        build = *text;
    } else if (const auto perfLine = rest("perf ")) {
        Fields f = fields(*perfLine);
        if (f.get("v") != 1 || !f.get("frame")) return;
        if (perf.size() == kMaxSamples) {
            perf.pop_front();
            dropped++;
        }
        perf.push_back(std::move(f));
    } else if (const auto memoryLine = rest("mem ")) {
        memory = fields(*memoryLine);
    } else if (const auto message = rest("ERROR ")) {
        error = *message;
    }
}

Capture loadCapture(const std::filesystem::path& file)
{
    std::ifstream in(file, std::ios::binary);
    if (!in) throw std::runtime_error("Cannot open " + file.string());
    Capture capture;
    std::string line;
    while (std::getline(in, line)) capture.feed(line);
    return capture;
}

void LogTail::open(std::filesystem::path file, std::filesystem::file_time_type since)
{
    path_ = std::move(file);
    since_ = since;
    offset_ = 0;
    pending_.clear();
}

void LogTail::poll(Capture& capture)
{
    if (path_.empty()) return;
    std::error_code ec;
    const auto written = std::filesystem::last_write_time(path_, ec);
    if (ec || written < since_) return;
    const auto size = std::filesystem::file_size(path_, ec);
    if (ec) return;
    if (size < offset_) { // recreated
        offset_ = 0;
        pending_.clear();
        capture.clear();
    }
    if (size == offset_) return;
    std::ifstream in(path_, std::ios::binary);
    if (!in) return;
    in.seekg(static_cast<std::streamoff>(offset_));
    // Bounded per call, so a large log cannot stall a frame of the editor.
    std::string chunk(static_cast<std::size_t>(std::min<std::uintmax_t>(size - offset_, 256 * 1024)), '\0');
    in.read(chunk.data(), static_cast<std::streamsize>(chunk.size()));
    chunk.resize(static_cast<std::size_t>(in.gcount()));
    offset_ += chunk.size();
    pending_ += chunk;
    std::size_t from = 0;
    for (std::size_t end; (end = pending_.find('\n', from)) != std::string::npos; from = end + 1)
        capture.feed(std::string_view(pending_).substr(from, end - from));
    pending_.erase(0, from);
    if (pending_.size() > 4096) pending_.clear(); // not a line we would read
}

} // namespace p2e
