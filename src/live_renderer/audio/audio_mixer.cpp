/**
 * @file audio_mixer.cpp
 * @brief Implementation of AudioMixer.
 */

#include "live_renderer/audio/audio_mixer.hpp"

#include <algorithm>

namespace live_renderer {

AudioMixer::AudioMixer(AudioFormat format) : format_(format) {
    if (!format_.IsValid()) {
        format_ = AudioFormat{};
    }
}

size_t AudioMixer::MaxBufferedSamples() const {
    return static_cast<size_t>(format_.sample_rate) *
           static_cast<size_t>(format_.channels) *
           kMaxBufferedSeconds;
}

void AudioMixer::EnsureStream(const std::string& stream_name) {
    if (stream_name.empty()) {
        return;
    }
    std::lock_guard<std::mutex> lock(mutex_);
    streams_.try_emplace(stream_name);
}

void AudioMixer::RemoveStream(const std::string& stream_name) {
    std::lock_guard<std::mutex> lock(mutex_);
    streams_.erase(stream_name);
}

void AudioMixer::ClearStreams() {
    std::lock_guard<std::mutex> lock(mutex_);
    streams_.clear();
}

bool AudioMixer::HasStream(const std::string& stream_name) const {
    std::lock_guard<std::mutex> lock(mutex_);
    return streams_.find(stream_name) != streams_.end();
}

size_t AudioMixer::GetStreamCount() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return streams_.size();
}

void AudioMixer::SetStreamVolume(const std::string& stream_name, float volume) {
    if (stream_name.empty()) {
        return;
    }
    std::lock_guard<std::mutex> lock(mutex_);
    streams_[stream_name].volume = std::max(0.0f, volume);
}

float AudioMixer::GetStreamVolume(const std::string& stream_name) const {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto it = streams_.find(stream_name);
    if (it == streams_.end()) {
        return 1.0f;
    }
    return it->second.volume;
}

void AudioMixer::SetStreamMuted(const std::string& stream_name, bool muted) {
    if (stream_name.empty()) {
        return;
    }
    std::lock_guard<std::mutex> lock(mutex_);
    streams_[stream_name].muted = muted;
}

bool AudioMixer::IsStreamMuted(const std::string& stream_name) const {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto it = streams_.find(stream_name);
    if (it == streams_.end()) {
        return false;
    }
    return it->second.muted;
}

void AudioMixer::SetMasterVolume(float volume) {
    std::lock_guard<std::mutex> lock(mutex_);
    master_volume_ = std::max(0.0f, volume);
}

float AudioMixer::GetMasterVolume() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return master_volume_;
}

void AudioMixer::SetMasterMuted(bool muted) {
    std::lock_guard<std::mutex> lock(mutex_);
    master_muted_ = muted;
}

bool AudioMixer::IsMasterMuted() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return master_muted_;
}

void AudioMixer::PushInterleavedSamples(
    const std::string& stream_name,
    const float* samples,
    size_t sample_count) {
    if (stream_name.empty() || samples == nullptr || sample_count == 0) {
        return;
    }

    const size_t max_samples = MaxBufferedSamples();
    std::lock_guard<std::mutex> lock(mutex_);
    auto& queue = streams_[stream_name].samples;
    if (sample_count >= max_samples) {
        queue.clear();
        const size_t offset = sample_count - max_samples;
        queue.insert(queue.end(), samples + offset, samples + sample_count);
        return;
    }

    queue.insert(queue.end(), samples, samples + sample_count);
    while (queue.size() > max_samples) {
        queue.pop_front();
    }
}

void AudioMixer::PushInterleavedSamples(
    const std::string& stream_name,
    const std::vector<float>& samples) {
    PushInterleavedSamples(stream_name, samples.data(), samples.size());
}

size_t AudioMixer::GetBufferedFrameCount(const std::string& stream_name) const {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto it = streams_.find(stream_name);
    if (it == streams_.end()) {
        return 0;
    }
    return it->second.samples.size() / static_cast<size_t>(format_.channels);
}

void AudioMixer::MixFrames(float* out_interleaved, size_t frame_count) {
    if (out_interleaved == nullptr || frame_count == 0) {
        return;
    }

    const size_t requested_samples =
        frame_count * static_cast<size_t>(format_.channels);
    std::fill(out_interleaved, out_interleaved + requested_samples, 0.0f);

    std::lock_guard<std::mutex> lock(mutex_);
    for (auto& [name, stream] : streams_) {
        (void)name;
        const size_t available = std::min(requested_samples, stream.samples.size());
        if (available == 0) {
            continue;
        }

        const float gain = (master_muted_ || stream.muted)
            ? 0.0f
            : (stream.volume * master_volume_);

        if (gain > 0.0f) {
            for (size_t i = 0; i < available; ++i) {
                out_interleaved[i] += stream.samples[i] * gain;
            }
        }

        stream.samples.erase(
            stream.samples.begin(),
            stream.samples.begin() + static_cast<std::ptrdiff_t>(available));
    }

    for (size_t i = 0; i < requested_samples; ++i) {
        out_interleaved[i] = std::clamp(out_interleaved[i], -1.0f, 1.0f);
    }
}

std::vector<float> AudioMixer::MixFrames(size_t frame_count) {
    std::vector<float> out(
        frame_count * static_cast<size_t>(format_.channels), 0.0f);
    MixFrames(out.data(), frame_count);
    return out;
}

}  // namespace live_renderer
