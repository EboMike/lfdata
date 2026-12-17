/**
 * @file delayed_feed_buffer.hpp
 * @brief In-memory frame ring/queue buffer for delaying live video feeds.
 *
 * Stores decoded RGBA frames in memory with a target release timestamp
 * (arrival_ms + delay_ms) and plays them back once their delay has elapsed.
 */

#ifndef LIVE_RENDERER_FEEDS_DELAYED_FEED_BUFFER_HPP_
#define LIVE_RENDERER_FEEDS_DELAYED_FEED_BUFFER_HPP_

#include <cstdint>
#include <deque>
#include <vector>
#include "live_renderer/feeds/rtsp_feed_reader.hpp"

namespace live_renderer {

/**
 * @brief Buffers RGBA frames from an IFeedReader in memory for delayed playback.
 */
class DelayedFeedBuffer {
 public:
    static constexpr size_t kMaxBufferedFrames = 1800;
    static constexpr size_t kMaxBufferedAudioChunks = 1800;

    void SetDelayMs(int64_t delay_ms);
    int64_t GetDelayMs() const { return delay_ms_; }
    size_t GetBufferedFrameCount() const { return queue_.size(); }
    size_t GetBufferedAudioChunkCount() const { return audio_queue_.size(); }

    /**
     * @brief Polls reader for a new frame and advances due frames at now_ms.
     */
    void Poll(IFeedReader& reader, int64_t now_ms);

    /**
     * @brief Copies the latest due frame if newer than in_out_seq.
     */
    bool CopyLatestFrameRgba(
        IFeedReader& reader,
        std::vector<uint8_t>& out_rgba,
        int& out_width,
        int& out_height,
        uint64_t& in_out_seq,
        int64_t now_ms);

    /**
     * @brief Polls reader for newly decoded audio samples and queues them.
     */
    void PollAudio(IFeedReader& reader, int64_t now_ms);

    /**
     * @brief Drains due audio samples (delayed by delay_ms_) into out_samples.
     *
     * @return Number of float samples written to out_samples.
     */
    size_t DrainAudioSamples(
        IFeedReader& reader,
        std::vector<float>& out_samples,
        int64_t now_ms);

 private:
    struct BufferedFrame {
        int64_t ready_at_ms = 0;
        int width = 0;
        int height = 0;
        uint64_t seq = 0;
        std::vector<uint8_t> rgba;
    };

    struct BufferedAudioChunk {
        int64_t ready_at_ms = 0;
        std::vector<float> samples;
    };

    int64_t delay_ms_ = 0;
    uint64_t last_inner_seq_ = 0;
    uint64_t next_emitted_seq_ = 0;
    std::deque<BufferedFrame> queue_;
    BufferedFrame current_due_;
    bool has_due_ = false;
    std::vector<uint8_t> scratch_rgba_;
    std::deque<BufferedAudioChunk> audio_queue_;
    std::vector<float> scratch_audio_;
};

}  // namespace live_renderer

#endif  // LIVE_RENDERER_FEEDS_DELAYED_FEED_BUFFER_HPP_
