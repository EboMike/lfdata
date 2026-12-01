/**
 * @file feed_stream_manager.cpp
 * @brief Implementation of FeedStreamManager.
 */

#include "live_renderer/feeds/feed_stream_manager.hpp"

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

void FeedStreamManager::SetFeeds(const std::vector<FeedConfig>& feeds) {
    // Close and erase entries that were removed or had their URL changed.
    for (auto it = entries_.begin(); it != entries_.end(); ) {
        const auto cfg_it = std::find_if(
            feeds.begin(),
            feeds.end(),
            [&](const FeedConfig& f) { return f.name == it->first; });
        if (cfg_it == feeds.end() || cfg_it->url.empty() ||
            cfg_it->url != it->second.url) {
            if (it->second.reader) {
                it->second.reader->Close();
            }
            it = entries_.erase(it);
        } else {
            ++it;
        }
    }

    for (const auto& feed : feeds) {
        if (feed.name.empty() || feed.url.empty()) {
            continue;
        }
        auto it = entries_.find(feed.name);
        if (it == entries_.end()) {
            StreamEntry entry;
            entry.url = feed.url;
            entry.reader = CreateReader();
            if (entry.reader) {
                entry.reader->Open(entry.url);
            }
            entries_.emplace(feed.name, std::move(entry));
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
    }
}

std::shared_ptr<IFeedReader> FeedStreamManager::GetReader(
    const std::string& feed_name) const {
    const auto it = entries_.find(feed_name);
    if (it == entries_.end()) {
        return nullptr;
    }
    return it->second.reader;
}

void FeedStreamManager::CloseAll() {
    for (auto& [name, entry] : entries_) {
        (void)name;
        if (entry.reader) {
            entry.reader->Close();
        }
    }
    entries_.clear();
}

}  // namespace live_renderer
