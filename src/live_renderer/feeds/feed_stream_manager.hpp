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
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "live_renderer/audio/audio_mixer.hpp"
#include "live_renderer/config/global_config.hpp"
#include "live_renderer/feeds/delayed_feed_buffer.hpp"
#include "live_renderer/feeds/rtsp_feed_reader.hpp"
#include "live_renderer/state/game_state_snapshot.hpp"

namespace live_renderer {

class MainControlWindow;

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
     * @brief Sets base directories used to resolve relative local feed paths.
     */
    void SetSearchDirectories(std::vector<std::string> dirs);

    /**
     * @brief Sets global stream realtime delay parameters applied to feeds.
     */
    void SetStreamDelay(bool enabled, int64_t stream_latency_ms);

    /**
     * @brief Computes effective feed delay = max(0, stream_latency - feed_latency).
     */
    static int64_t ComputeEffectiveFeedDelayMs(
        bool stream_delay_enabled,
        int64_t stream_latency_ms,
        int64_t feed_latency_ms);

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
     * @brief Copies the latest (possibly delayed) RGBA frame for a feed.
     */
    bool CopyFeedFrameRgba(
        const std::string& feed_name,
        std::vector<uint8_t>& out_rgba,
        int& out_width,
        int& out_height,
        uint64_t& in_out_seq,
        int64_t now_ms = -1);

    /**
     * @brief Sets the Stream Control instance used to resolve focus players.
     */
    void SetStreamControl(const MainControlWindow* stream_control);

    /**
     * @brief Sets an optional AudioMixer to receive decoded feed audio.
     */
    void SetAudioMixer(AudioMixer* audio_mixer);

    /**
     * @brief Returns the configured focus player index for a stream (-1 if none).
     */
    int GetFocusPlayerIndex(const std::string& feed_name) const;

    /**
     * @brief Looks up the focus player currently attached to a stream.
     *
     * Uses the stream's configured focus_player_index and resolves the actual
     * player via the configured Stream Control instance.
     */
    std::optional<PlayerSnapshot> GetAttachedPlayer(
        const std::string& feed_name) const;

    /**
     * @brief Looks up the focus player attached to a stream via Stream Control.
     */
    std::optional<PlayerSnapshot> GetAttachedPlayer(
        const std::string& feed_name,
        const MainControlWindow& stream_control) const;

    /**
     * @brief Closes all active feed readers and clears internal state.
     */
    void CloseAll();

    size_t GetFeedCount() const { return entries_.size(); }

private:
    struct StreamEntry {
        std::string url;
        int64_t feed_latency_ms = 0;
        int focus_player_index = -1;
        std::shared_ptr<IFeedReader> reader;
        int64_t disconnected_since_ms = -1;
        DelayedFeedBuffer buffer;
    };

    void UpdateEntryDelays();
    std::shared_ptr<IFeedReader> CreateReader() const;
    static int64_t CurrentSteadyMs();

    FeedReaderFactory reader_factory_;
    int64_t reconnect_interval_ms_ = kDefaultReconnectIntervalMs;
    bool stream_delay_enabled_ = false;
    int64_t stream_latency_ms_ = 0;
    const MainControlWindow* stream_control_ = nullptr;
    AudioMixer* audio_mixer_ = nullptr;
    std::vector<std::string> search_dirs_;
    std::vector<float> audio_scratch_;
    std::unordered_map<std::string, StreamEntry> entries_;
};

}  // namespace live_renderer

#endif  // LIVE_RENDERER_FEEDS_FEED_STREAM_MANAGER_HPP_
