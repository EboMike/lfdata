/**
 * @file game_momentum_component.hpp
 * @brief Component for rendering the game_momentum score-difference graph.
 *
 * Renders a time-series bar/line graph from t=0 to the scheduled end of the
 * game, drawing vertical bars from the center upward for Team 1's lead and
 * downward for Team 2's lead using linear or logarithmic scaling.
 */

#ifndef LIVE_RENDERER_COMPONENTS_GAME_MOMENTUM_COMPONENT_HPP_
#define LIVE_RENDERER_COMPONENTS_GAME_MOMENTUM_COMPONENT_HPP_

#include <array>
#include <cstdint>
#include <string_view>
#include "live_renderer/config/ui_config.hpp"
#include "live_renderer/render/render_batch.hpp"
#include "live_renderer/state/game_state_snapshot.hpp"

namespace live_renderer {

/**
 * @brief Scaling mode for game_momentum bar lengths.
 */
enum class MomentumScale {
    Linear,
    Logarithmic,
};

/**
 * @brief Generates SolidQuad render commands for a game_momentum graph.
 */
class GameMomentumComponent {
 public:
    /**
     * @brief Parses ElementConfig::momentum_scale into MomentumScale.
     */
    static MomentumScale ParseScale(std::string_view scale_str);

    /**
     * @brief Computes normalized bar height in [0.0, 1.0] for a score diff.
     */
    static float ComputeNormalizedHeight(
        int score_diff,
        int max_diff,
        MomentumScale scale);

    /**
     * @brief Emits SolidQuad commands for the game_momentum graph up to now.
     *
     * @param element ElementConfig with momentum_max_diff, momentum_scale,
     *                opacity, and fallback color.
     * @param state Active GameStateSnapshot with teams and momentum_history.
     * @param pixel_rect Target pixel bounds [x, y, width, height].
     * @param current_steady_ms Monotonic time in ms (or <= 0 for steady clock).
     * @param batch Destination RenderBatch.
     */
    static void GenerateCommands(
        const ElementConfig& element,
        const GameStateSnapshot& state,
        const std::array<float, 4>& pixel_rect,
        int64_t current_steady_ms,
        RenderBatch& batch);
};

}  // namespace live_renderer

#endif  // LIVE_RENDERER_COMPONENTS_GAME_MOMENTUM_COMPONENT_HPP_
