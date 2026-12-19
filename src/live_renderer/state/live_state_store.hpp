#ifndef LIVE_RENDERER_STATE_LIVE_STATE_STORE_HPP_
#define LIVE_RENDERER_STATE_LIVE_STATE_STORE_HPP_

#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>
#include "live_renderer/model/competition_team.hpp"
#include "live_renderer/state/game_state_snapshot.hpp"

namespace live_renderer {

/**
 * @brief Player details provided by LFstats competition metadata.
 */
struct PlayerDetailsUpdate {
    std::string entity_id;
    std::string name;
    std::string picture_url;
    std::string team_name;
    std::string team_logo_url;
};

/**
 * @brief Thread-safe repository holding the live game state.
 *
 * Modified by the protocol parser / network thread upon receiving data events,
 * and read by the render thread as an immutable snapshot.
 */
class LiveStateStore {
public:
    LiveStateStore();
    ~LiveStateStore() = default;

    // Snapshot retrieval
    GameStateSnapshot GetSnapshot() const;

    // Mutator actions triggered by protocol events
    void ClearState();
    void ResetSession();
    void SetGameOver(int64_t timestamp_ms);
    void SetGameType(const std::string& type, int max_length_seconds);
    void SetGameStartTime(const std::string& timestamp_str);
    void SetCenterInfo(const std::string& center_id, const std::string& center_name);
    void SetBallCarrier(int player_id);

    // Focus players (0-based slot index; <= 0 clears the slot)
    void SetFocusPlayer(size_t slot_index, int player_id);
    void SetFocusPlayers(const std::vector<int>& player_ids);
    int GetFocusPlayerId(size_t slot_index) const;
    std::vector<int> GetFocusPlayerIds() const;

    void UpdateTeamDescription(int team_id, const std::string& name, const std::string& rgb, int dummy_player_id);
    void UpdateTeamScore(int team_id, int score);
    void UpdateTeamRankings(const std::vector<int>& team_ids);

    void UpdatePlayerDescription(int player_id, const std::string& name, const std::string& entity_id, int team_id, const std::string& role);
    void UpdatePlayerMemberDetails(
        const std::string& member_id,
        const MemberDetails& details);
    void UpdatePlayerSm5RoleStatsBatch(
        const std::vector<PlayerSm5RoleStats>& stats_list);
    void UpdatePlayerCompetitionRoleStatsBatch(
        const std::vector<PlayerCompetitionRoleStats>& stats_list);
    static std::string ExtractMemberId(const std::string& raw_id);
    void UpdatePlayerScore(int player_id, int score);
    void UpdatePlayerLives(int player_id, int lives);
    void UpdatePlayerShots(
        int player_id,
        int shots,
        int shots_fired = 0,
        int shots_hit = 0,
        const std::string& accuracy = ""
    );
    void UpdatePlayerMissiles(
        int player_id,
        int missiles,
        int missiles_fired = 0,
        int missiles_landed = 0
    );
    void UpdatePlayerNukesActivated(int player_id, int count);
    void UpdatePlayerNukesDetonated(int player_id, int count);
    void UpdatePlayerMedicHits(
        int player_id,
        const std::string& medic_hits
    );
    void UpdatePlayerSpecialPoints(int player_id, int sp);
    void UpdatePlayerHitpoints(int player_id, int hp);
    void UpdatePlayerState(
        int player_id,
        int state,
        bool down_by_resupply = false,
        int64_t event_time_ms = -1
    );
    void UpdatePlayerRapidFire(int player_id, bool has_rapid_fire);
    void UpdatePlayerGoals(int player_id, int goals);
    void UpdatePlayerAssists(int player_id, int assists);
    void UpdatePlayerBlocks(int player_id, int blocks);
    void UpdatePlayerSteals(int player_id, int steals);
    void UpdatePlayerRankings(int team_id, const std::vector<int>& player_ids);

    void UpdateTargetDescription(int target_id, const std::string& entity_id, const std::string& name, const std::string& rgb);
    void AddEventScrollerItem(int64_t timestamp_ms, const std::string& formatted_message);
    void AddImportantEventItem(
        int id,
        int64_t timestamp_ms,
        const std::string& formatted_message
    );
    void AddPlayerEventItem(
        int player_id,
        int id,
        int64_t timestamp_ms,
        const std::string& formatted_message
    );

    void SetLatestEventTimeMs(int64_t time_ms);

    // Profile picture and competition player details
    void SetDefaultProfilePictureUrl(const std::string& url);
    std::string GetDefaultProfilePictureUrl() const;
    void UpdateCompetitionPlayerDetails(const std::vector<PlayerDetailsUpdate>& details);
    void UpdatePlayerPicture(int player_id, const std::string& picture_url);

    // Competition & schedule
    void SetCompetition(
        const std::string& name,
        const std::vector<ScheduledGame>& schedule,
        const std::string& slug = "");
    void SetCompetitionSlug(const std::string& slug);
    void SetCompetitionName(const std::string& name);
    void SetCompetitionSchedule(const std::vector<ScheduledGame>& schedule);
    void SetCompetitionTeams(const std::vector<CompetitionTeam>& teams);
    void ClearCompetition();

    void SetCurrentMatchOverride(std::optional<int> match_index);
    void SetNextMatchOverride(std::optional<int> match_index);
    std::optional<int> GetCurrentMatchOverride() const;
    std::optional<int> GetNextMatchOverride() const;
    int GetEffectiveCurrentMatchIndex() const;
    int GetEffectiveNextMatchIndex() const;
    std::vector<ScheduledGame> GetSortedSchedule() const;

private:
    void BumpVersionLocked();
    static void RecordHitBorderFlashLocked(
        PlayerSnapshot& player,
        int64_t start_ms,
        HitBorderCategory category,
        bool is_down);
    static void AddTrackedEventItemLocked(
        std::vector<ImportantEventItem>& target,
        int id,
        int64_t timestamp_ms,
        const std::string& formatted_message);
    void AttachCachedCompetitionRoleStatsLocked(PlayerSnapshot& player) const;
    void RefreshAllPlayersCompetitionRoleStatsLocked();
    void RecomputeCompetitionValuesLocked();
    std::string ResolveTeamShortNameLocked(
        const ScheduledGame& game, size_t index) const;
    std::vector<ScheduledGame> GetSortedScheduleLocked() const;
    const PlayerDetailsUpdate* FindPlayerDetailsLocked(
        const std::string& entity_id, const std::string& name) const;

    mutable std::mutex mutex_;
    GameStateSnapshot state_;
    uint64_t session_counter_ = 0;
    std::string default_profile_picture_url_;
    std::string competition_slug_;
    std::string competition_name_;
    std::vector<ScheduledGame> competition_schedule_;
    std::vector<CompetitionTeam> competition_teams_;
    std::optional<int> current_match_override_;
    std::optional<int> next_match_override_;
    int effective_current_match_index_{-1};
    int effective_next_match_index_{-1};
    std::unordered_map<std::string, PlayerDetailsUpdate>
        competition_player_details_;
    std::unordered_map<std::string, PlayerDetailsUpdate>
        competition_player_details_by_name_;
    std::unordered_map<std::string, MemberDetails>
        member_details_cache_;
    std::unordered_map<std::string, PlayerSm5RoleStats>
        sm5_role_stats_cache_;
    std::unordered_map<std::string, PlayerCompetitionRoleStats>
        competition_role_stats_cache_;
};

}  // namespace live_renderer

#endif  // LIVE_RENDERER_STATE_LIVE_STATE_STORE_HPP_

