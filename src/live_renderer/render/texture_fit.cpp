/**
 * @file texture_fit.cpp
 * @brief Implementation of TextureFit calculation helper.
 */

#include "live_renderer/render/texture_fit.hpp"
#include <algorithm>

namespace live_renderer {

TextureFitMode TextureFit::ParseFitMode(const std::string& mode_str) {
    if (mode_str == "scale" || mode_str == "Scale") {
        return TextureFitMode::Scale;
    }
    if (mode_str == "crop" || mode_str == "Crop") {
        return TextureFitMode::Crop;
    }
    return TextureFitMode::Stretch;
}

std::string TextureFit::FitModeToString(TextureFitMode mode) {
    switch (mode) {
        case TextureFitMode::Scale:
            return "scale";
        case TextureFitMode::Crop:
            return "crop";
        case TextureFitMode::Stretch:
        default:
            return "stretch";
    }
}

TextureFitResult TextureFit::Compute(
    const std::array<float, 4>& container_rect,
    int tex_w,
    int tex_h,
    TextureFitMode mode,
    float zoom,
    float zoom_anchor_x,
    float zoom_anchor_y) {
    TextureFitResult result;
    result.pixel_rect = container_rect;
    result.uv_rect = {0.0f, 0.0f, 1.0f, 1.0f};

    const float cw = container_rect[2];
    const float ch = container_rect[3];
    if (tex_w <= 0 || tex_h <= 0 || cw <= 0.0f || ch <= 0.0f) {
        return result;
    }

    if (mode == TextureFitMode::Stretch) {
        return result;
    }

    const float r_tex = static_cast<float>(tex_w) / static_cast<float>(tex_h);
    const float r_rect = cw / ch;

    if (mode == TextureFitMode::Scale) {
        if (r_rect > r_tex) {
            // Container wider than texture: fit height, center horizontally
            const float scaled_w = ch * r_tex;
            const float ox = container_rect[0] + (cw - scaled_w) * 0.5f;
            result.pixel_rect = {ox, container_rect[1], scaled_w, ch};
        } else {
            // Container is taller than texture: fit to width, center vertically
            const float scaled_h = cw / r_tex;
            const float oy = container_rect[1] + (ch - scaled_h) * 0.5f;
            result.pixel_rect = {container_rect[0], oy, cw, scaled_h};
        }
        return result;
    }

    if (mode == TextureFitMode::Crop) {
        result.pixel_rect = container_rect;
        const float safe_zoom = std::max(1.0f, zoom);
        const float anchor_x = std::clamp(zoom_anchor_x, 0.0f, 1.0f);
        const float anchor_y = std::clamp(zoom_anchor_y, 0.0f, 1.0f);

        float u_span = 1.0f;
        float v_span = 1.0f;
        if (r_rect > r_tex) {
            // Container is wider than texture: crop vertically (top and bottom)
            v_span = (r_tex / r_rect) / safe_zoom;
            u_span = 1.0f / safe_zoom;
        } else {
            // Container taller than texture: crop width (left and right)
            u_span = (r_rect / r_tex) / safe_zoom;
            v_span = 1.0f / safe_zoom;
        }

        const float u0 = std::clamp(
            anchor_x - u_span * 0.5f, 0.0f, 1.0f - u_span);
        const float v0 = std::clamp(
            anchor_y - v_span * 0.5f, 0.0f, 1.0f - v_span);
        result.uv_rect = {u0, v0, u0 + u_span, v0 + v_span};
        return result;
    }

    return result;
}

TextureFitResult TextureFit::Compute(
    const std::array<float, 4>& container_rect,
    int tex_w,
    int tex_h,
    const std::string& fit_mode,
    float zoom,
    float zoom_anchor_x,
    float zoom_anchor_y) {
    return Compute(
        container_rect,
        tex_w,
        tex_h,
        ParseFitMode(fit_mode),
        zoom,
        zoom_anchor_x,
        zoom_anchor_y);
}

}  // namespace live_renderer

