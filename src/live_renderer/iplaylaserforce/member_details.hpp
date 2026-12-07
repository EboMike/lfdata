/**
 * Data structures for iPlayLaserforce member details.
 *
 * Represents per-center player profiles and per-gametype mission summaries
 * returned by https://v2.iplaylaserforce.com/memberDetails.php.
 *
 * Usage example:
 *   live_renderer::MemberDetails details;
 *   details.request_id = 1;
 *   for (const auto& centre : details.centres) {
 *       // Inspect centre.codename, centre.missions, centre.summary
 *   }
 */

#ifndef LIVE_RENDERER_IPLAYLASERFORCE_MEMBER_DETAILS_HPP_
#define LIVE_RENDERER_IPLAYLASERFORCE_MEMBER_DETAILS_HPP_

#include <string>
#include <vector>

namespace live_renderer {

/**
 * @brief Per-gametype mission summary for a member at a single center.
 */
struct GameTypeSummary {
    std::string game_type;
    int missions = 0;
    std::string last_played;
    int best_score = 0;
    int avg_score = 0;
};

/**
 * @brief Member profile and mission statistics at a single Laserforce center.
 */
struct MemberCentreDetails {
    std::string name;
    std::string codename;
    std::string avatar;
    std::string joined;
    int missions = 0;
    int skill_level_num = 0;
    std::string skill_level_name;
    std::vector<GameTypeSummary> summary;
};

/**
 * @brief Top-level response from the iPlayLaserforce memberDetails endpoint.
 */
struct MemberDetails {
    int request_id = 0;
    std::vector<MemberCentreDetails> centres;
};

}  // namespace live_renderer

#endif  // LIVE_RENDERER_IPLAYLASERFORCE_MEMBER_DETAILS_HPP_
