/**
 * @file audio_output.hpp
 * @brief Abstract host audio output interface and no-op stub for live_renderer.
 *
 * Defines IAudioOutput so the audio mixer can be wired to a host audio backend
 * (such as SDL2 audio or WASAPI) in a future step without changing mixer or
 * feed pipeline code. NullAudioOutput provides a testable, side-effect-free
 * implementation until the host audio backend is added.
 *
 * Usage example:
 * @code
 * live_renderer::NullAudioOutput output;
 * output.Open(mixer.GetFormat(), [&](float* out, size_t frames, const auto&) {
 *     mixer.MixFrames(out, frames);
 * });
 * @endcode
 */

#ifndef LIVE_RENDERER_AUDIO_AUDIO_OUTPUT_HPP_
#define LIVE_RENDERER_AUDIO_AUDIO_OUTPUT_HPP_

#include <cstddef>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

#include "live_renderer/audio/audio_format.hpp"

namespace live_renderer {

/**
 * @brief Callback invoked by an audio output sink to pull mixed PCM frames.
 *
 * @param out_interleaved Buffer of size frame_count * format.channels.
 * @param frame_count Number of frames requested.
 * @param format Active output audio format.
 */
using AudioRenderCallback = std::function<void(
    float* out_interleaved,
    size_t frame_count,
    const AudioFormat& format)>;

/**
 * @brief Abstract interface for outputting mixed PCM audio to the host system.
 */
class IAudioOutput {
public:
    virtual ~IAudioOutput() = default;

    /**
     * @brief Opens the audio output stream with the given format and callback.
     *
     * @param format Desired PCM audio format.
     * @param callback Pull callback used to fill output audio buffers.
     * @return True if opened successfully, false on invalid arguments or error.
     */
    virtual bool Open(
        const AudioFormat& format,
        AudioRenderCallback callback) = 0;

    /**
     * @brief Closes the audio output stream and stops invoking the callback.
     */
    virtual void Close() = 0;

    /**
     * @brief Returns true if the audio output stream is currently open.
     */
    virtual bool IsOpen() const = 0;

    /**
     * @brief Returns the active audio format (or default if closed).
     */
    virtual AudioFormat GetFormat() const = 0;

    /**
     * @brief Returns available host audio output device names.
     */
    virtual std::vector<std::string> GetAvailableDevices() const { return {}; }

    /**
     * @brief Selects the target output device (empty string = system default).
     *
     * If the output is currently open, reopens it on the newly selected device.
     *
     * @param device_name Output device name, or empty for system default.
     * @return True if the selection succeeded (and reopened if previously open).
     */
    virtual bool SetDevice(const std::string& device_name) {
        (void)device_name;
        return true;
    }

    /**
     * @brief Returns the currently selected output device name (empty = default).
     */
    virtual std::string GetDeviceName() const { return {}; }

    /**
     * @brief Returns the last error message, if any.
     */
    virtual std::string GetLastError() const = 0;
};

/**
 * @brief No-op audio output stub that does not touch the host audio hardware.
 *
 * Used as a placeholder until host audio playback is implemented and for
 * headless unit tests.
 */
class NullAudioOutput : public IAudioOutput {
public:
    NullAudioOutput() = default;
    ~NullAudioOutput() override = default;

    bool Open(const AudioFormat& format, AudioRenderCallback callback) override;
    void Close() override;
    bool IsOpen() const override;
    AudioFormat GetFormat() const override;
    bool SetDevice(const std::string& device_name) override;
    std::string GetDeviceName() const override;
    std::string GetLastError() const override;

    /**
     * @brief Invokes the registered callback once to pull frame_count frames.
     *
     * Useful for testing the mixer-to-output pipeline without audio hardware.
     *
     * @param frame_count Number of frames to pull.
     * @return Mixed interleaved samples, or empty if closed/invalid.
     */
    std::vector<float> PullFramesForTest(size_t frame_count);

private:
    mutable std::mutex mutex_;
    bool open_ = false;
    AudioFormat format_;
    AudioRenderCallback callback_;
    std::string device_name_;
    std::string last_error_;
};

}  // namespace live_renderer

#endif  // LIVE_RENDERER_AUDIO_AUDIO_OUTPUT_HPP_
