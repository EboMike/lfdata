#ifndef LIVE_RENDERER_STATE_GAME_STATE_SNAPSHOT_HPP_
#define LIVE_RENDERER_STATE_GAME_STATE_SNAPSHOT_HPP_

#include <cstdint>
#include <optional>
#include <string>
#include <vector>
#include <unordered_map>
#include "live_renderer/iplaylaserforce/member_details.hpp"
#include "live_renderer/lfstats/player_competition_role_stats.hpp"
#include "live_renderer/lfstats/player_sm5_role_stats.hpp"
#include "live_renderer/model/scheduled_game.hpp"

namespace live_renderer {

/**
 * @brief Category of a hit border flash event for a player.
 */
enum class HitBorderCategory {
    ZappedHp,
    Resupplied,
    Other
};

/**
 * @brief Transient border flash event recorded on a player's state.
 */
struct HitBorderFlash {
    int64_t start_ms = 0;
    HitBorderCategory category = HitBorderCategory::Other;
    bool is_down = false;

    bool operator==(const HitBorderFlash&) const = default;
};

/**
 * @brief Representation of an individual important game or player event with
 * sequential ID.
 */
struct ImportantEventItem {
    int id = 0;
    int64_t timestamp_ms = 0;
    std::string formatted_message;
};

/**
 * @brief Representation of an individual player's live status and stats.
 */
struct PlayerSnapshot {
    int id = 0;
    std::string name;
    std::string entity_id;
    int team_id = 0;
    std::string role;
    int score = 0;
    int lives = 0;
    int shots = 0;
    int missiles = 0;
    int special_points = 0;
    int hitpoints = 1;
    int state = 0;             // 0=Up, 2=Resettable, 3=Down, 4=Dead
    bool has_rapid_fire = false;
    int goals = 0;
    int assists = 0;
    int blocks = 0;            // Also called zaps
    int steals = 0;
    int clears = 0;
    int shots_fired = 0;
    int shots_hit = 0;
    std::string accuracy;
    int missiles_fired = 0;
    int missiles_landed = 0;
    int nukes_activated = 0;
    int nukes_detonated = 0;
    std::string medic_hits = "0";
    bool is_dummy = false;
    std::string picture_url;
    std::string team_name;
    std::string team_logo_url;
    bool down_by_resupply = false;
    std::string member_id;
    std::string ipl_id;
    std::optional<MemberDetails> member_details;
    std::optional<PlayerSm5RoleStats> sm5_role_stats;
    std::optional<PlayerCompetitionRoleStats> competition_role_stats;
    int64_t downtime_start_ms = -1;
    int64_t downtime_duration_ms = 8000;
    std::vector<HitBorderFlash> hit_border_flashes;
    std::vector<ImportantEventItem> player_events;
};

/**
 * @brief Representation of a team's live status and stats.
 */
struct TeamSnapshot {
    int id = 0;
    std::string name;
    std::string rgb = "#ffffff";
    int score = 0;
    int dummy_player_id = 0;
    std::vector<int> player_ids;
};

/**
 * @brief Representation of a target entity (base, etc.).
 */
struct TargetSnapshot {
    int id = 0;
    std::string entity_id;
    std::string member_id;
    std::optional<MemberDetails> member_details;
    std::string name;
    std::string rgb = "#ffffff";
};

/**
 * @brief Representation of an individual event log item.
 */
struct EventItem {
    int64_t timestamp_ms = 0;
    std::string formatted_message;
};

/**
 * @brief Score-difference sample at a point in game time.
 */
struct MomentumPoint {
    int64_t time_ms = 0;
    int score_diff = 0;  // team_1_score - team_2_score
};

/**
 * @brief Thread-safe immutable snapshot of the entire game session state at a point in time.
 */
struct GameStateSnapshot {
    uint64_t version = 0;
    uint64_t game_session_id = 0;
    bool in_session = false;
    bool game_over = false;
    std::string game_type = "SM5";
    int max_game_length_seconds = 900;
    int64_t game_start_time_local_ms = 0;  // Local monotonic steady clock MS when start was received
    int64_t latest_event_time_ms = 0;
    int ball_carrier_player_id = 0;
    std::string center_id;
    std::string center_name;

    // Competition-related values
    std::string competition_slug;
    std::string competition_name;
    std::string competition_team_1_name;
    std::string competition_team_2_name;
    std::string competition_team_1_short_name;
    std::string competition_team_2_short_name;
    std::string competition_team_1_wins;
    std::string competition_team_1_wins_this_round;
    std::string competition_team_1_losses;
    std::string competition_team_2_wins;
    std::string competition_team_2_wins_this_round;
    std::string competition_team_2_losses;
    std::string next_scheduled_game_team_1_name;
    std::string next_scheduled_game_team_2_name;
    std::string current_competition_short_game_name;
    std::string next_scheduled_competition_short_game_name;
    std::string current_competition_long_game_name;
    std::string next_scheduled_competition_long_game_name;
    std::string current_competition_game_name_no_prefix;
    std::string next_scheduled_competition_game_name_no_prefix;
    std::vector<ScheduledGame> competition_schedule;

    std::unordered_map<int, TeamSnapshot> teams;
    std::unordered_map<int, PlayerSnapshot> players;
    std::unordered_map<int, TargetSnapshot> targets;
    std::vector<int> team_rankings;
    std::unordered_map<int, std::vector<int>> player_rankings_by_team;
    std::vector<EventItem> event_scroller;
    std::vector<ImportantEventItem> important_events;
    std::vector<MomentumPoint> momentum_history;
    std::vector<int> focus_player_ids;
};

}  // namespace live_renderer

#endif  // LIVE_RENDERER_STATE_GAME_STATE_SNAPSHOT_HPP_

