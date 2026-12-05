/**
 * @file game_momentum_component.cpp
 * @brief Implementation of GameMomentumComponent.
 */

#include "live_renderer/components/game_momentum_component.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <string>
#include <vector>
#include "live_renderer/components/game_timer_element.hpp"
#include "live_renderer/components/scorecard_helper.hpp"

namespace live_renderer {

namespace {

std::string ToLowerTrim(std::string_view input) {
    std::string out;
    out.reserve(input.size());
    for (unsigned char ch : input) {
        if (!std::isspace(ch)) {
            out.push_back(static_cast<char>(std::tolower(ch)));
        }
    }
    return out;
}

void ResolveTeamColors(
    const GameStateSnapshot& state,
    std::string& out_team1_rgb,
    std::string& out_team2_rgb) {
    out_team1_rgb = "#ff0000";
    out_team2_rgb = "#0000ff";

    auto it1 = state.teams.find(1);
    auto it2 = state.teams.find(2);
    if (it1 != state.teams.end() && it2 != state.teams.end()) {
        if (!it1->second.rgb.empty()) out_team1_rgb = it1->second.rgb;
        if (!it2->second.rgb.empty()) out_team2_rgb = it2->second.rgb;
        return;
    }

    if (state.teams.empty()) return;
    std::vector<int> ids;
    ids.reserve(state.teams.size());
    for (const auto& [id, _] : state.teams) {
        ids.push_back(id);
    }
    std::sort(ids.begin(), ids.end());
    if (!ids.empty()) {
        const auto& t1 = state.teams.at(ids[0]);
        if (!t1.rgb.empty()) out_team1_rgb = t1.rgb;
    }
    if (ids.size() >= 2) {
        const auto& t2 = state.teams.at(ids[1]);
        if (!t2.rgb.empty()) out_team2_rgb = t2.rgb;
    }
}

}  // namespace

MomentumScale GameMomentumComponent::ParseScale(std::string_view scale_str) {
    if (ToLowerTrim(scale_str) == "logarithmic") {
        return MomentumScale::Logarithmic;
    }
    return MomentumScale::Linear;
}

float GameMomentumComponent::ComputeNormalizedHeight(
    int score_diff,
    int max_diff,
    MomentumScale scale) {
    const float abs_diff = std::abs(static_cast<float>(score_diff));
    const float denom = std::max(1.0f, static_cast<float>(max_diff));
    if (scale == MomentumScale::Logarithmic) {
        return std::clamp(
            std::log1p(abs_diff) / std::log1p(denom), 0.0f, 1.0f);
    }
    return std::clamp(abs_diff / denom, 0.0f, 1.0f);
}

void GameMomentumComponent::GenerateCommands(
    const ElementConfig& element,
    const GameStateSnapshot& state,
    const std::array<float, 4>& pixel_rect,
    int64_t current_steady_ms,
    RenderBatch& batch) {
    const float x0 = pixel_rect[0];
    const float y0 = pixel_rect[1];
    const float width = pixel_rect[2];
    const float height = pixel_rect[3];
    if (width <= 0.0f || height <= 0.0f) {
        return;
    }

    const int64_t total_game_ms = std::max<int64_t>(
        1, static_cast<int64_t>(state.max_game_length_seconds) * 1000);
    const int64_t elapsed_ms = std::clamp<int64_t>(
        GameTimerElement::ComputeElapsedMs(state, current_steady_ms),
        0,
        total_game_ms);

    const int max_cols = static_cast<int>(std::ceil(width));
    const int num_cols = std::clamp(
        static_cast<int>(std::floor(
            (static_cast<double>(elapsed_ms) /
             static_cast<double>(total_game_ms)) *
            static_cast<double>(width))),
        0,
        max_cols);
    if (num_cols <= 0) {
        return;
    }

    constexpr const char* kTiedGrayHex = "#808080";
    std::string team1_rgb;
    std::string team2_rgb;
    ResolveTeamColors(state, team1_rgb, team2_rgb);
    const std::string tied_rgb = kTiedGrayHex;

    const float opacity = std::clamp(element.opacity, 0.0f, 1.0f);
    auto make_rgba = [opacity](const std::string& hex) {
        auto rgba = ScorecardHelper::ParseHexColor(hex, 1.0f);
        rgba[3] *= opacity;
        return rgba;
    };
    const auto team1_rgba = make_rgba(team1_rgb);
    const auto team2_rgba = make_rgba(team2_rgb);
    const auto tied_rgba = make_rgba(tied_rgb);

    const float top_y = y0;
    const float bottom_y = y0 + height;
    const float mid_y = y0 + height * 0.5f;
    const float half_h = height * 0.5f;
    const float center_top = std::max(top_y, mid_y - 0.5f);
    const float center_bottom = std::min(bottom_y, mid_y + 0.5f);
    const MomentumScale scale = ParseScale(element.momentum_scale);
    const int max_diff = std::max(1, element.momentum_max_diff);

    const auto& history = state.momentum_history;
    size_t hist_idx = 0;

    bool has_pending = false;
    RenderCommand pending;

    for (int px = 0; px < num_cols; ++px) {
        const double frac =
            (static_cast<double>(px) + 0.5) / static_cast<double>(width);
        const int64_t t_ms = static_cast<int64_t>(
            frac * static_cast<double>(total_game_ms));

        while (hist_idx + 1 < history.size() &&
               history[hist_idx + 1].time_ms <= t_ms) {
            ++hist_idx;
        }

        int diff = 0;
        if (!history.empty() && history[hist_idx].time_ms <= t_ms) {
            diff = history[hist_idx].score_diff;
        }

        float bar_top = center_top;
        float bar_bottom = center_bottom;
        const std::string* color_ptr = &tied_rgb;
        const std::array<float, 4>* rgba_ptr = &tied_rgba;

        if (diff > 0) {
            const float norm = ComputeNormalizedHeight(diff, max_diff, scale);
            bar_top = std::max(
                top_y, std::min(center_top, mid_y - norm * half_h));
            bar_bottom = center_bottom;
            color_ptr = &team1_rgb;
            rgba_ptr = &team1_rgba;
        } else if (diff < 0) {
            const float norm = ComputeNormalizedHeight(diff, max_diff, scale);
            bar_top = center_top;
            bar_bottom = std::min(
                bottom_y, std::max(center_bottom, mid_y + norm * half_h));
            color_ptr = &team2_rgb;
            rgba_ptr = &team2_rgba;
        }

        const float bar_y = bar_top;
        const float bar_h = bar_bottom - bar_top;

        const float col_x = x0 + static_cast<float>(px);
        const float col_w = std::min(1.0f, (x0 + width) - col_x);
        if (col_w <= 0.0f) {
            continue;
        }

        if (has_pending &&
            std::abs(pending.pixel_rect[1] - bar_y) < 0.001f &&
            std::abs(pending.pixel_rect[3] - bar_h) < 0.001f &&
            pending.hex_color == *color_ptr) {
            pending.pixel_rect[2] += col_w;
        } else {
            if (has_pending) {
                batch.commands.push_back(pending);
            }
            pending = RenderCommand{};
            pending.type = RenderCommand::Type::SolidQuad;
            pending.pixel_rect = {col_x, bar_y, col_w, bar_h};
            pending.hex_color = *color_ptr;
            pending.color_rgba = *rgba_ptr;
            pending.opacity = opacity;
            has_pending = true;
        }
    }

    if (has_pending) {
        batch.commands.push_back(pending);
    }
}

}  // namespace live_renderer
