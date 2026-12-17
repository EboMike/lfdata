/**
 * @file sdl_audio_output.cpp
 * @brief Implementation of SdlAudioOutput using SDL2 audio devices.
 */

#include "live_renderer/audio/sdl_audio_output.hpp"

#include <algorithm>
#include <cstring>
#include <utility>

namespace live_renderer {

SdlAudioOutput::~SdlAudioOutput() {
    Close();
}

bool SdlAudioOutput::EnsureSdlAudioInitialized(std::string& out_error) {
    if (SDL_WasInit(SDL_INIT_AUDIO) != 0) {
        return true;
    }
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) {
        out_error = SDL_GetError() ? SDL_GetError() : "SDL audio init failed.";
        return false;
    }
    return true;
}

void SDLCALL SdlAudioOutput::AudioCallback(
    void* userdata,
    Uint8* stream,
    int len) {
    if (stream == nullptr || len <= 0) {
        return;
    }
    std::memset(stream, 0, static_cast<size_t>(len));

    auto* self = static_cast<SdlAudioOutput*>(userdata);
    if (self == nullptr || !self->callback_ || !self->format_.IsValid()) {
        return;
    }

    const size_t bytes_per_frame =
        sizeof(float) * static_cast<size_t>(self->format_.channels);
    const size_t frame_count = static_cast<size_t>(len) / bytes_per_frame;
    if (frame_count > 0) {
        self->callback_(
            reinterpret_cast<float*>(stream), frame_count, self->format_);
    }
}

bool SdlAudioOutput::Open(
    const AudioFormat& format,
    AudioRenderCallback callback) {
    std::lock_guard<std::mutex> lock(mutex_);
    return OpenLocked(format, std::move(callback));
}

bool SdlAudioOutput::OpenLocked(
    const AudioFormat& format,
    AudioRenderCallback callback) {
    if (!format.IsValid()) {
        last_error_ = "Invalid audio format.";
        return false;
    }
    if (!callback) {
        last_error_ = "Audio render callback must not be null.";
        return false;
    }

    std::string init_error;
    if (!EnsureSdlAudioInitialized(init_error)) {
        last_error_ = init_error;
        return false;
    }

    CloseLocked();

    format_ = format;
    callback_ = std::move(callback);

    SDL_AudioSpec desired{};
    desired.freq = format.sample_rate;
    desired.format = AUDIO_F32SYS;
    desired.channels = static_cast<Uint8>(std::clamp(format.channels, 1, 8));
    desired.samples = kDefaultBufferFrames;
    desired.callback = &SdlAudioOutput::AudioCallback;
    desired.userdata = this;

    SDL_AudioSpec obtained{};
    const char* target_device =
        device_name_.empty() ? nullptr : device_name_.c_str();
    const SDL_AudioDeviceID dev = SDL_OpenAudioDevice(
        target_device, 0, &desired, &obtained, 0);
    if (dev == 0) {
        last_error_ =
            SDL_GetError() ? SDL_GetError() : "Failed to open audio device.";
        callback_ = nullptr;
        return false;
    }

    device_id_ = dev;
    last_error_.clear();
    SDL_PauseAudioDevice(device_id_, 0);
    return true;
}

void SdlAudioOutput::Close() {
    std::lock_guard<std::mutex> lock(mutex_);
    CloseLocked();
}

void SdlAudioOutput::CloseLocked() {
    if (device_id_ != 0) {
        SDL_CloseAudioDevice(device_id_);
        device_id_ = 0;
    }
    callback_ = nullptr;
}

bool SdlAudioOutput::IsOpen() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return device_id_ != 0;
}

AudioFormat SdlAudioOutput::GetFormat() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return format_;
}

std::vector<std::string> SdlAudioOutput::GetAvailableDevices() const {
    std::string init_error;
    if (!EnsureSdlAudioInitialized(init_error)) {
        return {};
    }
    const int count = SDL_GetNumAudioDevices(0);
    std::vector<std::string> devices;
    if (count <= 0) {
        return devices;
    }
    devices.reserve(static_cast<size_t>(count));
    for (int i = 0; i < count; ++i) {
        const char* name = SDL_GetAudioDeviceName(i, 0);
        if (name != nullptr && name[0] != '\0') {
            devices.emplace_back(name);
        }
    }
    return devices;
}

bool SdlAudioOutput::SetDevice(const std::string& device_name) {
    std::lock_guard<std::mutex> lock(mutex_);
    const bool was_open = (device_id_ != 0);
    const AudioFormat prev_format = format_;
    const AudioRenderCallback prev_callback = callback_;
    device_name_ = device_name;

    if (!was_open) {
        last_error_.clear();
        return true;
    }

    return OpenLocked(prev_format, prev_callback);
}

std::string SdlAudioOutput::GetDeviceName() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return device_name_;
}

std::string SdlAudioOutput::GetLastError() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return last_error_;
}

}  // namespace live_renderer
