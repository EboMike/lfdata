/**
 * @file audio_mixer.hpp
 * @brief Thread-safe multi-stream PCM audio mixer for live_renderer.
 *
 * Maintains per-stream FIFO sample buffers and volume/mute controls, mixing
 * all active input streams into a single interleaved float output stream.
 *
 * Usage example:
 * @code
 * live_renderer::AudioMixer mixer;
 * mixer.SetStreamVolume("Cam 1", 0.75f);
 * mixer.PushInterleavedSamples("Cam 1", samples);
 * std::vector<float> mixed = mixer.MixFrames(512);
 * @endcode
 */

#ifndef LIVE_RENDERER_AUDIO_AUDIO_MIXER_HPP_
#define LIVE_RENDERER_AUDIO_AUDIO_MIXER_HPP_

#include <cstddef>
#include <deque>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include "live_renderer/audio/audio_format.hpp"

namespace live_renderer {

/**
 * @brief Mixes multiple named PCM float input streams into one output stream.
 *
 * Thread-safe: producer threads may push samples while an audio output thread
 * pulls mixed frames via MixFrames().
 */
class AudioMixer {
public:
    static constexpr size_t kMaxBufferedSeconds = 2;
    static constexpr float kDefaultSoundMixFadeSeconds = 1.0f;

    explicit AudioMixer(AudioFormat format = AudioFormat{});
    ~AudioMixer() = default;

    AudioMixer(const AudioMixer&) = delete;
    AudioMixer& operator=(const AudioMixer&) = delete;

    /**
     * @brief Returns the canonical audio format of this mixer.
     */
    AudioFormat GetFormat() const { return format_; }

    /**
     * @brief Registers a stream if not already present.
     *
     * @param stream_name Unique stream identifier.
     */
    void EnsureStream(const std::string& stream_name);

    /**
     * @brief Removes a stream and discards its buffered samples.
     *
     * @param stream_name Unique stream identifier.
     */
    void RemoveStream(const std::string& stream_name);

    /**
     * @brief Removes all streams and clears all buffered samples.
     */
    void ClearStreams();

    /**
     * @brief Returns true if a stream with the given name is registered.
     */
    bool HasStream(const std::string& stream_name) const;

    /**
     * @brief Returns the number of registered input streams.
     */
    size_t GetStreamCount() const;

    /**
     * @brief Sets the linear volume multiplier for an input stream.
     *
     * Creates the stream entry if it does not yet exist. Negative values are
     * clamped to 0.0f.
     *
     * @param stream_name Unique stream identifier.
     * @param volume Linear gain multiplier (0.0f = silent, 1.0f = unity).
     */
    void SetStreamVolume(const std::string& stream_name, float volume);

    /**
     * @brief Smoothly fades a stream's volume linearly over duration_seconds.
     *
     * Creates the stream entry if not yet registered. Negative targets clamp
     * to 0.0f; non-positive durations apply immediately.
     */
    void FadeStreamVolume(
        const std::string& stream_name,
        float target_volume,
        float duration_seconds = kDefaultSoundMixFadeSeconds);

    /**
     * @brief Advances active volume fades by elapsed wall/frame time without
     *        mixing audio (useful when no audio output device is pulling).
     */
    void AdvanceFades(float delta_seconds);

    /**
     * @brief Returns the linear volume multiplier for an input stream.
     *
     * @param stream_name Unique stream identifier.
     * @return float Configured volume, or 1.0f if stream is not registered.
     */
    float GetStreamVolume(const std::string& stream_name) const;

    /**
     * @brief Sets whether an input stream is muted.
     *
     * Creates the stream entry if it does not yet exist.
     */
    void SetStreamMuted(const std::string& stream_name, bool muted);

    /**
     * @brief Returns whether an input stream is muted (false if unknown).
     */
    bool IsStreamMuted(const std::string& stream_name) const;

    /**
     * @brief Sets the master output volume multiplier (clamped >= 0.0f).
     */
    void SetMasterVolume(float volume);

    /**
     * @brief Returns the master output volume multiplier.
     */
    float GetMasterVolume() const;

    /**
     * @brief Sets whether the master output is muted.
     */
    void SetMasterMuted(bool muted);

    /**
     * @brief Returns whether the master output is muted.
     */
    bool IsMasterMuted() const;

    /**
     * @brief Appends interleaved float samples for the given stream.
     *
     * Creates the stream if not yet registered. Drops oldest samples if the
     * per-stream buffer exceeds kMaxBufferedSeconds.
     *
     * @param stream_name Unique stream identifier.
     * @param samples Pointer to interleaved float samples.
     * @param sample_count Number of float samples (frame_count * channels).
     */
    void PushInterleavedSamples(
        const std::string& stream_name,
        const float* samples,
        size_t sample_count);

    /**
     * @brief Convenience overload accepting a vector of interleaved samples.
     */
    void PushInterleavedSamples(
        const std::string& stream_name,
        const std::vector<float>& samples);

    /**
     * @brief Returns the number of whole frames currently buffered for a stream.
     */
    size_t GetBufferedFrameCount(const std::string& stream_name) const;

    /**
     * @brief Mixes up to frame_count frames from all streams into out_interleaved.
     *
     * Consumes up to frame_count frames from every stream (even muted ones so
     * stale audio does not accumulate), applies per-stream and master volumes,
     * sums them, and clamps output samples to [-1.0f, 1.0f].
     *
     * @param out_interleaved Destination buffer of size frame_count * channels.
     * @param frame_count Number of audio frames to produce.
     */
    void MixFrames(float* out_interleaved, size_t frame_count);

    /**
     * @brief Convenience overload returning a newly allocated mixed buffer.
     */
    std::vector<float> MixFrames(size_t frame_count);

private:
    struct StreamState {
        float volume = 1.0f;
        float fade_start_volume = 1.0f;
        float fade_target_volume = 1.0f;
        size_t fade_elapsed_frames = 0;
        size_t fade_total_frames = 0;
        bool muted = false;
        std::deque<float> samples;
    };

    static void AdvanceStreamFadeLocked(StreamState& stream, size_t frames);
    size_t MaxBufferedSamples() const;

    AudioFormat format_;
    mutable std::mutex mutex_;
    float master_volume_ = 1.0f;
    bool master_muted_ = false;
    std::unordered_map<std::string, StreamState> streams_;
};

}  // namespace live_renderer

#endif  // LIVE_RENDERER_AUDIO_AUDIO_MIXER_HPP_
