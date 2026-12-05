/**
 * @file stream_event_delayer.cpp
 * @brief Implementation of StreamEventDelayer.
 */

#include "live_renderer/network/stream_event_delayer.hpp"
#include <algorithm>
#include <chrono>
#include <ctime>
#include <vector>

namespace live_renderer {

namespace {

bool ParseDigits(std::string_view s, int& out_val) {
    if (s.empty()) return false;
    int val = 0;
    for (char c : s) {
        if (c < '0' || c > '9') return false;
        val = val * 10 + (c - '0');
    }
    out_val = val;
    return true;
}

void ExtractHeaderFields(
    std::string_view line,
    int& out_type,
    int64_t& out_time_ms,
    std::string_view& out_arg1) {
    out_type = -1;
    out_time_ms = 0;
    out_arg1 = "";

    size_t p1 = line.find('\t');
    if (p1 == std::string_view::npos) return;
    int t = -1;
    if (!ParseDigits(line.substr(0, p1), t)) return;
    out_type = t;

    size_t start2 = p1 + 1;
    size_t p2 = line.find('\t', start2);
    std::string_view time_sv = (p2 == std::string_view::npos)
        ? line.substr(start2)
        : line.substr(start2, p2 - start2);
    while (!time_sv.empty() &&
           (time_sv.back() == '\r' || time_sv.back() == '\n')) {
        time_sv.remove_suffix(1);
    }
    int64_t ms = 0;
    for (char c : time_sv) {
        if (c < '0' || c > '9') {
            ms = 0;
            break;
        }
        ms = ms * 10 + (c - '0');
    }
    out_time_ms = ms;

    if (p2 != std::string_view::npos) {
        size_t start3 = p2 + 1;
        size_t p3 = line.find('\t', start3);
        out_arg1 = (p3 == std::string_view::npos)
            ? line.substr(start3)
            : line.substr(start3, p3 - start3);
        while (!out_arg1.empty() &&
               (out_arg1.back() == '\r' || out_arg1.back() == '\n')) {
            out_arg1.remove_suffix(1);
        }
    }
}

}  // namespace

StreamEventDelayer::StreamEventDelayer(ProtocolParser& parser)
    : parser_(parser) {}

int64_t StreamEventDelayer::CurrentWallClockMs() {
    auto now = std::chrono::system_clock::now().time_since_epoch();
    return std::chrono::duration_cast<std::chrono::milliseconds>(now).count();
}

bool StreamEventDelayer::ParseGameStartWallTimeMs(
    std::string_view timestamp_str,
    int64_t& out_wall_ms) {
    if (timestamp_str.size() < 14) {
        return false;
    }
    int year = 0, mon = 0, day = 0, hour = 0, min = 0, sec = 0, ms = 0;
    if (!ParseDigits(timestamp_str.substr(0, 4), year) ||
        !ParseDigits(timestamp_str.substr(4, 2), mon) ||
        !ParseDigits(timestamp_str.substr(6, 2), day) ||
        !ParseDigits(timestamp_str.substr(8, 2), hour) ||
        !ParseDigits(timestamp_str.substr(10, 2), min) ||
        !ParseDigits(timestamp_str.substr(12, 2), sec)) {
        return false;
    }
    if (timestamp_str.size() >= 17) {
        if (!ParseDigits(timestamp_str.substr(14, 3), ms)) {
            return false;
        }
    }

    std::tm tm{};
    tm.tm_year = year - 1900;
    tm.tm_mon = mon - 1;
    tm.tm_mday = day;
    tm.tm_hour = hour;
    tm.tm_min = min;
    tm.tm_sec = sec;
    tm.tm_isdst = -1;

    std::time_t tt = std::mktime(&tm);
    if (tt == static_cast<std::time_t>(-1)) {
        return false;
    }
    out_wall_ms = static_cast<int64_t>(tt) * 1000 + ms;
    return true;
}

void StreamEventDelayer::SetEnabled(bool enabled) {
    std::lock_guard<std::mutex> lock(mutex_);
    enabled_ = enabled;
}

void StreamEventDelayer::SetLatencyMs(int64_t latency_ms) {
    std::lock_guard<std::mutex> lock(mutex_);
    latency_ms_ = std::max<int64_t>(0, latency_ms);
}

bool StreamEventDelayer::IsEnabled() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return enabled_;
}

int64_t StreamEventDelayer::GetLatencyMs() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return latency_ms_;
}

size_t StreamEventDelayer::GetQueuedCount() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return queue_.size();
}

void StreamEventDelayer::SubmitLine(
    std::string_view line,
    int64_t now_wall_ms) {
    const int64_t effective_now_ms =
        (now_wall_ms > 0) ? now_wall_ms : CurrentWallClockMs();

    int type = -1;
    int64_t time_ms = 0;
    std::string_view arg1;
    ExtractHeaderFields(line, type, time_ms, arg1);

    std::vector<std::string> immediate_lines;
    {
        std::lock_guard<std::mutex> lock(mutex_);

        if (type == 98) {
            queue_.clear();
            has_game_start_wall_ms_ = false;
            game_start_wall_ms_ = 0;
            immediate_lines.emplace_back(line);
        } else {
            if (type == 2) {
                int64_t parsed_start_ms = 0;
                if (ParseGameStartWallTimeMs(arg1, parsed_start_ms)) {
                    game_start_wall_ms_ = parsed_start_ms;
                    has_game_start_wall_ms_ = true;
                }
            }

            if (!enabled_ || !has_game_start_wall_ms_) {
                while (!queue_.empty()) {
                    immediate_lines.push_back(std::move(queue_.front().line));
                    queue_.pop_front();
                }
                immediate_lines.emplace_back(line);
            } else {
                const int64_t due_wall_ms =
                    game_start_wall_ms_ + time_ms + latency_ms_;
                if (queue_.empty() && due_wall_ms <= effective_now_ms) {
                    immediate_lines.emplace_back(line);
                } else {
                    queue_.push_back({due_wall_ms, std::string(line)});
                }
            }
        }
    }

    for (const auto& l : immediate_lines) {
        parser_.ParseLine(l);
    }
}

size_t StreamEventDelayer::ProcessDueEvents(int64_t now_wall_ms) {
    const int64_t effective_now_ms =
        (now_wall_ms > 0) ? now_wall_ms : CurrentWallClockMs();

    std::vector<std::string> due_lines;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        while (!queue_.empty() &&
               (!enabled_ || queue_.front().due_wall_ms <= effective_now_ms)) {
            due_lines.push_back(std::move(queue_.front().line));
            queue_.pop_front();
        }
    }

    for (const auto& l : due_lines) {
        parser_.ParseLine(l);
    }
    return due_lines.size();
}

}  // namespace live_renderer
