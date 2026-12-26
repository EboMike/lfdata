/**
 * @file replay_store.hpp
 * @brief Disk-backed ring buffer for recording and replaying GameStateSnapshot.
 *
 * Stores a new binary-serialized GameStateSnapshot on disk whenever the state
 * version changes, segmented into rotating chunk files so old history beyond
 * the configured buffer duration can be pruned in O(1) time. Maintains a
 * lightweight in-memory index for O(log N) seeking to any earlier moment and
 * sequential replay playback.
 */

#ifndef LIVE_RENDERER_STATE_REPLAY_STORE_HPP_
#define LIVE_RENDERER_STATE_REPLAY_STORE_HPP_

#include <cstdint>
#include <deque>
#include <fstream>
#include <mutex>
#include <string>
#include "live_renderer/config/global_config.hpp"
#include "live_renderer/state/game_state_snapshot.hpp"

namespace live_renderer {

/**
 * @brief Thread-safe disk-backed replay buffer and playback controller.
 */
class ReplayStore {
public:
    explicit ReplayStore(std::string storage_dir = "replay_buffer");
    ~ReplayStore();

    ReplayStore(const ReplayStore&) = delete;
    ReplayStore& operator=(const ReplayStore&) = delete;

    void SetEnabled(bool enabled);
    bool IsEnabled() const;

    void SetBufferDurationSeconds(int seconds);
    int GetBufferDurationSeconds() const;

    /**
     * @brief Records a snapshot to disk if replay is enabled and version changed.
     *
     * @param snapshot Current game state snapshot.
     * @param steady_now_ms Current monotonic steady clock time in milliseconds.
     * @return True if a new entry was recorded.
     */
    bool RecordIfChanged(
        const GameStateSnapshot& snapshot,
        int64_t steady_now_ms);

    /**
     * @brief Clears all recorded replay entries and removes chunk files.
     */
    void Clear();

    /**
     * @brief Seeks to the latest recorded state at or before target_steady_ms.
     */
    bool GetSnapshotAt(
        int64_t target_steady_ms,
        GameStateSnapshot& out_snapshot) const;

    /**
     * @brief Seeks to offset_ms before the latest recorded entry.
     */
    bool GetSnapshotAtOffsetFromLatest(
        int64_t offset_ms,
        GameStateSnapshot& out_snapshot) const;

    /**
     * @brief Enters replay playback mode starting from target_steady_ms.
     */
    bool StartReplayFrom(int64_t target_steady_ms, int64_t current_steady_ms);

    /**
     * @brief Enters replay playback mode offset_ms before the latest entry.
     */
    bool StartReplayOffsetFromLatest(
        int64_t offset_ms,
        int64_t current_steady_ms);

    /**
     * @brief Exits replay playback mode.
     */
    void StopReplay();

    /**
     * @brief Returns true if replay playback is currently active.
     */
    bool IsReplaying() const;

    /**
     * @brief Returns the snapshot for the current replay playback position.
     *
     * Advances sequentially through recorded entries as current_steady_ms
     * progresses, and shifts steady-clock timestamps on the returned snapshot
     * so game timers and transient effects render accurately.
     */
    bool GetCurrentReplayState(
        int64_t current_steady_ms,
        GameStateSnapshot& out_snapshot);

    size_t GetEntryCount() const;
    size_t GetChunkCount() const;
    int64_t GetOldestTimestampMs() const;
    int64_t GetLatestTimestampMs() const;

    static constexpr int64_t kChunkDurationMs = 30000;
    static constexpr size_t kMaxChunkBytes = 4 * 1024 * 1024;

private:
    struct IndexEntry {
        int64_t recorded_steady_ms = 0;
        int64_t game_time_ms = 0;
        uint64_t version = 0;
        uint64_t chunk_id = 0;
        uint64_t file_offset = 0;
        uint32_t byte_size = 0;
    };

    struct ChunkInfo {
        uint64_t chunk_id = 0;
        std::string path;
        int64_t first_steady_ms = 0;
        int64_t last_steady_ms = 0;
        uint64_t byte_size = 0;
        size_t entry_count = 0;
    };

    bool OpenNewChunkLocked(int64_t steady_now_ms);
    void PruneExpiredChunksLocked(int64_t steady_now_ms);
    void ClearLocked();
    bool ReadEntryLocked(
        const IndexEntry& entry,
        GameStateSnapshot& out_snapshot) const;
    size_t FindIndexAtLocked(int64_t target_steady_ms) const;
    std::string FindChunkPathLocked(uint64_t chunk_id) const;

    mutable std::mutex mutex_;
    std::string storage_dir_;
    bool enabled_ = false;
    int buffer_seconds_ = GlobalConfig::kDefaultReplayBufferSeconds;
    uint64_t last_recorded_version_ = 0;
    uint64_t next_chunk_id_ = 1;

    std::deque<ChunkInfo> chunks_;
    std::deque<IndexEntry> index_;
    std::ofstream active_stream_;

    bool replaying_ = false;
    int64_t replay_anchor_target_ms_ = 0;
    int64_t replay_anchor_wall_ms_ = 0;
    size_t replay_index_cursor_ = 0;
    GameStateSnapshot cached_replay_snapshot_;
    bool has_cached_replay_snapshot_ = false;
};

}  // namespace live_renderer

#endif  // LIVE_RENDERER_STATE_REPLAY_STORE_HPP_
