/**
 * @file audio_output.cpp
 * @brief Implementation of NullAudioOutput.
 */

#include "live_renderer/audio/audio_output.hpp"

#include <utility>

namespace live_renderer {

bool NullAudioOutput::Open(
    const AudioFormat& format,
    AudioRenderCallback callback) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!format.IsValid()) {
        open_ = false;
        last_error_ = "Invalid audio format.";
        return false;
    }
    if (!callback) {
        open_ = false;
        last_error_ = "Audio render callback must not be null.";
        return false;
    }
    format_ = format;
    callback_ = std::move(callback);
    open_ = true;
    last_error_.clear();
    return true;
}

void NullAudioOutput::Close() {
    std::lock_guard<std::mutex> lock(mutex_);
    open_ = false;
    callback_ = nullptr;
}

bool NullAudioOutput::IsOpen() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return open_;
}

AudioFormat NullAudioOutput::GetFormat() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return format_;
}

bool NullAudioOutput::SetDevice(const std::string& device_name) {
    std::lock_guard<std::mutex> lock(mutex_);
    device_name_ = device_name;
    return true;
}

std::string NullAudioOutput::GetDeviceName() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return device_name_;
}

std::string NullAudioOutput::GetLastError() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return last_error_;
}

std::vector<float> NullAudioOutput::PullFramesForTest(size_t frame_count) {
    AudioRenderCallback cb;
    AudioFormat fmt;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!open_ || !callback_ || frame_count == 0) {
            return {};
        }
        cb = callback_;
        fmt = format_;
    }

    std::vector<float> buffer(
        frame_count * static_cast<size_t>(fmt.channels), 0.0f);
    cb(buffer.data(), frame_count, fmt);
    return buffer;
}

}  // namespace live_renderer
