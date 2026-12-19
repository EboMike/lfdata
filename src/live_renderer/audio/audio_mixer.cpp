/**
 * @file audio_mixer.cpp
 * @brief Implementation of AudioMixer.
 */

#include "live_renderer/audio/audio_mixer.hpp"

#include <algorithm>
#include <cmath>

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

void AudioMixer::AdvanceStreamFadeLocked(
    StreamState& stream, size_t frames) {
    if (stream.fade_total_frames == 0 || frames == 0) {
        return;
    }
    const size_t remaining =
        (stream.fade_total_frames > stream.fade_elapsed_frames)
            ? (stream.fade_total_frames - stream.fade_elapsed_frames)
            : 0;
    const size_t step = std::min(frames, remaining);
    stream.fade_elapsed_frames += step;
    const float t = static_cast<float>(stream.fade_elapsed_frames) /
                    static_cast<float>(stream.fade_total_frames);
    stream.volume = stream.fade_start_volume +
                    (stream.fade_target_volume - stream.fade_start_volume) * t;
    if (stream.fade_elapsed_frames >= stream.fade_total_frames) {
        stream.volume = stream.fade_target_volume;
        stream.fade_total_frames = 0;
        stream.fade_elapsed_frames = 0;
        stream.fade_start_volume = stream.fade_target_volume;
    }
}

void AudioMixer::SetStreamVolume(const std::string& stream_name, float volume) {
    if (stream_name.empty()) {
        return;
    }
    const float clamped = std::max(0.0f, volume);
    std::lock_guard<std::mutex> lock(mutex_);
    auto& stream = streams_[stream_name];
    stream.volume = clamped;
    stream.fade_start_volume = clamped;
    stream.fade_target_volume = clamped;
    stream.fade_elapsed_frames = 0;
    stream.fade_total_frames = 0;
}

void AudioMixer::FadeStreamVolume(
    const std::string& stream_name,
    float target_volume,
    float duration_seconds) {
    if (stream_name.empty()) {
        return;
    }
    const float clamped = std::max(0.0f, target_volume);
    if (duration_seconds <= 0.0f) {
        SetStreamVolume(stream_name, clamped);
        return;
    }
    const size_t total_frames = std::max<size_t>(
        1,
        static_cast<size_t>(std::llround(
            static_cast<double>(duration_seconds) * format_.sample_rate)));
    std::lock_guard<std::mutex> lock(mutex_);
    auto& stream = streams_[stream_name];
    stream.fade_start_volume = stream.volume;
    stream.fade_target_volume = clamped;
    stream.fade_elapsed_frames = 0;
    stream.fade_total_frames = total_frames;
}

void AudioMixer::AdvanceFades(float delta_seconds) {
    if (delta_seconds <= 0.0f) {
        return;
    }
    const size_t frames = static_cast<size_t>(std::llround(
        static_cast<double>(delta_seconds) * format_.sample_rate));
    if (frames == 0) {
        return;
    }
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto& [name, stream] : streams_) {
        (void)name;
        AdvanceStreamFadeLocked(stream, frames);
    }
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
    const size_t channels = static_cast<size_t>(format_.channels);
    for (auto& [name, stream] : streams_) {
        (void)name;
        const size_t available = std::min(requested_samples, stream.samples.size());
        if (available == 0) {
            AdvanceStreamFadeLocked(stream, frame_count);
            continue;
        }

        if (stream.fade_total_frames == 0) {
            const float gain = (master_muted_ || stream.muted)
                ? 0.0f
                : (stream.volume * master_volume_);

            if (gain > 0.0f) {
                for (size_t i = 0; i < available; ++i) {
                    out_interleaved[i] += stream.samples[i] * gain;
                }
            }
        } else {
            const size_t available_frames = available / channels;
            for (size_t f = 0; f < available_frames; ++f) {
                AdvanceStreamFadeLocked(stream, 1);
                const float gain = (master_muted_ || stream.muted)
                    ? 0.0f
                    : (stream.volume * master_volume_);
                if (gain > 0.0f) {
                    const size_t base = f * channels;
                    for (size_t c = 0; c < channels; ++c) {
                        out_interleaved[base + c] +=
                            stream.samples[base + c] * gain;
                    }
                }
            }
            const size_t consumed_samples = available_frames * channels;
            if (consumed_samples < available) {
                const float gain = (master_muted_ || stream.muted)
                    ? 0.0f
                    : (stream.volume * master_volume_);
                if (gain > 0.0f) {
                    for (size_t i = consumed_samples; i < available; ++i) {
                        out_interleaved[i] += stream.samples[i] * gain;
                    }
                }
            }
            if (available_frames < frame_count) {
                AdvanceStreamFadeLocked(
                    stream, frame_count - available_frames);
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
