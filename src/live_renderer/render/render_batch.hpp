#ifndef LIVE_RENDERER_RENDER_RENDER_BATCH_HPP_
#define LIVE_RENDERER_RENDER_RENDER_BATCH_HPP_

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace live_renderer {

/**
 * @brief Representation of an individual 2D draw command emitted by window elements.
 */
struct RenderCommand {
    enum class Type {
        Text,
        SolidQuad,
        TexturedQuad,
        Border,
        Arc
    };

    Type type = Type::Text;
    // Bounding rectangle in absolute screen pixel coordinates [x, y, w, h]
    std::array<float, 4> pixel_rect{0.0f, 0.0f, 0.0f, 0.0f};

    // Text properties
    std::string text;
    std::string font;
    std::string hex_color = "#ffffff";
    float font_size_px = 20.0f;
    std::string alignment = "left"; // "left", "center", "right"
    std::string vertical_alignment = "middle"; // "top", "middle", "bottom"
    bool black_outline = true;
    float outline_alpha = 1.0f;
    float outline_size_px = -1.0f;  // < 0.0f = auto (scaled by font_size_px), 0.0f = none
    bool rapid_fire_effect = false;
    bool bold = false;
    bool italic = false;

    // Perspective tilt / container clipping
    float tilt_deg = 0.0f;
    std::array<float, 4> container_rect{0.0f, 0.0f, 0.0f, 0.0f};
    bool clip_to_container = false;

    // Image / Texture / Movie properties
    std::string texture_asset;
    std::string texture_cache_subdir;
    float opacity = 1.0f;
    std::array<float, 4> color_rgba{1.0f, 1.0f, 1.0f, 1.0f};
    std::string fit = "stretch"; // "stretch", "scale", "crop"
    float zoom = 1.0f;
    float zoom_anchor_x = 0.5f;
    float zoom_anchor_y = 0.5f;
    std::string aliasing = "trilinear"; // "trilinear", "bilinear", "nearest"
    std::array<float, 4> uv_rect{0.0f, 0.0f, 1.0f, 1.0f};
    bool is_movie = false;
    bool is_feed = false;
    float playback_speed = 1.0f;
    float corner_radius = 0.0f;
    float border_thickness_px = 0.0f;
    float border_hardness = 1.0f;

    // Arc properties (angles in degrees clockwise from 3 o'clock)
    float arc_start_deg = 0.0f;
    float arc_end_deg = 0.0f;
    float arc_thickness_px = 0.0f;
};

/**
 * @brief Holds an ordered list of 2D draw commands for a single rendering frame.
 */
struct RenderBatch {
    int window_width = 1280;
    int window_height = 720;
    std::array<float, 4> background_color{0.08f, 0.09f, 0.11f, 1.0f};
    std::vector<RenderCommand> commands;

    void Clear() {
        commands.clear();
    }
};

}  // namespace live_renderer

#endif  // LIVE_RENDERER_RENDER_RENDER_BATCH_HPP_

