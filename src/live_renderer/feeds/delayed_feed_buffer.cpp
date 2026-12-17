/**
 * @file delayed_feed_buffer.cpp
 * @brief Implementation of DelayedFeedBuffer.
 */

#include "live_renderer/feeds/delayed_feed_buffer.hpp"
#include <algorithm>
#include <utility>

namespace live_renderer {

void DelayedFeedBuffer::SetDelayMs(int64_t delay_ms) {
    const int64_t clamped = std::max<int64_t>(0, delay_ms);
    if (clamped == delay_ms_) {
        return;
    }
    delay_ms_ = clamped;
    if (delay_ms_ <= 0) {
        queue_.clear();
        has_due_ = false;
        current_due_ = BufferedFrame{};
        audio_queue_.clear();
    }
}

void DelayedFeedBuffer::Poll(IFeedReader& reader, int64_t now_ms) {
    if (delay_ms_ <= 0) {
        return;
    }

    int w = 0;
    int h = 0;
    if (reader.CopyLatestFrameRgba(scratch_rgba_, w, h, last_inner_seq_) &&
        w > 0 && h > 0 && !scratch_rgba_.empty()) {
        BufferedFrame frame;
        frame.ready_at_ms = now_ms + delay_ms_;
        frame.width = w;
        frame.height = h;
        frame.seq = ++next_emitted_seq_;
        frame.rgba = std::move(scratch_rgba_);
        scratch_rgba_.clear();

        if (queue_.size() >= kMaxBufferedFrames) {
            queue_.pop_front();
        }
        queue_.push_back(std::move(frame));
    }

    while (!queue_.empty() && queue_.front().ready_at_ms <= now_ms) {
        current_due_ = std::move(queue_.front());
        has_due_ = true;
        queue_.pop_front();
    }
}

bool DelayedFeedBuffer::CopyLatestFrameRgba(
    IFeedReader& reader,
    std::vector<uint8_t>& out_rgba,
    int& out_width,
    int& out_height,
    uint64_t& in_out_seq,
    int64_t now_ms) {
    if (delay_ms_ <= 0) {
        return reader.CopyLatestFrameRgba(
            out_rgba, out_width, out_height, in_out_seq);
    }

    Poll(reader, now_ms);
    if (has_due_ && current_due_.seq != in_out_seq) {
        out_rgba = current_due_.rgba;
        out_width = current_due_.width;
        out_height = current_due_.height;
        in_out_seq = current_due_.seq;
        return true;
    }
    return false;
}

void DelayedFeedBuffer::PollAudio(IFeedReader& reader, int64_t now_ms) {
    if (delay_ms_ <= 0) {
        return;
    }
    if (reader.DrainAudioSamples(scratch_audio_) > 0 && !scratch_audio_.empty()) {
        BufferedAudioChunk chunk;
        chunk.ready_at_ms = now_ms + delay_ms_;
        chunk.samples = std::move(scratch_audio_);
        scratch_audio_.clear();
        if (audio_queue_.size() >= kMaxBufferedAudioChunks) {
            audio_queue_.pop_front();
        }
        audio_queue_.push_back(std::move(chunk));
    }
}

size_t DelayedFeedBuffer::DrainAudioSamples(
    IFeedReader& reader,
    std::vector<float>& out_samples,
    int64_t now_ms) {
    out_samples.clear();
    if (delay_ms_ <= 0) {
        while (!audio_queue_.empty()) {
            const auto& front = audio_queue_.front();
            out_samples.insert(
                out_samples.end(), front.samples.begin(), front.samples.end());
            audio_queue_.pop_front();
        }
        std::vector<float> direct;
        if (reader.DrainAudioSamples(direct) > 0) {
            out_samples.insert(out_samples.end(), direct.begin(), direct.end());
        }
        return out_samples.size();
    }

    PollAudio(reader, now_ms);
    while (!audio_queue_.empty() && audio_queue_.front().ready_at_ms <= now_ms) {
        const auto& front = audio_queue_.front();
        out_samples.insert(
            out_samples.end(), front.samples.begin(), front.samples.end());
        audio_queue_.pop_front();
    }
    return out_samples.size();
}

}  // namespace live_renderer
