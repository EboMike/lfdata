/**
 * @file counter_component.hpp
 * @brief Counter rendering helper for bounded numeric player elements.
 *
 * Resolves role-based maximums and indicator intervals for bounded numeric
 * player statistics (lives, ammo, missiles, hitpoints, special points) and
 * generates Circle-mode draw commands matching lfdata's Counter layout.
 */

#ifndef LIVE_RENDERER_COMPONENTS_COUNTER_COMPONENT_HPP_
#define LIVE_RENDERER_COMPONENTS_COUNTER_COMPONENT_HPP_

#include <array>
#include <string>
#include <string_view>
#include <vector>
#include "live_renderer/config/ui_config.hpp"
#include "live_renderer/render/render_batch.hpp"
#include "live_renderer/state/game_state_snapshot.hpp"

namespace live_renderer {

/**
 * @brief Render mode for bounded numeric player elements.
 */
enum class CounterRenderMode {
    Number,
    Circle,
    Ticks
};

/**
 * @brief Label placement and format for Circle-mode counters.
 */
enum class CounterLabelMode {
    Center,
    CenterLogo,
    LeftLogo,
    RightFull,
    RightShort
};

/**
 * @brief Resolved counter metadata for a specific player and element type.
 */
struct CounterSpec {
    int current = 0;
    int max = 0;
    int indicator_interval = 0;
    std::string icon_asset;
    bool always_green = false;
    bool applicable = false;
};

/**
 * @brief Angular span [start_deg, end_deg] for a single arc segment.
 */
struct ArcSegment {
    float start_deg = 0.0f;
    float end_deg = 0.0f;
};

/**
 * @brief Component that computes and emits Circle-mode counter commands.
 */
class CounterComponent {
 public:
    /**
     * @brief Returns true if element_type represents a bounded numeric stat.
     */
    static bool IsBoundedNumericElement(std::string_view element_type);

    /**
     * @brief Parses ElementConfig::render_mode into CounterRenderMode.
     */
    static CounterRenderMode ParseRenderMode(std::string_view mode);

    /**
     * @brief Parses ElementConfig::label into CounterLabelMode.
     */
    static CounterLabelMode ParseLabelMode(std::string_view label);

    /**
     * @brief Returns true if element uses Circle render mode.
     */
    static bool IsCircleMode(const ElementConfig& element);

    /**
     * @brief Returns true if element uses Ticks render mode.
     */
    static bool IsTicksMode(const ElementConfig& element);

    /**
     * @brief Resolves current/max values, intervals, and icon for a player.
     */
    static CounterSpec ResolveCounterSpec(
        std::string_view element_type,
        const PlayerSnapshot& player);

    /**
     * @brief Computes lfdata counter RGBA color from fill fraction [0, 1].
     *        Returns gray (#808080) when is_dead is true.
     */
    static std::array<float, 4> ComputeCounterColorRgba(
        float pct,
        bool always_green,
        float opacity = 1.0f,
        bool is_dead = false);

    /**
     * @brief Computes lfdata counter hex color (#RRGGBB or #RRGGBBAA).
     *        Returns gray (#808080) when is_dead is true.
     */
    static std::string ComputeCounterColorHex(
        float pct,
        bool always_green,
        float opacity = 1.0f,
        bool is_dead = false);

    /**
     * @brief Splits a counter arc from 135 deg around optional interval gaps.
     */
    static std::vector<ArcSegment> ComputeArcSegments(
        float pct,
        int max_value,
        int indicator_interval);

    /**
     * @brief Emits Arc, icon TexturedQuad, and Text commands for Circle mode.
     *
     * When team_color is non-empty and the player is alive, the circle icon
     * is tinted using the element's Tint Team Color setting; when the player
     * is dead, the arc, icon, and text render gray (#808080).
     */
    static void GenerateCommands(
        const ElementConfig& element,
        const PlayerSnapshot& player,
        const std::array<float, 4>& pixel_rect,
        float window_height,
        RenderBatch& batch,
        const std::string& team_color = "");
};

}  // namespace live_renderer

#endif  // LIVE_RENDERER_COMPONENTS_COUNTER_COMPONENT_HPP_
