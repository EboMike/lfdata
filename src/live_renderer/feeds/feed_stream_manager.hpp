/**
 * @file feed_stream_manager.hpp
 * @brief Shared manager for persistent, auto-reconnecting live video feeds.
 *
 * Maintains a single IFeedReader per configured FeedConfig so that feeds stay
 * connected in the background regardless of whether the Feed Manager window is
 * open, and can be shared between FeedManagerWindow and WindowManager without
 * opening duplicate RTSP connections.
 */

#ifndef LIVE_RENDERER_FEEDS_FEED_STREAM_MANAGER_HPP_
#define LIVE_RENDERER_FEEDS_FEED_STREAM_MANAGER_HPP_

#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "live_renderer/config/global_config.hpp"
#include "live_renderer/feeds/rtsp_feed_reader.hpp"

namespace live_renderer {

/**
 * @brief Owns and maintains persistent IFeedReader instances for all feeds.
 */
class FeedStreamManager {
public:
    static constexpr int64_t kDefaultReconnectIntervalMs = 3000;

    explicit FeedStreamManager(
        FeedReaderFactory reader_factory = nullptr,
        int64_t reconnect_interval_ms = kDefaultReconnectIntervalMs);
    ~FeedStreamManager();

    FeedStreamManager(const FeedStreamManager&) = delete;
    FeedStreamManager& operator=(const FeedStreamManager&) = delete;

    /**
     * @brief Synchronizes active feed readers with the given feed list.
     *
     * Closes removed or URL-changed feeds and immediately opens any new feeds.
     */
    void SetFeeds(const std::vector<FeedConfig>& feeds);

    /**
     * @brief Retries opening any disconnected or errored feeds after backoff.
     *
     * @param now_ms Current steady-clock time in milliseconds (negative uses
     *               std::chrono::steady_clock).
     */
    void MaintainConnections(int64_t now_ms = -1);

    /**
     * @brief Returns the shared reader for the given feed name, or nullptr.
     */
    std::shared_ptr<IFeedReader> GetReader(const std::string& feed_name) const;

    /**
     * @brief Closes all active feed readers and clears internal state.
     */
    void CloseAll();

    size_t GetFeedCount() const { return entries_.size(); }

private:
    struct StreamEntry {
        std::string url;
        std::shared_ptr<IFeedReader> reader;
        int64_t disconnected_since_ms = -1;
    };

    std::shared_ptr<IFeedReader> CreateReader() const;
    static int64_t CurrentSteadyMs();

    FeedReaderFactory reader_factory_;
    int64_t reconnect_interval_ms_ = kDefaultReconnectIntervalMs;
    std::unordered_map<std::string, StreamEntry> entries_;
};

}  // namespace live_renderer

#endif  // LIVE_RENDERER_FEEDS_FEED_STREAM_MANAGER_HPP_
