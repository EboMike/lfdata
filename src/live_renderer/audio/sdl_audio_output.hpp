/**
 * @file sdl_audio_output.hpp
 * @brief SDL2 host audio output implementation of IAudioOutput.
 *
 * Enumerates host playback devices and streams mixed 32-bit float PCM audio
 * to the selected SDL2 audio output device.
 *
 * Usage example:
 * @code
 * live_renderer::SdlAudioOutput output;
 * output.Open(mixer.GetFormat(), [&](float* out, size_t frames, const auto&) {
 *     mixer.MixFrames(out, frames);
 * });
 * @endcode
 */

#ifndef LIVE_RENDERER_AUDIO_SDL_AUDIO_OUTPUT_HPP_
#define LIVE_RENDERER_AUDIO_SDL_AUDIO_OUTPUT_HPP_

#include <SDL.h>

#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

#include "live_renderer/audio/audio_output.hpp"

namespace live_renderer {

/**
 * @brief Outputs mixed PCM float audio to a host audio device via SDL2.
 */
class SdlAudioOutput : public IAudioOutput {
public:
    static constexpr uint16_t kDefaultBufferFrames = 1024;

    SdlAudioOutput() = default;
    ~SdlAudioOutput() override;

    SdlAudioOutput(const SdlAudioOutput&) = delete;
    SdlAudioOutput& operator=(const SdlAudioOutput&) = delete;

    bool Open(const AudioFormat& format, AudioRenderCallback callback) override;
    void Close() override;
    bool IsOpen() const override;
    AudioFormat GetFormat() const override;
    std::vector<std::string> GetAvailableDevices() const override;
    bool SetDevice(const std::string& device_name) override;
    std::string GetDeviceName() const override;
    std::string GetLastError() const override;

private:
    static bool EnsureSdlAudioInitialized(std::string& out_error);
    static void SDLCALL AudioCallback(
        void* userdata,
        Uint8* stream,
        int len);

    bool OpenLocked(
        const AudioFormat& format,
        AudioRenderCallback callback);
    void CloseLocked();

    mutable std::mutex mutex_;
    SDL_AudioDeviceID device_id_ = 0;
    AudioFormat format_;
    AudioRenderCallback callback_;
    std::string device_name_;
    std::string last_error_;
};

}  // namespace live_renderer

#endif  // LIVE_RENDERER_AUDIO_SDL_AUDIO_OUTPUT_HPP_
