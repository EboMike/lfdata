/**
 * Data structures for LFstats Query API per-competition/social SM5 role stats.
 *
 * Represents a player's average hit differential and highest score across all
 * games played in a given SM5 role within a tournament (or social games when
 * competition_slug is empty).
 *
 * Usage example:
 *   live_renderer::PlayerCompetitionRoleStats stats;
 *   stats.competition_slug = "internationals_2026";
 *   stats.role = "commander";
 *   stats.avg_hit_diff = 1.85;
 *   stats.highest_score = 14200;
 */

#ifndef LIVE_RENDERER_LFSTATS_PLAYER_COMPETITION_ROLE_STATS_HPP_
#define LIVE_RENDERER_LFSTATS_PLAYER_COMPETITION_ROLE_STATS_HPP_

#include <optional>
#include <string>

namespace live_renderer {

/**
 * @brief Query input pairing a player identifier with an SM5 role.
 */
struct PlayerCompetitionRoleQuery {
    std::string player_id;
    std::string role;
};

/**
 * @brief Per-player SM5 role stats scoped to a competition or social games.
 */
struct PlayerCompetitionRoleStats {
    std::string competition_slug;  // Empty string for social games
    std::string role;              // Lowercase SM5 role
    std::string requested_id;
    std::string ipl_id;
    std::string member_id;
    std::string callsign;
    int games = 0;
    std::optional<double> avg_hit_diff;
    std::optional<int> highest_score;
};

}  // namespace live_renderer

#endif  // LIVE_RENDERER_LFSTATS_PLAYER_COMPETITION_ROLE_STATS_HPP_
