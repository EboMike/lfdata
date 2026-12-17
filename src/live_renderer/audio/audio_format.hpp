/**
 * @file audio_format.hpp
 * @brief Canonical PCM audio format definitions for live_renderer.
 *
 * Defines the internal interleaved 32-bit floating-point PCM format shared
 * between feed audio decoders, the audio mixer, and host audio output sinks.
 *
 * Usage example:
 * @code
 * live_renderer::AudioFormat fmt;
 * // fmt.sample_rate == 48000, fmt.channels == 2
 * @endcode
 */

#ifndef LIVE_RENDERER_AUDIO_AUDIO_FORMAT_HPP_
#define LIVE_RENDERER_AUDIO_AUDIO_FORMAT_HPP_

namespace live_renderer {

constexpr int kDefaultAudioSampleRate = 48000;
constexpr int kDefaultAudioChannels = 2;

/**
 * @brief Describes an interleaved 32-bit float PCM audio stream format.
 */
struct AudioFormat {
    int sample_rate = kDefaultAudioSampleRate;
    int channels = kDefaultAudioChannels;

    /**
     * @brief Returns true if sample_rate and channels are positive.
     */
    bool IsValid() const { return sample_rate > 0 && channels > 0; }

    bool operator==(const AudioFormat& other) const = default;
};

}  // namespace live_renderer

#endif  // LIVE_RENDERER_AUDIO_AUDIO_FORMAT_HPP_
