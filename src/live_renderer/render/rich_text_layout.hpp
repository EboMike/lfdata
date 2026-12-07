#ifndef LIVE_RENDERER_RENDER_RICH_TEXT_LAYOUT_HPP_
#define LIVE_RENDERER_RENDER_RICH_TEXT_LAYOUT_HPP_

#include <string>
#include <string_view>
#include <vector>
#include <array>
#include "live_renderer/state/game_state_snapshot.hpp"

namespace live_renderer {

/**
 * @brief Representation of an individual styled run of text.
 */
struct TextRun {
    std::string text;
    std::string hex_color; // e.g. "#ff0000" or empty for default
    bool is_image = false;
    std::string image_asset;
    bool bold = false;
    bool italic = false;
};

/**
 * @brief Utilities for resolving placeholders and parsing rich text tags.
 */
class RichTextLayout {
public:
    /**
     * @brief Resolves placeholders like {game_type}, {center}, {competition_name},
     *        {competition_team_1_name}, {competition_team_2_name},
     *        {competition_team_1_short_name}, {competition_team_2_short_name},
     *        {competition_team_1_wins}, {competition_team_1_wins_this_round},
     *        {competition_team_1_losses}, {competition_team_2_wins},
     *        {competition_team_2_wins_this_round}, {competition_team_2_losses},
     *        {next_scheduled_game_team_1_name}, {next_scheduled_game_team_2_name},
     *        {current_competition_short_game_name},
     *        {next_scheduled_competition_short_game_name},
     *        {current_competition_long_game_name},
     *        {next_scheduled_competition_long_game_name},
     *        {current_competition_game_name_no_prefix},
     *        {next_scheduled_competition_game_name_no_prefix}, and
     *        {team_point_diff}.
     */
    static std::string SubstitutePlaceholders(
        std::string_view raw_text,
        const GameStateSnapshot& state);

    /**
     * @brief Computes the positive score difference between the top two teams.
     *
     * Returns an empty string if fewer than two teams exist or if the top
     * two teams are tied (difference is 0). Optionally outputs the leading
     * team's RGB hex color.
     */
    static std::string ComputeTeamPointDiff(
        const GameStateSnapshot& state,
        std::string* out_leading_team_rgb = nullptr);

    /**
     * @brief Parses <font color="#RRGGBB">...</font>, <b>...</b>, <i>...</i>,
     *        and [img:path] into styled TextRuns.
     */
    static std::vector<TextRun> ParseMarkup(
        std::string_view text,
        const std::string& default_color = "#ffffff");

    /**
     * @brief Computes font pixel height from relative font size according to design/live_renderer.md:
     *        "A font size of 20 will take up about 1/40 of the image's height of a window that is 800 pixels high."
     *        (i.e. size 20 = 20px at 800px window height -> scale = window_height / 800.0f).
     */
    static float ComputePixelFontSize(float font_size, float window_height) {
        return font_size * (window_height / 800.0f);
    }

    /**
     * @brief Computes scaled pixel vertical spacing relative to window height.
     *        A vertical spacing of 5 will take up 5px in a window that is 800
     *        pixels high, and scales proportionally with window height.
     */
    static float ComputePixelVerticalSpacing(
        float vertical_spacing, float window_height) {
        return vertical_spacing * (window_height / 800.0f);
    }

    /**
     * @brief Computes scaled pixel corner radius relative to window height.
     *        A corner radius of 10 will take up 10px in a window that is 800
     *        pixels high, and scales proportionally with window height.
     */
    static float ComputePixelCornerRadius(
        float corner_radius, float window_height) {
        return corner_radius * (window_height / 800.0f);
    }
};

}  // namespace live_renderer

#endif  // LIVE_RENDERER_RENDER_RICH_TEXT_LAYOUT_HPP_

