/**
 * @file counter_component.cpp
 * @brief Implementation of CounterComponent for Circle-mode counters.
 */

#include "live_renderer/components/counter_component.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include "live_renderer/components/scorecard_helper.hpp"
#include "live_renderer/render/font_renderer.hpp"
#include "live_renderer/render/rich_text_layout.hpp"

namespace live_renderer {

namespace {

constexpr float kStartAngleDeg = 135.0f;
constexpr float kFullCircleDeg = 360.0f;
constexpr float kGapDegrees = 12.0f;
constexpr float kMinSegmentDeg = 0.1f;
constexpr float kIconScale = 0.55f;
constexpr float kSpacingScale = 0.2f;
constexpr float kThicknessScale = 0.1f;
constexpr float kCenterInnerRadiusRatio = 0.85f;
constexpr float kCenterOutlineMarginPx = 1.5f;
constexpr int kMaxSpecialPoints = 99;

struct RoleDefaults {
    int max_lives;
    int max_shots;
    int max_missiles;
    int max_hp;
    int sp_interval;
};

std::string ToLowerString(std::string_view input) {
    std::string out;
    out.reserve(input.size());
    for (char c : input) {
        out.push_back(
            static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    }
    return out;
}

RoleDefaults GetRoleDefaults(std::string_view role) {
    const std::string lower = ToLowerString(role);
    if (lower.find("commander") != std::string::npos) {
        return {30, 60, 5, 3, 20};
    }
    if (lower.find("heavy") != std::string::npos) {
        return {20, 40, 5, 3, 0};
    }
    if (lower.find("scout") != std::string::npos) {
        return {30, 60, 0, 1, 15};
    }
    if (lower.find("medic") != std::string::npos) {
        return {20, 30, 0, 1, 10};
    }
    if (lower.find("ammo") != std::string::npos) {
        return {20, 0, 0, 1, 15};
    }
    // Fallback for unspecified role in previews/tests
    return {30, 60, 5, 3, 20};
}

std::array<int, 3> SelectCounterRgb(
    float pct,
    bool always_green,
    bool is_dead) {
    if (is_dead) {
        return {128, 128, 128};
    }
    if (always_green || pct >= 0.5f) {
        return {76, 175, 80};
    }
    if (pct < 0.2f) {
        return {255, 77, 77};
    }
    return {255, 235, 59};
}

std::array<float, 4> ComputeCircleIconColor(
    const ElementConfig& element,
    const std::string& team_color,
    const std::array<float, 4>& counter_rgba,
    bool is_dead) {
    if (is_dead) {
        return {counter_rgba[0], counter_rgba[1], counter_rgba[2], 1.0f};
    }
    if (team_color.empty()) {
        return {1.0f, 1.0f, 1.0f, 1.0f};
    }
    const bool has_custom_color =
        !element.color.empty() && element.color != "#ffffff";
    const float tint_amount = element.text_tint_team_color.has_value()
        ? std::clamp(*element.text_tint_team_color, 0.0f, 1.0f)
        : (element.tint_team_color > 0.0f
               ? std::clamp(element.tint_team_color, 0.0f, 1.0f)
               : (has_custom_color ? 0.0f : 1.0f));
    return ScorecardHelper::ComputeTeamTint(team_color, tint_amount);
}

std::vector<ArcSegment> SubtractGapFromSegments(
    const std::vector<ArcSegment>& segments,
    float gap_start,
    float gap_end) {
    std::vector<ArcSegment> result;
    result.reserve(segments.size() + 1);
    for (const auto& seg : segments) {
        if (gap_end <= seg.start_deg || gap_start >= seg.end_deg) {
            result.push_back(seg);
            continue;
        }
        if (gap_start <= seg.start_deg && gap_end < seg.end_deg) {
            result.push_back({gap_end, seg.end_deg});
        } else if (seg.start_deg < gap_start && seg.end_deg <= gap_end) {
            result.push_back({seg.start_deg, gap_start});
        } else if (seg.start_deg < gap_start && gap_end < seg.end_deg) {
            result.push_back({seg.start_deg, gap_start});
            result.push_back({gap_end, seg.end_deg});
        }
    }
    return result;
}

bool ShouldDimHitpoints(
    std::string_view element_type,
    const PlayerSnapshot& player) {
    return element_type == "player_hitpoints" &&
           !player.is_dummy &&
           (player.state == 2 || player.state == 3);
}

std::string HalveHexBrightness(const std::string& hex) {
    if (hex.size() < 7 || hex[0] != '#') {
        return hex;
    }
    int r = std::stoi(hex.substr(1, 2), nullptr, 16) / 2;
    int g = std::stoi(hex.substr(3, 2), nullptr, 16) / 2;
    int b = std::stoi(hex.substr(5, 2), nullptr, 16) / 2;
    char buf[16];
    if (hex.size() >= 9) {
        std::snprintf(
            buf, sizeof(buf), "#%02x%02x%02x%s",
            r, g, b, hex.substr(7, 2).c_str());
    } else {
        std::snprintf(buf, sizeof(buf), "#%02x%02x%02x", r, g, b);
    }
    return std::string(buf);
}

}  // namespace

bool CounterComponent::IsBoundedNumericElement(std::string_view element_type) {
    return element_type == "player_lives" ||
           element_type == "player_ammo" ||
           element_type == "player_missiles" ||
           element_type == "player_hitpoints" ||
           element_type == "player_special_points";
}

CounterRenderMode CounterComponent::ParseRenderMode(std::string_view mode) {
    const std::string lower = ToLowerString(mode);
    if (lower == "circle") {
        return CounterRenderMode::Circle;
    }
    if (lower == "ticks") {
        return CounterRenderMode::Ticks;
    }
    return CounterRenderMode::Number;
}

CounterLabelMode CounterComponent::ParseLabelMode(std::string_view label) {
    const std::string lower = ToLowerString(label);
    if (lower == "center") {
        return CounterLabelMode::Center;
    }
    if (lower == "center_logo") {
        return CounterLabelMode::CenterLogo;
    }
    if (lower == "left_logo") {
        return CounterLabelMode::LeftLogo;
    }
    if (lower == "right_short") {
        return CounterLabelMode::RightShort;
    }
    return CounterLabelMode::RightFull;
}

bool CounterComponent::IsCircleMode(const ElementConfig& element) {
    return ParseRenderMode(element.render_mode) == CounterRenderMode::Circle;
}

bool CounterComponent::IsTicksMode(const ElementConfig& element) {
    return ParseRenderMode(element.render_mode) == CounterRenderMode::Ticks;
}

CounterSpec CounterComponent::ResolveCounterSpec(
    std::string_view element_type,
    const PlayerSnapshot& player) {
    const RoleDefaults defaults = GetRoleDefaults(player.role);
    CounterSpec spec;

    if (element_type == "player_lives") {
        spec.current = player.lives;
        spec.max = defaults.max_lives;
        spec.indicator_interval = 0;
        spec.icon_asset = "assets/lives.png";
    } else if (element_type == "player_ammo") {
        spec.current = player.shots;
        spec.max = defaults.max_shots;
        spec.indicator_interval = 0;
        spec.icon_asset = "assets/shots.png";
    } else if (element_type == "player_missiles") {
        spec.current = player.missiles;
        spec.max = defaults.max_missiles;
        spec.indicator_interval = 1;
        spec.icon_asset = "assets/missiles.png";
    } else if (element_type == "player_hitpoints") {
        spec.current = player.hitpoints;
        spec.max = defaults.max_hp;
        spec.indicator_interval = 1;
        spec.icon_asset = "assets/shields.png";
    } else if (element_type == "player_special_points") {
        spec.current = player.special_points;
        spec.max = kMaxSpecialPoints;
        spec.indicator_interval = defaults.sp_interval;
        spec.icon_asset = "assets/sp.png";
        spec.always_green = true;
    }

    spec.applicable = (element_type == "player_hitpoints")
        ? (spec.max > 1)
        : (spec.max > 0);
    return spec;
}

std::array<float, 4> CounterComponent::ComputeCounterColorRgba(
    float pct,
    bool always_green,
    float opacity,
    bool is_dead) {
    const auto rgb = SelectCounterRgb(pct, always_green, is_dead);
    const float alpha = std::clamp(opacity, 0.0f, 1.0f);
    return {
        rgb[0] / 255.0f,
        rgb[1] / 255.0f,
        rgb[2] / 255.0f,
        alpha
    };
}

std::string CounterComponent::ComputeCounterColorHex(
    float pct,
    bool always_green,
    float opacity,
    bool is_dead) {
    const auto rgb = SelectCounterRgb(pct, always_green, is_dead);
    const int alpha = std::clamp(
        static_cast<int>(std::clamp(opacity, 0.0f, 1.0f) * 255.0f + 0.5f),
        0,
        255);
    char buf[16];
    if (alpha < 255) {
        std::snprintf(
            buf, sizeof(buf), "#%02x%02x%02x%02x",
            rgb[0], rgb[1], rgb[2], alpha);
    } else {
        std::snprintf(
            buf, sizeof(buf), "#%02x%02x%02x", rgb[0], rgb[1], rgb[2]);
    }
    return std::string(buf);
}

std::vector<ArcSegment> CounterComponent::ComputeArcSegments(
    float pct,
    int max_value,
    int indicator_interval) {
    const float clamped_pct = std::clamp(pct, 0.0f, 1.0f);
    if (clamped_pct <= 0.0f) {
        return {};
    }

    const float end_angle = kStartAngleDeg + clamped_pct * kFullCircleDeg;
    std::vector<ArcSegment> segments{{kStartAngleDeg, end_angle}};

    if (indicator_interval > 0 && max_value > 0) {
        std::vector<int> indicator_values{0};
        for (int v = indicator_interval; v < max_value;
             v += indicator_interval) {
            indicator_values.push_back(v);
        }

        const float half_gap = kGapDegrees * 0.5f;
        for (int v : indicator_values) {
            const float angle_v = kStartAngleDeg +
                (static_cast<float>(v) / static_cast<float>(max_value)) *
                    kFullCircleDeg;
            segments = SubtractGapFromSegments(
                segments, angle_v - half_gap, angle_v + half_gap);
        }
    }

    segments.erase(
        std::remove_if(
            segments.begin(),
            segments.end(),
            [](const ArcSegment& s) {
                return (s.end_deg - s.start_deg) < kMinSegmentDeg;
            }),
        segments.end());

    return segments;
}

void CounterComponent::GenerateCommands(
    const ElementConfig& element,
    const PlayerSnapshot& player,
    const std::array<float, 4>& pixel_rect,
    float window_height,
    RenderBatch& batch,
    const std::string& team_color) {
    const CounterSpec spec = ResolveCounterSpec(element.type, player);
    if (!spec.applicable || spec.max <= 0) {
        return;
    }

    if (IsTicksMode(element)) {
        const int freq = std::max(1, element.tick_frequency);
        const int range = element.tick_maximum - element.tick_minimum;
        const int tick_count = range > 0 ? (range / freq) : 0;
        if (tick_count <= 0) {
            return;
        }

        const float w = pixel_rect[2];
        const float h = pixel_rect[3];
        if (w <= 0.0f || h <= 0.0f) {
            return;
        }

        constexpr float kTickGapRatio = 0.1f;
        const bool is_horizontal = (element.orientation == "horizontal");
        const float denom =
            static_cast<float>(tick_count) +
            static_cast<float>(tick_count - 1) * kTickGapRatio;
        const float base_size = is_horizontal
            ? std::min(h, w / denom)
            : std::min(w, h / denom);
        const float scale = std::max(0.05f, element.tick_scale);
        const float item_size = base_size * scale;
        const float gap = item_size * kTickGapRatio;
        const float span =
            static_cast<float>(tick_count) * item_size +
            static_cast<float>(tick_count - 1) * gap;
        const float total_w = is_horizontal ? span : item_size;
        const float total_h = is_horizontal ? item_size : span;

        float start_x = pixel_rect[0];
        if (element.alignment == "center") {
            start_x += (w - total_w) * 0.5f;
        } else if (element.alignment == "right") {
            start_x += (w - total_w);
        }

        float start_y = pixel_rect[1];
        if (element.vertical_alignment == "bottom") {
            start_y += (h - total_h);
        } else if (element.vertical_alignment != "top") {
            start_y += (h - total_h) * 0.5f;
        }

        const int full_count = std::clamp(
            (spec.current - element.tick_minimum) / freq, 0, tick_count);
        const float opacity = std::clamp(element.opacity, 0.0f, 1.0f);
        const bool dim_hp = ShouldDimHitpoints(element.type, player);
        const std::string aliasing =
            element.aliasing.empty() ? "trilinear" : element.aliasing;

        for (int i = 0; i < tick_count; ++i) {
            const std::string& asset = (i < full_count)
                ? element.tick_full_image
                : element.tick_empty_image;
            if (asset.empty()) {
                continue;
            }
            const float offset = static_cast<float>(i) * (item_size + gap);
            const float tx = is_horizontal ? (start_x + offset) : start_x;
            const float ty = is_horizontal ? start_y : (start_y + offset);

            RenderCommand cmd;
            cmd.type = RenderCommand::Type::TexturedQuad;
            cmd.pixel_rect = {tx, ty, item_size, item_size};
            cmd.texture_asset = asset;
            cmd.opacity = opacity;
            if (dim_hp) {
                cmd.color_rgba = {0.5f, 0.5f, 0.5f, 1.0f};
            }
            cmd.fit = "scale";
            cmd.aliasing = aliasing;
            batch.commands.push_back(cmd);
        }
        return;
    }

    const float diameter = std::min(pixel_rect[2], pixel_rect[3]);
    if (diameter <= 0.0f) {
        return;
    }

    const float pct = std::clamp(
        static_cast<float>(spec.current) / static_cast<float>(spec.max),
        0.0f,
        1.0f);
    const bool is_dead =
        !player.is_dummy && (player.lives <= 0 || player.state == 4);
    const bool dim_hp = ShouldDimHitpoints(element.type, player);
    const float opacity = std::clamp(element.opacity, 0.0f, 1.0f);
    auto color_rgba = ComputeCounterColorRgba(
        pct, spec.always_green, opacity, is_dead);
    std::string color_hex = ComputeCounterColorHex(
        pct, spec.always_green, opacity, is_dead);
    if (dim_hp) {
        color_rgba[0] *= 0.5f;
        color_rgba[1] *= 0.5f;
        color_rgba[2] *= 0.5f;
        color_hex = HalveHexBrightness(color_hex);
    }

    const float thickness = std::max(2.0f, diameter * kThicknessScale);
    const CounterLabelMode label_mode = ParseLabelMode(element.label);
    const bool is_center = (label_mode == CounterLabelMode::Center);
    const bool is_center_logo = (label_mode == CounterLabelMode::CenterLogo);
    const bool is_left_logo = (label_mode == CounterLabelMode::LeftLogo);
    const bool value_in_circle = is_center || is_left_logo;

    std::string text_str;
    if (label_mode == CounterLabelMode::RightFull) {
        text_str = std::to_string(spec.current) + "/" + std::to_string(spec.max);
    } else if (!is_center_logo) {
        text_str = std::to_string(spec.current);
    }

    float font_size_px = 0.0f;
    if (value_in_circle) {
        const float inner_r = std::max(0.0f, diameter * 0.5f - thickness);
        const float safe_r = std::max(
            1.0f, inner_r * kCenterInnerRadiusRatio - kCenterOutlineMarginPx);
        const float unit_w =
            FontRenderer::MeasureText(text_str, element.font, 100.0f) / 100.0f;
        const float diag_factor = std::sqrt(unit_w * unit_w + 1.0f);
        font_size_px = std::max(1.0f, (2.0f * safe_r) / diag_factor);
    } else if (!is_center_logo) {
        font_size_px = RichTextLayout::ComputePixelFontSize(
            element.font_size > 0.0f ? element.font_size : 18.0f,
            window_height);
    }

    const float spacing = diameter * kSpacingScale;
    const float icon_size = diameter * kIconScale;
    const bool has_left_icon = is_left_logo && !spec.icon_asset.empty();
    const float text_w = is_center_logo
        ? 0.0f
        : FontRenderer::MeasureText(text_str, element.font, font_size_px);
    float total_w = diameter;
    if (has_left_icon) {
        total_w = icon_size + spacing + diameter;
    } else if (!value_in_circle && !is_center_logo) {
        total_w = diameter + spacing + text_w;
    }

    float start_x = pixel_rect[0];
    if (element.alignment == "center") {
        start_x += std::max(0.0f, (pixel_rect[2] - total_w) * 0.5f);
    } else if (element.alignment == "right") {
        start_x += std::max(0.0f, pixel_rect[2] - total_w);
    }

    const float circle_x = has_left_icon
        ? (start_x + icon_size + spacing)
        : start_x;

    float circle_y = pixel_rect[1];
    if (element.vertical_alignment == "bottom") {
        circle_y += std::max(0.0f, pixel_rect[3] - diameter);
    } else if (element.vertical_alignment != "top") {
        circle_y += std::max(0.0f, (pixel_rect[3] - diameter) * 0.5f);
    }

    const std::array<float, 4> circle_rect{
        circle_x, circle_y, diameter, diameter};

    for (const auto& seg :
         ComputeArcSegments(pct, spec.max, spec.indicator_interval)) {
        RenderCommand arc_cmd;
        arc_cmd.type = RenderCommand::Type::Arc;
        arc_cmd.pixel_rect = circle_rect;
        arc_cmd.color_rgba = color_rgba;
        arc_cmd.arc_start_deg = seg.start_deg;
        arc_cmd.arc_end_deg = seg.end_deg;
        arc_cmd.arc_thickness_px = thickness;
        batch.commands.push_back(arc_cmd);
    }

    if (!is_center && !spec.icon_asset.empty()) {
        const float icon_x = is_left_logo
            ? start_x
            : (circle_x + (diameter - icon_size) * 0.5f);
        RenderCommand icon_cmd;
        icon_cmd.type = RenderCommand::Type::TexturedQuad;
        icon_cmd.pixel_rect = {
            icon_x,
            circle_y + (diameter - icon_size) * 0.5f,
            icon_size,
            icon_size
        };
        icon_cmd.texture_asset = spec.icon_asset;
        icon_cmd.opacity = opacity;
        icon_cmd.fit = "scale";
        icon_cmd.color_rgba = ComputeCircleIconColor(
            element, team_color, color_rgba, is_dead);
        if (dim_hp) {
            icon_cmd.color_rgba[0] *= 0.5f;
            icon_cmd.color_rgba[1] *= 0.5f;
            icon_cmd.color_rgba[2] *= 0.5f;
        }
        batch.commands.push_back(icon_cmd);
    }

    if (is_center_logo) {
        return;
    }

    RenderCommand text_cmd;
    text_cmd.type = RenderCommand::Type::Text;
    if (value_in_circle) {
        text_cmd.pixel_rect = circle_rect;
        text_cmd.alignment = "center";
    } else {
        text_cmd.pixel_rect = {
            circle_x + diameter + spacing,
            circle_y,
            text_w,
            diameter
        };
        text_cmd.alignment = "left";
    }
    text_cmd.text = text_str;
    text_cmd.font = element.font;
    text_cmd.hex_color = color_hex;
    text_cmd.font_size_px = font_size_px;
    text_cmd.vertical_alignment = "middle";
    text_cmd.black_outline = true;
    text_cmd.outline_alpha = element.text_border_alpha.value_or(1.0f);
    text_cmd.outline_size_px = element.text_border_size.value_or(-1.0f);
    text_cmd.opacity = opacity;
    batch.commands.push_back(text_cmd);
}

}  // namespace live_renderer
