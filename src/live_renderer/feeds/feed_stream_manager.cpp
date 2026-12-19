/**
 * @file feed_stream_manager.cpp
 * @brief Implementation of FeedStreamManager.
 */

#include "live_renderer/feeds/feed_stream_manager.hpp"

#include "live_renderer/windows/main_control_window.hpp"

#include <algorithm>
#include <chrono>

namespace live_renderer {

FeedStreamManager::FeedStreamManager(
    FeedReaderFactory reader_factory,
    int64_t reconnect_interval_ms)
    : reader_factory_(std::move(reader_factory)),
      reconnect_interval_ms_(reconnect_interval_ms) {}

FeedStreamManager::~FeedStreamManager() {
    CloseAll();
}

int64_t FeedStreamManager::CurrentSteadyMs() {
    const auto now = std::chrono::steady_clock::now().time_since_epoch();
    return std::chrono::duration_cast<std::chrono::milliseconds>(now).count();
}

std::shared_ptr<IFeedReader> FeedStreamManager::CreateReader() const {
    if (reader_factory_) {
        return std::shared_ptr<IFeedReader>(reader_factory_());
    }
    return std::make_shared<RtspFeedReader>();
}

int64_t FeedStreamManager::ComputeEffectiveFeedDelayMs(
    bool stream_delay_enabled,
    int64_t stream_latency_ms,
    int64_t feed_latency_ms) {
    if (!stream_delay_enabled) {
        return 0;
    }
    const int64_t effective_stream = std::max<int64_t>(0, stream_latency_ms);
    return std::max<int64_t>(0, effective_stream - feed_latency_ms);
}

void FeedStreamManager::SetStreamDelay(
    bool enabled,
    int64_t stream_latency_ms) {
    stream_delay_enabled_ = enabled;
    stream_latency_ms_ = std::max<int64_t>(0, stream_latency_ms);
    UpdateEntryDelays();
}

void FeedStreamManager::UpdateEntryDelays() {
    for (auto& [name, entry] : entries_) {
        (void)name;
        entry.buffer.SetDelayMs(ComputeEffectiveFeedDelayMs(
            stream_delay_enabled_,
            stream_latency_ms_,
            entry.feed_latency_ms));
    }
}

void FeedStreamManager::SetSearchDirectories(std::vector<std::string> dirs) {
    search_dirs_ = std::move(dirs);
}

void FeedStreamManager::SetFeeds(const std::vector<FeedConfig>& feeds) {
    // Close and erase entries that were removed or had their URL changed.
    for (auto it = entries_.begin(); it != entries_.end(); ) {
        const auto cfg_it = std::find_if(
            feeds.begin(),
            feeds.end(),
            [&](const FeedConfig& f) { return f.name == it->first; });
        const std::string resolved = (cfg_it == feeds.end())
            ? ""
            : RtspFeedReader::ResolveFeedSource(cfg_it->url, search_dirs_);
        if (cfg_it == feeds.end() || resolved.empty() ||
            resolved != it->second.url) {
            if (it->second.reader) {
                it->second.reader->Close();
            }
            if (audio_mixer_) {
                audio_mixer_->RemoveStream(it->first);
            }
            it = entries_.erase(it);
        } else {
            ++it;
        }
    }

    for (const auto& feed : feeds) {
        const std::string resolved_url =
            RtspFeedReader::ResolveFeedSource(feed.url, search_dirs_);
        if (feed.name.empty() || resolved_url.empty()) {
            continue;
        }
        auto it = entries_.find(feed.name);
        if (it == entries_.end()) {
            StreamEntry entry;
            entry.url = resolved_url;
            entry.feed_latency_ms = feed.latency_ms;
            entry.focus_player_index = feed.focus_player_index;
            entry.reader = CreateReader();
            if (entry.reader) {
                entry.reader->Open(entry.url);
            }
            entry.buffer.SetDelayMs(ComputeEffectiveFeedDelayMs(
                stream_delay_enabled_,
                stream_latency_ms_,
                entry.feed_latency_ms));
            if (audio_mixer_) {
                audio_mixer_->EnsureStream(feed.name);
                audio_mixer_->SetStreamVolume(feed.name, feed.volume);
            }
            entries_.emplace(feed.name, std::move(entry));
        } else {
            it->second.feed_latency_ms = feed.latency_ms;
            it->second.focus_player_index = feed.focus_player_index;
            it->second.buffer.SetDelayMs(ComputeEffectiveFeedDelayMs(
                stream_delay_enabled_,
                stream_latency_ms_,
                it->second.feed_latency_ms));
        }
    }
}

void FeedStreamManager::MaintainConnections(int64_t now_ms) {
    const int64_t current_ms = (now_ms >= 0) ? now_ms : CurrentSteadyMs();
    for (auto& [name, entry] : entries_) {
        (void)name;
        if (entry.url.empty() || !entry.reader) {
            continue;
        }
        const FeedConnectionState state = entry.reader->GetState();
        if (state == FeedConnectionState::kDisconnected ||
            state == FeedConnectionState::kError) {
            if (entry.disconnected_since_ms < 0) {
                entry.disconnected_since_ms = current_ms;
            }
            if (current_ms - entry.disconnected_since_ms >=
                reconnect_interval_ms_) {
                entry.disconnected_since_ms = -1;
                entry.reader->Open(entry.url);
            }
        } else {
            entry.disconnected_since_ms = -1;
        }
        if (entry.buffer.GetDelayMs() > 0) {
            entry.buffer.Poll(*entry.reader, current_ms);
        }
        if (audio_mixer_) {
            if (entry.buffer.DrainAudioSamples(
                    *entry.reader, audio_scratch_, current_ms) > 0) {
                audio_mixer_->PushInterleavedSamples(name, audio_scratch_);
            }
        }
    }
}

bool FeedStreamManager::CopyFeedFrameRgba(
    const std::string& feed_name,
    std::vector<uint8_t>& out_rgba,
    int& out_width,
    int& out_height,
    uint64_t& in_out_seq,
    int64_t now_ms) {
    const auto it = entries_.find(feed_name);
    if (it == entries_.end() || !it->second.reader) {
        return false;
    }
    const int64_t current_ms = (now_ms >= 0) ? now_ms : CurrentSteadyMs();
    return it->second.buffer.CopyLatestFrameRgba(
        *it->second.reader, out_rgba, out_width, out_height, in_out_seq,
        current_ms);
}

std::shared_ptr<IFeedReader> FeedStreamManager::GetReader(
    const std::string& feed_name) const {
    const auto it = entries_.find(feed_name);
    if (it == entries_.end()) {
        return nullptr;
    }
    return it->second.reader;
}

void FeedStreamManager::SetStreamControl(
    const MainControlWindow* stream_control) {
    stream_control_ = stream_control;
}

void FeedStreamManager::SetAudioMixer(AudioMixer* audio_mixer) {
    audio_mixer_ = audio_mixer;
    if (audio_mixer_) {
        for (const auto& [name, entry] : entries_) {
            (void)entry;
            audio_mixer_->EnsureStream(name);
        }
    }
}

int FeedStreamManager::GetFocusPlayerIndex(const std::string& feed_name) const {
    const auto it = entries_.find(feed_name);
    if (it == entries_.end()) {
        return -1;
    }
    return it->second.focus_player_index;
}

std::optional<PlayerSnapshot> FeedStreamManager::GetAttachedPlayer(
    const std::string& feed_name) const {
    if (!stream_control_) {
        return std::nullopt;
    }
    return GetAttachedPlayer(feed_name, *stream_control_);
}

std::optional<PlayerSnapshot> FeedStreamManager::GetAttachedPlayer(
    const std::string& feed_name,
    const MainControlWindow& stream_control) const {
    const int focus_index = GetFocusPlayerIndex(feed_name);
    if (focus_index < 0) {
        return std::nullopt;
    }
    return stream_control.GetFocusPlayer(static_cast<size_t>(focus_index));
}

void FeedStreamManager::CloseAll() {
    for (auto& [name, entry] : entries_) {
        if (audio_mixer_) {
            audio_mixer_->RemoveStream(name);
        }
        if (entry.reader) {
            entry.reader->Close();
        }
    }
    entries_.clear();
}

}  // namespace live_renderer
