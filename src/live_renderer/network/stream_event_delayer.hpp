/**
 * @file stream_event_delayer.hpp
 * @brief Delays incoming lflive protocol events by a configured stream latency.
 *
 * When enabled, events are held in a queue until
 * (game_start_wall_time_ms + event_offset_ms + stream_latency_ms) has been
 * reached on the local wall clock.
 */

#ifndef LIVE_RENDERER_NETWORK_STREAM_EVENT_DELAYER_HPP_
#define LIVE_RENDERER_NETWORK_STREAM_EVENT_DELAYER_HPP_

#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <string_view>
#include "live_renderer/network/protocol_parser.hpp"

namespace live_renderer {

/**
 * @brief Thread-safe queue that delays protocol events by stream latency.
 */
class StreamEventDelayer {
 public:
    explicit StreamEventDelayer(ProtocolParser& parser);

    void SetEnabled(bool enabled);
    void SetLatencyMs(int64_t latency_ms);

    bool IsEnabled() const;
    int64_t GetLatencyMs() const;
    size_t GetQueuedCount() const;

    /**
     * @brief Submits a raw protocol line from the TCP stream.
     *
     * @param line Raw tab-delimited protocol line.
     * @param now_wall_ms Current wall-clock ms since epoch (<= 0 uses system_clock).
     */
    void SubmitLine(std::string_view line, int64_t now_wall_ms = 0);

    /**
     * @brief Processes all queued events whose due time <= now_wall_ms.
     *
     * @param now_wall_ms Current wall-clock ms since epoch (<= 0 uses system_clock).
     * @return Number of events processed in this call.
     */
    size_t ProcessDueEvents(int64_t now_wall_ms = 0);

    /**
     * @brief Parses YYYYMMDDHHMMSSmmm (or YYYYMMDDHHMMSS) local time to ms since epoch.
     */
    static bool ParseGameStartWallTimeMs(
        std::string_view timestamp_str,
        int64_t& out_wall_ms);

    /**
     * @brief Returns current wall-clock time in milliseconds since epoch.
     */
    static int64_t CurrentWallClockMs();

 private:
    struct QueuedEvent {
        int64_t due_wall_ms = 0;
        std::string line;
    };

    ProtocolParser& parser_;
    mutable std::mutex mutex_;
    bool enabled_ = false;
    int64_t latency_ms_ = 0;
    bool has_game_start_wall_ms_ = false;
    int64_t game_start_wall_ms_ = 0;
    std::deque<QueuedEvent> queue_;
};

}  // namespace live_renderer

#endif  // LIVE_RENDERER_NETWORK_STREAM_EVENT_DELAYER_HPP_
