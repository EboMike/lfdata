#ifndef LIVE_RENDERER_COMPONENTS_SCORECARD_HELPER_HPP_
#define LIVE_RENDERER_COMPONENTS_SCORECARD_HELPER_HPP_

#include <array>
#include <vector>
#include "live_renderer/state/game_state_snapshot.hpp"

namespace live_renderer {

enum class PlayerSortOrder {
    Index,
    Ranking,
    Role
};

enum class TeamSortOrder {
    Index,
    Ranking
};

/**
 * @brief Helper functions for sorting teams, players, and formatting scorecard rows.
 */
class ScorecardHelper {
public:
    /**
     * @brief Parses a serialized sort_order string into PlayerSortOrder.
     */
    static PlayerSortOrder ParsePlayerSortOrder(const std::string& sort_order);

    /**
     * @brief Parses a serialized sort_order string into TeamSortOrder.
     */
    static TeamSortOrder ParseTeamSortOrder(const std::string& sort_order);

    static std::vector<int> GetSortedTeamIds(
        const GameStateSnapshot& state,
        TeamSortOrder sort_order);

    /**
     * @brief Resolves a 0-based team index to a team ID.
     *
     * Maps a 0-based index into the teams sorted by team ID ascending.
     * Returns -1 if team_index is negative or out of range.
     */
    static int ResolveTeamId(
        const GameStateSnapshot& state,
        int team_index);

    /**
     * @brief Resolves a 0-based team index to a team ID, falling back to the
     *        first available team when team_index < 0.
     */
    static int ResolveEffectiveTeamId(
        const GameStateSnapshot& state,
        int team_index);

    /**
     * @brief Resolves the display name of a team ID.
     *
     * Prefers the LFstats competition team name attached to active players
     * on the team when present, falling back to TeamSnapshot::name.
     */
    static std::string ResolveTeamName(
        const GameStateSnapshot& state,
        int team_id);

    static std::vector<int> GetSortedPlayerIds(
        const GameStateSnapshot& state,
        int team_id,
        PlayerSortOrder sort_order,
        bool add_totals);

    /**
     * @brief Determines the row text color according to live_renderer.md:
     * - Default: team RGB
     * - Dead / out of lives: "#808080" (gray)
     * - Down / resettable: darker tone of team RGB (e.g. 50% multiplier)
     */
    static std::string GetRowTextColor(
        const PlayerSnapshot& player,
        const std::string& team_rgb);

    /**
     * @brief Computes RGBA color multipliers to tint an image/movie with team
     *        color according to tint_team_color (0.0 to 1.0).
     */
    static std::array<float, 4> ComputeTeamTint(
        const std::string& team_rgb,
        float tint_amount);

    /**
     * @brief Parses a hex color string (#RGB, #RRGGBB, #RRGGBBAA) into RGBA.
     */
    static std::array<float, 4> ParseHexColor(
        const std::string& hex,
        float default_alpha = 1.0f);
};

}  // namespace live_renderer

#endif  // LIVE_RENDERER_COMPONENTS_SCORECARD_HELPER_HPP_

