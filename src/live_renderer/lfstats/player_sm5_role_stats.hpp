/**
 * Data structures for LFstats Query API SM5 role game counts.
 *
 * Represents per-role SM5 game counts returned by
 * POST https://lfstats.com/api/query/v1/player_stats with breakdown=["position"].
 *
 * Usage example:
 *   live_renderer::PlayerSm5RoleStats stats;
 *   stats.ipl_id = "#1234567";
 *   stats.roles.push_back({"commander", 300});
 *   stats.roles.push_back({"scout", 120});
 */

#ifndef LIVE_RENDERER_LFSTATS_PLAYER_SM5_ROLE_STATS_HPP_
#define LIVE_RENDERER_LFSTATS_PLAYER_SM5_ROLE_STATS_HPP_

#include <string>
#include <vector>

namespace live_renderer {

/**
 * @brief Game count for a single SM5 role (position).
 */
struct PlayerSm5RoleCount {
    std::string role;
    int games = 0;
};

/**
 * @brief Per-player SM5 role game counts from the LFstats Query API.
 */
struct PlayerSm5RoleStats {
    std::string ipl_id;
    std::string member_id;
    std::string callsign;
    std::vector<PlayerSm5RoleCount> roles;
};

}  // namespace live_renderer

#endif  // LIVE_RENDERER_LFSTATS_PLAYER_SM5_ROLE_STATS_HPP_
