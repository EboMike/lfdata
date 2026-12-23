#include "live_renderer/windows/element_property_inspector.hpp"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <iomanip>
#include <sstream>
#include <vector>
#include <imgui.h>
#include "live_renderer/components/counter_component.hpp"
#include "live_renderer/components/game_momentum_component.hpp"
#include "live_renderer/components/scorecard_helper.hpp"
#include "live_renderer/config/map_definition.hpp"
#include "live_renderer/widgets/file_dialog.hpp"
#include "live_renderer/widgets/font_dialog.hpp"
#include "live_renderer/widgets/slider_float_with_input.hpp"
#include "live_renderer/windows/main_control_window.hpp"

namespace live_renderer {

namespace {

const char* const kAlignments[] = {"left", "center", "right"};
const char* const kVerticalAlignments[] = {"top", "middle", "bottom"};
const char* const kOrientations[] = {"vertical", "horizontal"};
const char* const kSortOrderValues[] = {"ranking", "index", "role"};
const char* const kSortOrderLabels[] = {"Ranking", "Index", "By Role"};
const char* const kFitModes[] = {"stretch", "scale", "crop"};
const char* const kAliasingModes[] = {"trilinear", "bilinear", "nearest"};
const char* const kAliasingLabels[] = {
    "Trilinear (High Quality)",
    "Bilinear",
    "Nearest (Pixelated)",
};

int AliasingIndex(const std::string& aliasing) {
    if (aliasing == "bilinear") return 1;
    if (aliasing == "nearest") return 2;
    return 0;
}

template <typename FitConfig>
void RenderFitAndZoomControls(
    FitConfig& cfg,
    const char* fit_label,
    const std::string& id_suffix) {
    int fit_idx = 0;
    if (cfg.fit == "scale") fit_idx = 1;
    else if (cfg.fit == "crop") fit_idx = 2;
    if (ImGui::Combo(
            fit_label, &fit_idx, kFitModes, IM_ARRAYSIZE(kFitModes))) {
        cfg.fit = kFitModes[fit_idx];
    }

    if (cfg.fit == "crop") {
        std::string zoom_label = std::string("Zoom") + id_suffix;
        ImGui::DragFloat(
            zoom_label.c_str(), &cfg.zoom, 0.05f, 1.0f, 10.0f, "%.2fx");
        if (cfg.zoom < 1.0f) {
            cfg.zoom = 1.0f;
        }

        std::string ax_label = std::string("Zoom Anchor X") + id_suffix;
        ImGui::SliderFloat(
            ax_label.c_str(), &cfg.zoom_anchor_x, 0.0f, 1.0f, "%.2f");

        std::string ay_label = std::string("Zoom Anchor Y") + id_suffix;
        ImGui::SliderFloat(
            ay_label.c_str(), &cfg.zoom_anchor_y, 0.0f, 1.0f, "%.2f");
    }
}

bool IsPlayerTextElementType(const std::string& type) {
    return type.rfind("player_", 0) == 0 ||
        type.rfind("missile", 0) == 0 ||
        type.rfind("nuke", 0) == 0 ||
        type == "medic_hits_string";
}

bool IsTextualElementType(const std::string& type) {
    return type == "user_text" ||
        type == "team_name" ||
        type == "team_score" ||
        type == "team_point_diff" ||
        type == "game_timer" ||
        type == "event_scroller" ||
        type == "important_game_messages" ||
        type == "messages_display" ||
        IsPlayerTextElementType(type) ||
        type.rfind("competition_", 0) == 0 ||
        type.rfind("next_scheduled_game_", 0) == 0;
}

bool RenderInfoIconButton(const char* id, float size) {
    const bool clicked = ImGui::Button(id, ImVec2(size, size));
    const ImVec2 min_pos = ImGui::GetItemRectMin();
    const ImVec2 max_pos = ImGui::GetItemRectMax();
    const ImVec2 center(
        (min_pos.x + max_pos.x) * 0.5f,
        (min_pos.y + max_pos.y) * 0.5f);
    const float radius = size * 0.34f;
    const ImU32 color = ImGui::GetColorU32(ImGuiCol_Text);
    ImDrawList* draw_list = ImGui::GetWindowDrawList();
    draw_list->AddCircle(center, radius, color, 24, 1.5f);

    const float dot_y = center.y - radius * 0.42f;
    draw_list->AddCircleFilled(
        ImVec2(center.x, dot_y), std::max(1.2f, size * 0.06f), color);
    draw_list->AddLine(
        ImVec2(center.x, center.y - radius * 0.12f),
        ImVec2(center.x, center.y + radius * 0.52f),
        color,
        1.5f);
    return clicked;
}

}  // namespace

void ElementPropertyInspector::ParseHexToRgba(
    const std::string& hex,
    float rgba[4]) {
    rgba[0] = 1.0f;
    rgba[1] = 1.0f;
    rgba[2] = 1.0f;
    rgba[3] = 1.0f;
    if (hex.size() >= 7 && hex[0] == '#') {
        try {
            int r = std::stoi(hex.substr(1, 2), nullptr, 16);
            int g = std::stoi(hex.substr(3, 2), nullptr, 16);
            int b = std::stoi(hex.substr(5, 2), nullptr, 16);
            rgba[0] = r / 255.0f;
            rgba[1] = g / 255.0f;
            rgba[2] = b / 255.0f;
            if (hex.size() >= 9) {
                int a = std::stoi(hex.substr(7, 2), nullptr, 16);
                rgba[3] = a / 255.0f;
            }
        } catch (...) {}
    }
}

std::string ElementPropertyInspector::RgbaToHex(const float rgba[4]) {
    char buf[16];
    int r = std::clamp(static_cast<int>(rgba[0] * 255.0f + 0.5f), 0, 255);
    int g = std::clamp(static_cast<int>(rgba[1] * 255.0f + 0.5f), 0, 255);
    int b = std::clamp(static_cast<int>(rgba[2] * 255.0f + 0.5f), 0, 255);
    int a = std::clamp(static_cast<int>(rgba[3] * 255.0f + 0.5f), 0, 255);
    if (a < 255) {
        std::snprintf(buf, sizeof(buf), "#%02x%02x%02x%02x", r, g, b, a);
    } else {
        std::snprintf(buf, sizeof(buf), "#%02x%02x%02x", r, g, b);
    }
    return std::string(buf);
}

void ElementPropertyInspector::Render(
    ElementConfig& element,
    const UIConfig& ui_config,
    const Callbacks& callbacks,
    const std::vector<FeedConfig>& feeds,
    int active_window_index,
    int selected_count,
    int active_scene_id) {
    RenderHeaderAndActions(element, callbacks, selected_count);
    ImGui::Spacing();
    RenderGeometryControls(element);
    ImGui::Spacing();
    RenderBorderControls(element);
    ImGui::Spacing();
    RenderCounterControls(element);
    ImGui::Spacing();
    RenderMomentumControls(element);
    ImGui::Spacing();
    RenderTextControls(element, ui_config);
    ImGui::Spacing();
    RenderImageControls(element);
    ImGui::Spacing();
    RenderDowntimeBarControls(element);
    RenderPlayerHudBorderControls(element);
    ImGui::Spacing();
    RenderMovieControls(element);
    ImGui::Spacing();
    RenderFeedControls(element, feeds);
    ImGui::Spacing();
    RenderMapControls(element, ui_config, active_window_index, active_scene_id);
    ImGui::Spacing();
    RenderScorecardControls(element, ui_config);
    ImGui::Spacing();
    RenderPlayerHudControls(
        element, ui_config, feeds, active_window_index, active_scene_id);
    ImGui::Spacing();
    RenderBackgroundControls(element);
    ImGui::Spacing();
    RenderScrollerControls(element);
    ImGui::Spacing();
    RenderMessagesDisplayControls(element);
    ImGui::Spacing();
    RenderPlayerProfileEffectsControls(element);
}

void ElementPropertyInspector::RenderMulti(
    const std::vector<ElementConfig*>& elements,
    ElementConfig* primary,
    const UIConfig& ui_config,
    const Callbacks& callbacks,
    const std::vector<FeedConfig>& feeds,
    int active_window_index,
    int active_scene_id) {
    if (elements.empty()) {
        return;
    }
    ElementConfig* active_primary = primary ? primary : elements.front();
    if (!active_primary) {
        return;
    }
    if (elements.size() == 1) {
        Render(
            *active_primary,
            ui_config,
            callbacks,
            feeds,
            active_window_index,
            1,
            active_scene_id);
        return;
    }

    const ElementConfig before = *active_primary;
    Render(
        *active_primary,
        ui_config,
        callbacks,
        feeds,
        active_window_index,
        static_cast<int>(elements.size()),
        active_scene_id);
    ApplyChangedElementFields(before, *active_primary, elements);
    ImGui::Spacing();
    RenderGroupTranslationControls(elements);
}

void ElementPropertyInspector::ApplyChangedElementFields(
    const ElementConfig& before,
    const ElementConfig& after,
    const std::vector<ElementConfig*>& targets) {
    auto apply_insets = [&](const InsetsConfig& b,
                            const InsetsConfig& a,
                            InsetsConfig ElementConfig::* member) {
        if (a.left != b.left) {
            for (ElementConfig* t : targets) {
                if (t) (t->*member).left = a.left;
            }
        }
        if (a.right != b.right) {
            for (ElementConfig* t : targets) {
                if (t) (t->*member).right = a.right;
            }
        }
        if (a.up != b.up) {
            for (ElementConfig* t : targets) {
                if (t) (t->*member).up = a.up;
            }
        }
        if (a.down != b.down) {
            for (ElementConfig* t : targets) {
                if (t) (t->*member).down = a.down;
            }
        }
    };

    auto apply_bg = [&](const BackgroundConfig& b,
                        const BackgroundConfig& a,
                        BackgroundConfig ElementConfig::* member) {
        if (a.enabled != b.enabled) {
            for (ElementConfig* t : targets) {
                if (t) (t->*member).enabled = a.enabled;
            }
        }
        if (a.color != b.color) {
            for (ElementConfig* t : targets) {
                if (t) (t->*member).color = a.color;
            }
        }
        if (a.image_file != b.image_file) {
            for (ElementConfig* t : targets) {
                if (t) (t->*member).image_file = a.image_file;
            }
        }
        if (a.movie_file != b.movie_file) {
            for (ElementConfig* t : targets) {
                if (t) (t->*member).movie_file = a.movie_file;
            }
        }
        if (a.fit != b.fit) {
            for (ElementConfig* t : targets) {
                if (t) (t->*member).fit = a.fit;
            }
        }
        if (a.zoom != b.zoom) {
            for (ElementConfig* t : targets) {
                if (t) (t->*member).zoom = a.zoom;
            }
        }
        if (a.zoom_anchor_x != b.zoom_anchor_x) {
            for (ElementConfig* t : targets) {
                if (t) (t->*member).zoom_anchor_x = a.zoom_anchor_x;
            }
        }
        if (a.zoom_anchor_y != b.zoom_anchor_y) {
            for (ElementConfig* t : targets) {
                if (t) (t->*member).zoom_anchor_y = a.zoom_anchor_y;
            }
        }
        if (a.aliasing != b.aliasing) {
            for (ElementConfig* t : targets) {
                if (t) (t->*member).aliasing = a.aliasing;
            }
        }
        if (a.playback_speed != b.playback_speed) {
            for (ElementConfig* t : targets) {
                if (t) (t->*member).playback_speed = a.playback_speed;
            }
        }
        if (a.tint_team_color != b.tint_team_color) {
            for (ElementConfig* t : targets) {
                if (t) (t->*member).tint_team_color = a.tint_team_color;
            }
        }
        if (a.opacity != b.opacity) {
            for (ElementConfig* t : targets) {
                if (t) (t->*member).opacity = a.opacity;
            }
        }
        if (a.corner_radius != b.corner_radius) {
            for (ElementConfig* t : targets) {
                if (t) (t->*member).corner_radius = a.corner_radius;
            }
        }
    };

    #define APPLY_IF_CHANGED(field)                                        \
        if (after.field != before.field) {                                 \
            for (ElementConfig* t : targets) {                             \
                if (t) t->field = after.field;                             \
            }                                                              \
        }

    APPLY_IF_CHANGED(name);
    APPLY_IF_CHANGED(rect[0]);
    APPLY_IF_CHANGED(rect[1]);
    APPLY_IF_CHANGED(rect[2]);
    APPLY_IF_CHANGED(rect[3]);
    apply_insets(before.padding, after.padding, &ElementConfig::padding);
    apply_insets(before.margin, after.margin, &ElementConfig::margin);
    APPLY_IF_CHANGED(border.color);
    APPLY_IF_CHANGED(border.thickness);
    APPLY_IF_CHANGED(border.hardness);
    APPLY_IF_CHANGED(border.roundness);
    APPLY_IF_CHANGED(border.tint_team_color);
    APPLY_IF_CHANGED(z_position);
    APPLY_IF_CHANGED(text);
    APPLY_IF_CHANGED(font);
    APPLY_IF_CHANGED(color);
    APPLY_IF_CHANGED(font_size);
    APPLY_IF_CHANGED(text_border_alpha);
    APPLY_IF_CHANGED(text_border_size);
    APPLY_IF_CHANGED(text_tint_team_color);
    APPLY_IF_CHANGED(alignment);
    APPLY_IF_CHANGED(vertical_alignment);
    APPLY_IF_CHANGED(timer_mode);
    APPLY_IF_CHANGED(render_mode);
    APPLY_IF_CHANGED(label);
    APPLY_IF_CHANGED(tick_full_image);
    APPLY_IF_CHANGED(tick_empty_image);
    APPLY_IF_CHANGED(tick_minimum);
    APPLY_IF_CHANGED(tick_maximum);
    APPLY_IF_CHANGED(tick_frequency);
    APPLY_IF_CHANGED(tick_scale);
    APPLY_IF_CHANGED(image_file);
    APPLY_IF_CHANGED(movie_file);
    APPLY_IF_CHANGED(feed_name);
    APPLY_IF_CHANGED(feed_element_name);
    APPLY_IF_CHANGED(feed_container_name);
    APPLY_IF_CHANGED(fit);
    APPLY_IF_CHANGED(zoom);
    APPLY_IF_CHANGED(zoom_anchor_x);
    APPLY_IF_CHANGED(zoom_anchor_y);
    APPLY_IF_CHANGED(aliasing);
    APPLY_IF_CHANGED(playback_speed);
    APPLY_IF_CHANGED(tint_team_color);
    APPLY_IF_CHANGED(opacity);
    APPLY_IF_CHANGED(tilt);
    APPLY_IF_CHANGED(orientation);
    APPLY_IF_CHANGED(sort_order);
    APPLY_IF_CHANGED(add_totals);
    APPLY_IF_CHANGED(team_index);
    APPLY_IF_CHANGED(row_template_id);
    APPLY_IF_CHANGED(header_template_id);
    APPLY_IF_CHANGED(player_profile_template_id);
    APPLY_IF_CHANGED(player_hud_template_id);
    APPLY_IF_CHANGED(focus_player_index);
    APPLY_IF_CHANGED(change_animation);
    APPLY_IF_CHANGED(animation_duration);
    APPLY_IF_CHANGED(player_change_animation);
    APPLY_IF_CHANGED(player_animation_duration);
    APPLY_IF_CHANGED(team_change_animation);
    APPLY_IF_CHANGED(team_animation_duration);
    APPLY_IF_CHANGED(vertical_spacing);
    APPLY_IF_CHANGED(lines);
    APPLY_IF_CHANGED(display_time);
    APPLY_IF_CHANGED(fadeout_time);
    apply_bg(before.background, after.background, &ElementConfig::background);
    apply_bg(
        before.team_background,
        after.team_background,
        &ElementConfig::team_background);
    APPLY_IF_CHANGED(shake_on_down.duration);
    APPLY_IF_CHANGED(shake_on_down.strength);
    APPLY_IF_CHANGED(dim_while_down);
    APPLY_IF_CHANGED(momentum_max_diff);
    APPLY_IF_CHANGED(momentum_scale);
    APPLY_IF_CHANGED(map_definition_file);
    APPLY_IF_CHANGED(map_image_name);
    APPLY_IF_CHANGED(border_duration_hp_s);
    APPLY_IF_CHANGED(border_duration_down_s);
    APPLY_IF_CHANGED(border_max_scale);
    APPLY_IF_CHANGED(border_color_zapped_hp);
    APPLY_IF_CHANGED(border_color_resupplied);
    APPLY_IF_CHANGED(border_color_other);
    APPLY_IF_CHANGED(border_color_penalty);
    APPLY_IF_CHANGED(border_color_ball_carrier);
    APPLY_IF_CHANGED(border_ball_pulse_speed);

    #undef APPLY_IF_CHANGED
}

void ElementPropertyInspector::ApplyGroupOffset(
    const std::vector<ElementConfig*>& elements,
    float dx,
    float dy) {
    for (ElementConfig* el : elements) {
        if (!el) continue;
        el->rect[0] += dx;
        el->rect[1] += dy;
    }
}

namespace {

std::vector<ElementConfig*> CollectSortedElements(
    const std::vector<ElementConfig*>& elements,
    int axis_index) {
    std::vector<ElementConfig*> sorted;
    sorted.reserve(elements.size());
    for (ElementConfig* el : elements) {
        if (el) {
            sorted.push_back(el);
        }
    }
    std::sort(
        sorted.begin(),
        sorted.end(),
        [axis_index](const ElementConfig* a, const ElementConfig* b) {
            return a->rect[axis_index] < b->rect[axis_index];
        });
    return sorted;
}

bool HasOverlapAlongAxis(
    const std::vector<ElementConfig*>& sorted,
    int pos_index,
    int size_index) {
    constexpr float kEpsilon = 1e-6f;
    for (size_t i = 0; i + 1 < sorted.size(); ++i) {
        const float end_i =
            sorted[i]->rect[pos_index] + sorted[i]->rect[size_index];
        const float start_next = sorted[i + 1]->rect[pos_index];
        if (end_i > start_next + kEpsilon) {
            return true;
        }
    }
    return false;
}

bool DistributeAlongAxis(
    const std::vector<ElementConfig*>& elements,
    int pos_index,
    int size_index) {
    auto sorted = CollectSortedElements(elements, pos_index);
    if (sorted.size() < 2 ||
        HasOverlapAlongAxis(sorted, pos_index, size_index)) {
        return false;
    }

    const float min_start = sorted.front()->rect[pos_index];
    const float max_end =
        sorted.back()->rect[pos_index] + sorted.back()->rect[size_index];
    float total_size = 0.0f;
    for (const ElementConfig* el : sorted) {
        total_size += el->rect[size_index];
    }
    const float gap =
        (max_end - min_start - total_size) /
        static_cast<float>(sorted.size() - 1);

    float cursor = min_start;
    for (ElementConfig* el : sorted) {
        el->rect[pos_index] = cursor;
        cursor += el->rect[size_index] + gap;
    }
    return true;
}

}  // namespace

bool ElementPropertyInspector::CanDistributeAlongX(
    const std::vector<ElementConfig*>& elements) {
    auto sorted = CollectSortedElements(elements, 0);
    return sorted.size() >= 2 && !HasOverlapAlongAxis(sorted, 0, 2);
}

bool ElementPropertyInspector::CanDistributeAlongY(
    const std::vector<ElementConfig*>& elements) {
    auto sorted = CollectSortedElements(elements, 1);
    return sorted.size() >= 2 && !HasOverlapAlongAxis(sorted, 1, 3);
}

bool ElementPropertyInspector::DistributeAlongX(
    const std::vector<ElementConfig*>& elements) {
    return DistributeAlongAxis(elements, 0, 2);
}

bool ElementPropertyInspector::DistributeAlongY(
    const std::vector<ElementConfig*>& elements) {
    return DistributeAlongAxis(elements, 1, 3);
}

void ElementPropertyInspector::RenderGroupTranslationControls(
    const std::vector<ElementConfig*>& elements) {
    if (elements.size() < 2) {
        return;
    }
    if (ImGui::CollapsingHeader(
            "Group Translation", ImGuiTreeNodeFlags_DefaultOpen)) {
        const bool x_entered = ImGui::InputFloat(
            "X offset##group_x_offset",
            &group_x_offset_,
            0.0f,
            0.0f,
            "%.3f",
            ImGuiInputTextFlags_EnterReturnsTrue);
        if ((x_entered || ImGui::IsItemDeactivatedAfterEdit()) &&
            group_x_offset_ != 0.0f) {
            ApplyGroupOffset(elements, group_x_offset_, 0.0f);
            group_x_offset_ = 0.0f;
        }

        const bool y_entered = ImGui::InputFloat(
            "Y offset##group_y_offset",
            &group_y_offset_,
            0.0f,
            0.0f,
            "%.3f",
            ImGuiInputTextFlags_EnterReturnsTrue);
        if ((y_entered || ImGui::IsItemDeactivatedAfterEdit()) &&
            group_y_offset_ != 0.0f) {
            ApplyGroupOffset(elements, 0.0f, group_y_offset_);
            group_y_offset_ = 0.0f;
        }

        const bool can_dist_x = CanDistributeAlongX(elements);
        if (!can_dist_x) {
            ImGui::BeginDisabled();
        }
        if (ImGui::Button("Distribute along X##group_dist_x")) {
            DistributeAlongX(elements);
        }
        if (!can_dist_x) {
            ImGui::EndDisabled();
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
                ImGui::SetTooltip("Selected elements overlap horizontally");
            }
        }

        ImGui::SameLine();

        const bool can_dist_y = CanDistributeAlongY(elements);
        if (!can_dist_y) {
            ImGui::BeginDisabled();
        }
        if (ImGui::Button("Distribute along Y##group_dist_y")) {
            DistributeAlongY(elements);
        }
        if (!can_dist_y) {
            ImGui::EndDisabled();
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
                ImGui::SetTooltip("Selected elements overlap vertically");
            }
        }
    }
}

void ElementPropertyInspector::RenderHeaderAndActions(
    const ElementConfig& element,
    const Callbacks& callbacks,
    int selected_count) {
    if (selected_count > 1) {
        ImGui::TextColored(
            ImVec4(0.35f, 0.85f, 1.0f, 1.0f),
            "Element Properties: [%s] (%d selected)",
            element.type.c_str(),
            selected_count);
    } else {
        ImGui::TextColored(
            ImVec4(0.35f, 0.85f, 1.0f, 1.0f),
            "Element Properties: [%s]",
            element.type.c_str());
    }
    ImGui::SameLine();

    if (ImGui::Button("Move Up##elem")) {
        if (callbacks.on_move_up) callbacks.on_move_up();
    }
    ImGui::SameLine();
    if (ImGui::Button("Move Down##elem")) {
        if (callbacks.on_move_down) callbacks.on_move_down();
    }
    ImGui::SameLine();

    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.70f, 0.20f, 0.20f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.85f, 0.25f, 0.25f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.55f, 0.15f, 0.15f, 1.0f));
    if (ImGui::Button("Delete Element##elem")) {
        if (callbacks.on_delete) callbacks.on_delete();
    }
    ImGui::PopStyleColor(3);
}

void ElementPropertyInspector::RenderGeometryControls(
    ElementConfig& element) {
    if (ImGui::CollapsingHeader(
            "Geometry / Bounds (0.0 to 1.0)",
            ImGuiTreeNodeFlags_DefaultOpen)) {
        char name_buf[256]{};
        std::snprintf(name_buf, sizeof(name_buf), "%s", element.name.c_str());
        if (ImGui::InputText(
                "Element Name##elem_name", name_buf, sizeof(name_buf))) {
            element.name = name_buf;
        }

        float x = element.rect[0];
        float y = element.rect[1];
        float w = element.rect[2];
        float h = element.rect[3];

        bool changed = false;
        changed |= ImGui::DragFloat(
            "X (rel)", &x, 0.005f, 0.0f, 0.0f, "%.3f");
        changed |= ImGui::DragFloat(
            "Y (rel)", &y, 0.005f, 0.0f, 0.0f, "%.3f");
        changed |= ImGui::DragFloat(
            "Width (rel)", &w, 0.005f, 0.001f, 0.0f, "%.3f");
        changed |= ImGui::DragFloat(
            "Height (rel)", &h, 0.005f, 0.001f, 0.0f, "%.3f");

        if (changed) {
            element.rect[0] = x;
            element.rect[1] = y;
            element.rect[2] = std::max(0.001f, w);
            element.rect[3] = std::max(0.001f, h);
        }

        ImGui::InputInt("Z Position (Order)", &element.z_position);

        RenderPaddingAndMarginControls(
            element.padding, element.margin, "");
    }
}

void ElementPropertyInspector::RenderPaddingAndMarginControls(
    InsetsConfig& padding,
    InsetsConfig& margin,
    const char* id_suffix) {
    ImGui::SeparatorText("Padding (Relative)");
    ImGui::DragFloat(
        (std::string("Pad Left##pad_l") + id_suffix).c_str(),
        &padding.left, 0.002f, 0.0f, 1.0f, "%.3f");
    ImGui::DragFloat(
        (std::string("Pad Right##pad_r") + id_suffix).c_str(),
        &padding.right, 0.002f, 0.0f, 1.0f, "%.3f");
    ImGui::DragFloat(
        (std::string("Pad Up##pad_u") + id_suffix).c_str(),
        &padding.up, 0.002f, 0.0f, 1.0f, "%.3f");
    ImGui::DragFloat(
        (std::string("Pad Down##pad_d") + id_suffix).c_str(),
        &padding.down, 0.002f, 0.0f, 1.0f, "%.3f");
    padding.left = std::max(0.0f, padding.left);
    padding.right = std::max(0.0f, padding.right);
    padding.up = std::max(0.0f, padding.up);
    padding.down = std::max(0.0f, padding.down);

    ImGui::SeparatorText("Margin (Relative)");
    ImGui::DragFloat(
        (std::string("Margin Left##mar_l") + id_suffix).c_str(),
        &margin.left, 0.002f, 0.0f, 1.0f, "%.3f");
    ImGui::DragFloat(
        (std::string("Margin Right##mar_r") + id_suffix).c_str(),
        &margin.right, 0.002f, 0.0f, 1.0f, "%.3f");
    ImGui::DragFloat(
        (std::string("Margin Up##mar_u") + id_suffix).c_str(),
        &margin.up, 0.002f, 0.0f, 1.0f, "%.3f");
    ImGui::DragFloat(
        (std::string("Margin Down##mar_d") + id_suffix).c_str(),
        &margin.down, 0.002f, 0.0f, 1.0f, "%.3f");
    margin.left = std::max(0.0f, margin.left);
    margin.right = std::max(0.0f, margin.right);
    margin.up = std::max(0.0f, margin.up);
    margin.down = std::max(0.0f, margin.down);
}

void ElementPropertyInspector::RenderBorderControls(ElementConfig& element) {
    RenderBorderConfigControls(element.border, "");
}

void ElementPropertyInspector::RenderColorControl(
    const char* label,
    const char* id_suffix,
    std::string& color_hex,
    bool with_alpha) {
    float rgba[4]{};
    ParseHexToRgba(color_hex, rgba);

    const std::string picker_id = std::string("##color_picker") + id_suffix;
    if (with_alpha) {
        if (ImGui::ColorEdit4(
                picker_id.c_str(),
                rgba,
                ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_AlphaBar)) {
            color_hex = RgbaToHex(rgba);
        }
    } else {
        if (ImGui::ColorEdit3(
                picker_id.c_str(),
                rgba,
                ImGuiColorEditFlags_NoInputs)) {
            rgba[3] = 1.0f;
            color_hex = RgbaToHex(rgba);
        }
    }

    ImGui::SameLine();
    char hex_buf[32]{};
    std::snprintf(hex_buf, sizeof(hex_buf), "%s", color_hex.c_str());
    ImGui::SetNextItemWidth(110.0f);
    const std::string hex_label = std::string(label) + id_suffix;
    if (ImGui::InputText(hex_label.c_str(), hex_buf, sizeof(hex_buf))) {
        color_hex = hex_buf;
    }
}

void ElementPropertyInspector::RenderBorderConfigControls(
    BorderConfig& border,
    const char* id_suffix) {
    if (ImGui::CollapsingHeader(
            (std::string("Border##hdr") + id_suffix).c_str())) {
        const std::string color_id = std::string("##border") + id_suffix;
        RenderColorControl("Color", color_id.c_str(), border.color, true);

        ImGui::DragFloat(
            (std::string("Thickness (rel)##border_thickness") + id_suffix)
                .c_str(),
            &border.thickness,
            0.001f,
            0.0f,
            1.0f,
            "%.3f");
        border.thickness = std::max(0.0f, border.thickness);

        ImGui::SliderFloat(
            (std::string("Hardness##border_hardness") + id_suffix).c_str(),
            &border.hardness,
            0.0f,
            1.0f,
            "%.2f");
        border.hardness =
            std::clamp(border.hardness, 0.0f, 1.0f);

        ImGui::DragFloat(
            (std::string("Roundness (rel)##border_roundness") + id_suffix)
                .c_str(),
            &border.roundness,
            0.002f,
            0.0f,
            1.0f,
            "%.3f");
        border.roundness = std::max(0.0f, border.roundness);

        ImGui::SliderFloat(
            (std::string("Tint Team Color##border_tint") + id_suffix).c_str(),
            &border.tint_team_color,
            0.0f,
            1.0f,
            "%.2f");
        border.tint_team_color =
            std::clamp(border.tint_team_color, 0.0f, 1.0f);
    }
}

void ElementPropertyInspector::RenderTemplateBoxControls(
    TemplateConfig& tmpl) {
    if (ImGui::CollapsingHeader("Template Padding & Margin##tmpl_pm")) {
        RenderPaddingAndMarginControls(
            tmpl.padding, tmpl.margin, "_tmpl");
    }
    RenderBorderConfigControls(tmpl.border, "_tmpl");
    RenderBackgroundSection("Background##tmpl_bg_hdr", "##tmpl_bg", tmpl.background);
}

void ElementPropertyInspector::RenderCounterControls(ElementConfig& element) {
    if (!CounterComponent::IsBoundedNumericElement(element.type)) {
        return;
    }

    if (ImGui::CollapsingHeader(
            "Counter Display", ImGuiTreeNodeFlags_DefaultOpen)) {
        static constexpr const char* const kRenderModeLabels[] = {
            "Number",
            "Circle",
            "Ticks"
        };
        static constexpr const char* const kRenderModeValues[] = {
            "number",
            "circle",
            "ticks"
        };
        int mode_idx = 0;
        if (CounterComponent::IsCircleMode(element)) {
            mode_idx = 1;
        } else if (CounterComponent::IsTicksMode(element)) {
            mode_idx = 2;
        }
        if (ImGui::Combo(
                "Render Mode",
                &mode_idx,
                kRenderModeLabels,
                IM_ARRAYSIZE(kRenderModeLabels))) {
            element.render_mode = kRenderModeValues[mode_idx];
        }

        if (CounterComponent::IsCircleMode(element)) {
            static constexpr const char* const kLabelValues[] = {
                "center",
                "center_logo",
                "left_logo",
                "right_full",
                "right_short"
            };
            const CounterLabelMode label_mode =
                CounterComponent::ParseLabelMode(element.label);
            int label_idx = 3;
            if (label_mode == CounterLabelMode::Center) {
                label_idx = 0;
            } else if (label_mode == CounterLabelMode::CenterLogo) {
                label_idx = 1;
            } else if (label_mode == CounterLabelMode::LeftLogo) {
                label_idx = 2;
            } else if (label_mode == CounterLabelMode::RightShort) {
                label_idx = 4;
            }
            if (ImGui::Combo(
                    "Label",
                    &label_idx,
                    kLabelValues,
                    IM_ARRAYSIZE(kLabelValues))) {
                element.label = kLabelValues[label_idx];
            }
        } else if (CounterComponent::IsTicksMode(element)) {
            RenderPathInputWithPicker(
                "Full Image",
                "##tick_full_img",
                "Browse...##tick_full_btn",
                element.tick_full_image,
                PathPickerKind::Image);
            RenderPathInputWithPicker(
                "Empty Image",
                "##tick_empty_img",
                "Browse...##tick_empty_btn",
                element.tick_empty_image,
                PathPickerKind::Image);

            int orient_idx = (element.orientation == "horizontal") ? 1 : 0;
            if (ImGui::Combo(
                    "Orientation##ticks",
                    &orient_idx,
                    kOrientations,
                    IM_ARRAYSIZE(kOrientations))) {
                element.orientation = kOrientations[orient_idx];
            }

            ImGui::InputInt("Minimum##ticks", &element.tick_minimum);
            ImGui::InputInt("Maximum##ticks", &element.tick_maximum);
            if (ImGui::InputInt("Tick Frequency##ticks", &element.tick_frequency)) {
                if (element.tick_frequency < 1) {
                    element.tick_frequency = 1;
                }
            }
            ImGui::DragFloat(
                "Scale##ticks",
                &element.tick_scale,
                0.05f,
                0.1f,
                5.0f,
                "%.2fx");
            if (element.tick_scale < 0.05f) {
                element.tick_scale = 0.05f;
            }
        }
    }
}

void ElementPropertyInspector::RenderMomentumControls(
    ElementConfig& element) {
    if (element.type != "game_momentum") {
        return;
    }

    if (ImGui::CollapsingHeader(
            "Game Momentum", ImGuiTreeNodeFlags_DefaultOpen)) {
        int max_diff = std::max(1, element.momentum_max_diff);
        if (ImGui::DragInt(
                "Max Point Diff",
                &max_diff,
                500.0f,
                1,
                1000000)) {
            element.momentum_max_diff = std::max(1, max_diff);
        }

        static constexpr const char* const kScaleLabels[] = {
            "Linear",
            "Logarithmic"
        };
        static constexpr const char* const kScaleValues[] = {
            "linear",
            "logarithmic"
        };
        int scale_idx =
            (GameMomentumComponent::ParseScale(element.momentum_scale) ==
             MomentumScale::Logarithmic)
                ? 1
                : 0;
        if (ImGui::Combo(
                "Scale##momentum",
                &scale_idx,
                kScaleLabels,
                IM_ARRAYSIZE(kScaleLabels))) {
            element.momentum_scale = kScaleValues[scale_idx];
        }

        ImGui::SliderFloat(
            "Opacity##momentum", &element.opacity, 0.0f, 1.0f, "%.2f");
    }
}

void ElementPropertyInspector::RenderTextControls(
    ElementConfig& element, const UIConfig& ui_config) {
    const bool is_textual = IsTextualElementType(element.type);

    if (!is_textual && element.text.empty() && element.font_size == 20.0f) {
        return;
    }

    if (ImGui::CollapsingHeader(
            "Text & Typography", ImGuiTreeNodeFlags_DefaultOpen)) {
        if (element.type != "event_scroller" &&
            element.type != "important_game_messages" &&
            element.type != "messages_display" &&
            element.type != "player_hud_player_events") {
            if (last_text_element_ != &element) {
                last_text_element_ = &element;
                text_cursor_pos_ = element.text.size();
            }
            char text_buf[512]{};
            std::snprintf(
                text_buf, sizeof(text_buf), "%s", element.text.c_str());
            const float btn_size = ImGui::GetFrameHeight();
            const float spacing = ImGui::GetStyle().ItemSpacing.x;
            const float label_w =
                ImGui::CalcTextSize("Text Content / Pattern").x;
            const float input_w = std::max(
                80.0f,
                ImGui::GetContentRegionAvail().x - btn_size -
                    spacing * 2.0f - label_w);
            ImGui::SetNextItemWidth(input_w);
            auto cursor_cb = [](ImGuiInputTextCallbackData* data) -> int {
                auto* cursor_pos = static_cast<size_t*>(data->UserData);
                if (cursor_pos && data->CursorPos >= 0) {
                    *cursor_pos = static_cast<size_t>(data->CursorPos);
                }
                return 0;
            };
            if (ImGui::InputText(
                    "##text_content",
                    text_buf,
                    sizeof(text_buf),
                    ImGuiInputTextFlags_CallbackAlways,
                    cursor_cb,
                    &text_cursor_pos_)) {
                element.text = text_buf;
            }
            ImGui::SameLine();
            if (RenderInfoIconButton("##text_template_info", btn_size)) {
                show_template_args_window_ = true;
            }
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("Show available template arguments");
            }
            ImGui::SameLine();
            ImGui::TextUnformatted("Text Content / Pattern");
        }

        char font_buf[128]{};
        std::snprintf(font_buf, sizeof(font_buf), "%s", element.font.c_str());
        if (FontDialog::IsSupported()) {
            const float btn_w = 75.0f;
            const float spacing = ImGui::GetStyle().ItemSpacing.x;
            ImGui::SetNextItemWidth(
                ImGui::GetContentRegionAvail().x - btn_w - spacing - 50.0f);
        }
        if (ImGui::InputText("##font_name", font_buf, sizeof(font_buf))) {
            element.font = font_buf;
        }

        if (FontDialog::IsSupported()) {
            ImGui::SameLine();
            if (ImGui::Button("Select...##font_btn", ImVec2(75.0f, 0.0f))) {
                std::string picked = FontDialog::ShowFontDialog(element.font);
                if (!picked.empty()) {
                    element.font = picked;
                }
            }
        }
        ImGui::SameLine();
        ImGui::TextUnformatted("Font");

        ImGui::DragFloat(
            "Font Size", &element.font_size, 0.5f, 6.0f, 120.0f, "%.1f");

        int align_idx = 0;
        if (element.alignment == "center") align_idx = 1;
        else if (element.alignment == "right") align_idx = 2;

        if (ImGui::Combo(
                "Alignment", &align_idx, kAlignments,
                IM_ARRAYSIZE(kAlignments))) {
            element.alignment = kAlignments[align_idx];
        }

        int v_align_idx = 1;
        if (element.vertical_alignment == "top") v_align_idx = 0;
        else if (element.vertical_alignment == "bottom") v_align_idx = 2;

        if (ImGui::Combo(
                "Vertical Alignment", &v_align_idx, kVerticalAlignments,
                IM_ARRAYSIZE(kVerticalAlignments))) {
            element.vertical_alignment = kVerticalAlignments[v_align_idx];
        }

        RenderColorControl("Color", "##text_color", element.color, true);

        if (IsPlayerTextElementType(element.type) ||
            element.type == "user_text" ||
            element.type == "team_name" ||
            element.type == "team_score") {
            const bool has_custom =
                !element.color.empty() && element.color != "#ffffff";
            float tint_val = element.text_tint_team_color.value_or(
                has_custom ? 0.0f : 1.0f);
            if (ImGui::SliderFloat(
                    "Tint Team Color##text_tint",
                    &tint_val,
                    0.0f,
                    1.0f,
                    "%.2f")) {
                element.text_tint_team_color =
                    std::clamp(tint_val, 0.0f, 1.0f);
            }
        }

        if (element.type == "team_name" || element.type == "team_score") {
            ImGui::InputInt(
                "Team Index (0-based, -1 for all)", &element.team_index);
        }

        if (element.type == "game_timer") {
            int mode_idx = (element.timer_mode == "elapsed") ? 1 : 0;
            const char* modes[] = {"remaining", "elapsed"};
            if (ImGui::Combo("Timer Mode", &mode_idx, modes, 2)) {
                element.timer_mode = modes[mode_idx];
            }
        }

        SliderFloatWithInput::Render(
            "Vertical Spacing", &element.vertical_spacing,
            -50.0f, 50.0f, "px");

        bool override_alpha = element.text_border_alpha.has_value();
        if (ImGui::Checkbox(
                "Override Text Border Alpha##tb_alpha_ovr",
                &override_alpha)) {
            if (override_alpha) {
                element.text_border_alpha = ui_config.text_border_alpha;
            } else {
                element.text_border_alpha.reset();
            }
        }
        float alpha_val = element.text_border_alpha.value_or(
            ui_config.text_border_alpha);
        if (!override_alpha) {
            ImGui::BeginDisabled();
        }
        if (ImGui::SliderFloat(
                "Text Border Alpha##tb_alpha",
                &alpha_val,
                0.0f,
                1.0f,
                "%.2f")) {
            element.text_border_alpha = alpha_val;
        }
        if (!override_alpha) {
            ImGui::EndDisabled();
        }

        bool override_size = element.text_border_size.has_value();
        if (ImGui::Checkbox(
                "Override Text Border Size##tb_size_ovr",
                &override_size)) {
            if (override_size) {
                element.text_border_size = ui_config.text_border_size;
            } else {
                element.text_border_size.reset();
            }
        }
        float size_val = element.text_border_size.value_or(
            ui_config.text_border_size);
        bool size_auto = (size_val < 0.0f);
        if (!override_size) {
            ImGui::BeginDisabled();
        }
        ImGui::SameLine();
        if (ImGui::Checkbox("Auto##tb_size_auto", &size_auto)) {
            element.text_border_size = size_auto ? -1.0f : 1.5f;
        }
        if (!size_auto) {
            ImGui::SameLine();
            ImGui::SetNextItemWidth(100.0f);
            if (ImGui::DragFloat(
                    "##tb_size_px",
                    &size_val,
                    0.1f,
                    0.0f,
                    10.0f,
                    "%.1f px")) {
                element.text_border_size = std::max(0.0f, size_val);
            }
        }
        if (!override_size) {
            ImGui::EndDisabled();
        }
    }
}

void ElementPropertyInspector::RenderPathInputWithPicker(
    const char* label,
    const char* input_id,
    const char* browse_id,
    std::string& path_value,
    PathPickerKind kind) {
    char buf[512]{};
    std::snprintf(buf, sizeof(buf), "%s", path_value.c_str());

    const bool is_valid = FileDialog::IsValidPath(path_value, config_dir_);
    if (!is_valid) {
        ImGui::PushStyleColor(
            ImGuiCol_Text, ImVec4(1.0f, 0.35f, 0.35f, 1.0f));
        ImGui::PushStyleColor(
            ImGuiCol_Border, ImVec4(0.9f, 0.25f, 0.25f, 1.0f));
    }

    if (FileDialog::IsSupported()) {
        const float btn_w = 75.0f;
        const float spacing = ImGui::GetStyle().ItemSpacing.x;
        ImGui::SetNextItemWidth(
            ImGui::GetContentRegionAvail().x - btn_w - spacing - 85.0f);
    }
    if (ImGui::InputText(input_id, buf, sizeof(buf))) {
        path_value = buf;
    }
    if (ImGui::IsItemDeactivated()) {
        path_value = FileDialog::NormalizePath(path_value, config_dir_);
    }

    if (!is_valid) {
        ImGui::PopStyleColor(2);
    }

    if (FileDialog::IsSupported()) {
        ImGui::SameLine();
        if (ImGui::Button(browse_id, ImVec2(75.0f, 0.0f))) {
            std::string picked;
            if (kind == PathPickerKind::Movie) {
                picked = FileDialog::ShowOpenMovieDialog(path_value);
            } else if (kind == PathPickerKind::Yaml) {
                picked = FileDialog::ShowOpenYamlDialog(path_value);
            } else {
                picked = FileDialog::ShowOpenImageDialog(path_value);
            }
            if (!picked.empty()) {
                path_value = FileDialog::NormalizePath(picked, config_dir_);
            }
        }
    }
    ImGui::SameLine();
    ImGui::TextUnformatted(label);
}

void ElementPropertyInspector::RenderImageControls(ElementConfig& element) {
    const bool is_image = (
        element.type == "user_image" ||
        element.type == "image" ||
        element.type == "player_role" ||
        element.type == "player_profile_picture" ||
        element.type == "elimination_image" ||
        element.type == "team_logo");

    if (!is_image && element.image_file.empty()) {
        return;
    }

    if (ImGui::CollapsingHeader(
            "Image Asset", ImGuiTreeNodeFlags_DefaultOpen)) {
        RenderPathInputWithPicker(
            "Image Path",
            "##image_path",
            "Browse...##img_btn",
            element.image_file,
            PathPickerKind::Image);

        ImGui::SliderFloat("Opacity", &element.opacity, 0.0f, 1.0f, "%.2f");

        RenderFitAndZoomControls(element, "Fit Mode", "");

        int current_aliasing = AliasingIndex(element.aliasing);
        if (ImGui::Combo(
                "Aliasing",
                &current_aliasing,
                kAliasingLabels,
                IM_ARRAYSIZE(kAliasingLabels))) {
            element.aliasing = kAliasingModes[current_aliasing];
        }

        ImGui::SliderFloat(
            "Tint Team Color", &element.tint_team_color, 0.0f, 1.0f, "%.2f");

        if (element.type == "team_logo") {
            ImGui::InputInt(
                "Team Index (0-based, -1 for all)", &element.team_index);
        }
    }
}

void ElementPropertyInspector::RenderDowntimeBarControls(
    ElementConfig& element) {
    if (element.type != "player_hud_downtime_bar") {
        return;
    }

    if (ImGui::CollapsingHeader(
            "Downtime Bar", ImGuiTreeNodeFlags_DefaultOpen)) {
        const char* mode_labels[] = {"Bar Image", "Simple Line"};
        const char* mode_values[] = {"bar_image", "simple_line"};
        int mode_idx = (element.render_mode == "simple_line") ? 1 : 0;
        if (ImGui::Combo(
                "Render Mode##dt_mode",
                &mode_idx,
                mode_labels,
                IM_ARRAYSIZE(mode_labels))) {
            element.render_mode = mode_values[mode_idx];
        }

        ImGui::SliderFloat("Opacity", &element.opacity, 0.0f, 1.0f, "%.2f");

        if (mode_idx == 0) {
            int current_aliasing = AliasingIndex(element.aliasing);
            if (ImGui::Combo(
                    "Aliasing",
                    &current_aliasing,
                    kAliasingLabels,
                    IM_ARRAYSIZE(kAliasingLabels))) {
                element.aliasing = kAliasingModes[current_aliasing];
            }
        }
    }
}

void ElementPropertyInspector::RenderPlayerHudBorderControls(
    ElementConfig& element) {
    if (element.type != "player_hud_border") {
        return;
    }

    if (ImGui::CollapsingHeader(
            "Hit Border", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::SliderFloat(
            "Opacity##hb", &element.opacity, 0.0f, 1.0f, "%.2f");
        if (ImGui::InputFloat(
                "HP Flash Duration (s)", &element.border_duration_hp_s,
                0.05f, 0.25f, "%.2f")) {
            element.border_duration_hp_s =
                std::max(0.01f, element.border_duration_hp_s);
        }
        if (ImGui::InputFloat(
                "Down Flash Duration (s)", &element.border_duration_down_s,
                0.05f, 0.25f, "%.2f")) {
            element.border_duration_down_s =
                std::max(0.01f, element.border_duration_down_s);
        }
        if (ImGui::InputFloat(
                "Max Scale", &element.border_max_scale, 0.05f, 0.2f, "%.2f")) {
            element.border_max_scale = std::max(1.0f, element.border_max_scale);
        }
        if (ImGui::InputFloat(
                "Ball Pulse Speed", &element.border_ball_pulse_speed,
                0.1f, 0.5f, "%.2f")) {
            element.border_ball_pulse_speed =
                std::max(0.0f, element.border_ball_pulse_speed);
        }
        RenderColorControl(
            "Zapped (HP)", "##hb_zapped_hp",
            element.border_color_zapped_hp, false);
        RenderColorControl(
            "Resupplied", "##hb_resupplied",
            element.border_color_resupplied, false);
        RenderColorControl(
            "Other / Down", "##hb_other",
            element.border_color_other, false);
        RenderColorControl(
            "Penalty", "##hb_penalty",
            element.border_color_penalty, false);
        RenderColorControl(
            "Ball Carrier", "##hb_ball_carrier",
            element.border_color_ball_carrier, false);

        int current_aliasing = AliasingIndex(element.aliasing);
        if (ImGui::Combo(
                "Aliasing##hb",
                &current_aliasing,
                kAliasingLabels,
                IM_ARRAYSIZE(kAliasingLabels))) {
            element.aliasing = kAliasingModes[current_aliasing];
        }
    }
}

void ElementPropertyInspector::RenderMovieControls(ElementConfig& element) {
    const bool is_movie = (
        element.type == "movie" ||
        element.type == "user_movie");

    if (!is_movie && element.movie_file.empty()) {
        return;
    }

    if (ImGui::CollapsingHeader("Movie Clip", ImGuiTreeNodeFlags_DefaultOpen)) {
        RenderPathInputWithPicker(
            "Movie Path",
            "##movie_path",
            "Browse...##movie_btn",
            element.movie_file,
            PathPickerKind::Movie);

        ImGui::SliderFloat(
            "Opacity##movie", &element.opacity, 0.0f, 1.0f, "%.2f");

        RenderFitAndZoomControls(element, "Fit Mode##movie", "##movie");

        ImGui::SliderFloat(
            "Playback Speed", &element.playback_speed, 0.1f, 5.0f, "%.2fx");

        ImGui::SliderFloat(
            "Tint Team Color##movie",
            &element.tint_team_color,
            0.0f,
            1.0f,
            "%.2f");
    }
}

void ElementPropertyInspector::RenderFeedControls(
    ElementConfig& element,
    const std::vector<FeedConfig>& feeds) {
    if (element.type != "feed") {
        return;
    }

    if (ImGui::CollapsingHeader("Feed", ImGuiTreeNodeFlags_DefaultOpen)) {
        std::string preview = "(None)";
        if (!element.feed_name.empty()) {
            bool found = false;
            for (const auto& feed : feeds) {
                if (feed.name == element.feed_name) {
                    found = true;
                    break;
                }
            }
            preview = found
                ? element.feed_name
                : (element.feed_name + " (missing)");
        }

        if (ImGui::BeginCombo("Feed##feed_select", preview.c_str())) {
            const bool none_selected = element.feed_name.empty();
            if (ImGui::Selectable("(None)", none_selected)) {
                element.feed_name.clear();
            }
            if (none_selected) {
                ImGui::SetItemDefaultFocus();
            }

            for (size_t i = 0; i < feeds.size(); ++i) {
                const bool is_selected = (element.feed_name == feeds[i].name);
                std::string label = feeds[i].name + "##feed_" +
                    std::to_string(i);
                if (ImGui::Selectable(label.c_str(), is_selected)) {
                    element.feed_name = feeds[i].name;
                }
                if (is_selected) {
                    ImGui::SetItemDefaultFocus();
                }
            }
            ImGui::EndCombo();
        }

        char container_buf[256]{};
        std::snprintf(
            container_buf,
            sizeof(container_buf),
            "%s",
            element.feed_container_name.c_str());
        if (ImGui::InputText(
                "Feed container name", container_buf, sizeof(container_buf))) {
            element.feed_container_name = container_buf;
        }

        ImGui::SliderFloat(
            "Opacity##feed", &element.opacity, 0.0f, 1.0f, "%.2f");

        RenderFitAndZoomControls(element, "Fit Mode##feed", "##feed");
    }
}

namespace {

const SceneConfig* ResolveInspectorScene(
    const UIConfig& ui_config,
    int active_window_index,
    int active_scene_id) {
    if (active_scene_id >= 0) {
        if (const SceneConfig* scene = ui_config.FindScene(active_scene_id)) {
            return scene;
        }
    }
    if (active_window_index >= 0 &&
        active_window_index < static_cast<int>(ui_config.windows.size())) {
        return ui_config.FindScene(
            ui_config.windows[active_window_index].scene_id);
    }
    return nullptr;
}

}  // namespace

void ElementPropertyInspector::RenderMapControls(
    ElementConfig& element,
    const UIConfig& ui_config,
    int active_window_index,
    int active_scene_id) {
    if (element.type != "map") {
        return;
    }

    if (ImGui::CollapsingHeader(
            "Map Settings", ImGuiTreeNodeFlags_DefaultOpen)) {
        RenderPathInputWithPicker(
            "Map Definition YAML",
            "##map_def_path",
            "Browse...##map_def_btn",
            element.map_definition_file,
            PathPickerKind::Yaml);

        if (element.map_definition_file.empty()) {
            cached_map_path_.clear();
            cached_map_error_.clear();
            cached_map_valid_ = false;
            cached_map_location_count_ = 0;
        } else {
            if (element.map_definition_file != cached_map_path_ ||
                config_dir_ != cached_map_base_dir_) {
                cached_map_path_ = element.map_definition_file;
                cached_map_base_dir_ = config_dir_;
                MapDefinition def;
                std::string err;
                cached_map_valid_ = MapDefinitionLoader::LoadFromFile(
                    cached_map_path_, def, &err, cached_map_base_dir_);
                cached_map_location_count_ = def.locations.size();
                cached_map_error_ = err;
            }
            if (cached_map_valid_) {
                ImGui::TextColored(
                    ImVec4(0.35f, 0.85f, 0.45f, 1.0f),
                    "Loaded %zu map location(s).",
                    cached_map_location_count_);
            } else {
                ImGui::TextColored(
                    ImVec4(1.0f, 0.35f, 0.35f, 1.0f),
                    "%s",
                    cached_map_error_.c_str());
            }
        }

        std::vector<std::pair<std::string, std::string>> image_options;
        auto collect_images = [&image_options](const SceneConfig& scene) {
            for (size_t i = 0; i < scene.elements.size(); ++i) {
                const auto& cand = scene.elements[i];
                if (cand.type != "user_image" && cand.type != "image") {
                    continue;
                }
                if (!cand.name.empty()) {
                    std::string label = cand.name;
                    if (!cand.image_file.empty()) {
                        label += " [" + cand.image_file + "]";
                    }
                    image_options.emplace_back(cand.name, label);
                } else {
                    std::string label = "(unnamed user_image #" +
                        std::to_string(i + 1) + " - set Element Name)";
                    image_options.emplace_back("", label);
                }
            }
        };

        if (const SceneConfig* scene = ResolveInspectorScene(
                ui_config, active_window_index, active_scene_id)) {
            collect_images(*scene);
        } else {
            for (const auto& scene : ui_config.scenes) {
                collect_images(scene);
            }
        }

        const char* preview = element.map_image_name.empty()
            ? "(None)"
            : element.map_image_name.c_str();
        if (ImGui::BeginCombo("Map Image Element", preview)) {
            const bool none_selected = element.map_image_name.empty();
            if (ImGui::Selectable("(None)", none_selected)) {
                element.map_image_name.clear();
            }
            if (none_selected) {
                ImGui::SetItemDefaultFocus();
            }
            for (size_t i = 0; i < image_options.size(); ++i) {
                const auto& opt = image_options[i];
                if (opt.first.empty()) {
                    ImGui::BeginDisabled();
                    ImGui::Selectable(
                        (opt.second + "##unnamed_img_" +
                         std::to_string(i)).c_str(),
                        false);
                    ImGui::EndDisabled();
                    continue;
                }
                const bool is_selected =
                    (element.map_image_name == opt.first);
                const std::string item_id = opt.second + "##map_img_" +
                    std::to_string(i);
                if (ImGui::Selectable(item_id.c_str(), is_selected)) {
                    element.map_image_name = opt.first;
                }
                if (is_selected) {
                    ImGui::SetItemDefaultFocus();
                }
            }
            ImGui::EndCombo();
        }
    }
}

void ElementPropertyInspector::RenderScorecardControls(
    ElementConfig& element,
    const UIConfig& ui_config) {
    const bool is_container = (
        element.type == "team_scorecard" ||
        element.type == "game_scorecard" ||
        element.type == "team_roster");

    if (!is_container) return;

    if (ImGui::CollapsingHeader("Scorecard & Roster Settings", ImGuiTreeNodeFlags_DefaultOpen)) {
        int orient_idx = (element.orientation == "horizontal") ? 1 : 0;
        if (ImGui::Combo("Orientation", &orient_idx, kOrientations, IM_ARRAYSIZE(kOrientations))) {
            element.orientation = kOrientations[orient_idx];
        }

        int sort_idx = 0;
        const PlayerSortOrder parsed_sort =
            ScorecardHelper::ParsePlayerSortOrder(element.sort_order);
        if (parsed_sort == PlayerSortOrder::Index) {
            sort_idx = 1;
        } else if (parsed_sort == PlayerSortOrder::Role) {
            sort_idx = 2;
        }
        if (ImGui::Combo(
                "Sort Order",
                &sort_idx,
                kSortOrderLabels,
                IM_ARRAYSIZE(kSortOrderLabels))) {
            element.sort_order = kSortOrderValues[sort_idx];
        }

        ImGui::InputInt("Team Index (0-based, -1 for all)", &element.team_index);

        if (element.type == "team_roster") {
            // Player Profile template selection for team_roster
            std::vector<std::pair<int, std::string>> prof_tmpls;
            prof_tmpls.push_back({-1, "None (-1)"});
            for (const auto& t : ui_config.templates) {
                if (t.type == "player_profile") {
                    prof_tmpls.push_back(
                        {t.id, "#" + std::to_string(t.id) + ": " + t.name});
                }
            }
            int cur_prof_idx = 0;
            for (size_t i = 0; i < prof_tmpls.size(); ++i) {
                if (prof_tmpls[i].first == element.player_profile_template_id) {
                    cur_prof_idx = static_cast<int>(i);
                }
            }
            std::vector<const char*> prof_names;
            for (const auto& p : prof_tmpls) {
                prof_names.push_back(p.second.c_str());
            }
            if (ImGui::Combo(
                    "Player Profile Template",
                    &cur_prof_idx,
                    prof_names.data(),
                    static_cast<int>(prof_names.size()))) {
                element.player_profile_template_id =
                    prof_tmpls[cur_prof_idx].first;
            }
        } else {
            ImGui::Checkbox(
                "Add Totals Row (Dummy Player)", &element.add_totals);

            // Row template selection
            std::vector<std::pair<int, std::string>> row_tmpls;
            row_tmpls.push_back({-1, "None (-1)"});
            for (const auto& t : ui_config.templates) {
                if (t.type == "scorecard_row") {
                    row_tmpls.push_back(
                        {t.id, "#" + std::to_string(t.id) + ": " + t.name});
                }
            }
            int cur_row_idx = 0;
            for (size_t i = 0; i < row_tmpls.size(); ++i) {
                if (row_tmpls[i].first == element.row_template_id) {
                    cur_row_idx = static_cast<int>(i);
                }
            }
            std::vector<const char*> row_names;
            for (const auto& p : row_tmpls) {
                row_names.push_back(p.second.c_str());
            }
            if (ImGui::Combo(
                    "Row Template",
                    &cur_row_idx,
                    row_names.data(),
                    static_cast<int>(row_names.size()))) {
                element.row_template_id = row_tmpls[cur_row_idx].first;
            }

            // Header template selection
            std::vector<std::pair<int, std::string>> header_tmpls;
            header_tmpls.push_back({-1, "None (-1)"});
            for (const auto& t : ui_config.templates) {
                if (t.type == "scorecard_header_row") {
                    header_tmpls.push_back(
                        {t.id, "#" + std::to_string(t.id) + ": " + t.name});
                }
            }
            int cur_hdr_idx = 0;
            for (size_t i = 0; i < header_tmpls.size(); ++i) {
                if (header_tmpls[i].first == element.header_template_id) {
                    cur_hdr_idx = static_cast<int>(i);
                }
            }
            std::vector<const char*> hdr_names;
            for (const auto& p : header_tmpls) {
                hdr_names.push_back(p.second.c_str());
            }
            if (ImGui::Combo(
                    "Header Template",
                    &cur_hdr_idx,
                    hdr_names.data(),
                    static_cast<int>(hdr_names.size()))) {
                element.header_template_id = header_tmpls[cur_hdr_idx].first;
            }
        }

        // List change animation controls
        static constexpr const char* const kChangeAnimations[] = {
            "None",
            "Linear",
            "Ease-in-and-ease-out"
        };

        // 1. Player ranking animation within teams
        const std::string effective_player_anim =
            !element.player_change_animation.empty()
                ? element.player_change_animation
                : (!element.change_animation.empty()
                       ? element.change_animation
                       : "none");
        int player_anim_idx = 0;
        if (effective_player_anim == "linear") {
            player_anim_idx = 1;
        } else if (effective_player_anim == "ease-in-and-ease-out") {
            player_anim_idx = 2;
        }

        if (ImGui::Combo(
                "Player Ranking Animation",
                &player_anim_idx,
                kChangeAnimations,
                IM_ARRAYSIZE(kChangeAnimations))) {
            if (player_anim_idx == 1) {
                element.player_change_animation = "linear";
            } else if (player_anim_idx == 2) {
                element.player_change_animation = "ease-in-and-ease-out";
            } else {
                element.player_change_animation = "none";
            }
            element.change_animation = element.player_change_animation;
        }

        const bool is_player_none = (effective_player_anim == "none");
        if (is_player_none) {
            ImGui::BeginDisabled();
        }
        float player_dur = element.player_animation_duration > 0.0f
            ? element.player_animation_duration
            : element.animation_duration;
        if (ImGui::DragFloat(
                "Player Animation Duration",
                &player_dur,
                0.05f,
                0.05f,
                10.0f,
                "%.2f s")) {
            element.player_animation_duration = player_dur;
            element.animation_duration = player_dur;
        }
        if (is_player_none) {
            ImGui::EndDisabled();
        }

        // 2. Team ranking animation (for game scorecard only)
        if (element.type == "game_scorecard") {
            const std::string effective_team_anim =
                !element.team_change_animation.empty()
                    ? element.team_change_animation
                    : (!element.change_animation.empty()
                           ? element.change_animation
                           : "none");
            int team_anim_idx = 0;
            if (effective_team_anim == "linear") {
                team_anim_idx = 1;
            } else if (effective_team_anim == "ease-in-and-ease-out") {
                team_anim_idx = 2;
            }

            if (ImGui::Combo(
                    "Team Ranking Animation",
                    &team_anim_idx,
                    kChangeAnimations,
                    IM_ARRAYSIZE(kChangeAnimations))) {
                if (team_anim_idx == 1) {
                    element.team_change_animation = "linear";
                } else if (team_anim_idx == 2) {
                    element.team_change_animation = "ease-in-and-ease-out";
                } else {
                    element.team_change_animation = "none";
                }
            }

            const bool is_team_none = (effective_team_anim == "none");
            if (is_team_none) {
                ImGui::BeginDisabled();
            }
            float team_dur = element.team_animation_duration > 0.0f
                ? element.team_animation_duration
                : element.animation_duration;
            if (ImGui::DragFloat(
                    "Team Animation Duration",
                    &team_dur,
                    0.05f,
                    0.05f,
                    10.0f,
                    "%.2f s")) {
                element.team_animation_duration = team_dur;
            }
            if (is_team_none) {
                ImGui::EndDisabled();
            }
        }

        SliderFloatWithInput::Render(
            "Vertical Spacing", &element.vertical_spacing,
            -50.0f, 50.0f, "px");
    }
}

std::string ElementPropertyInspector::GetPlayerHudSourceLabel(
    const ElementConfig& element,
    const std::vector<FeedConfig>& feeds,
    const SceneConfig* scene) {
    if (element.focus_player_index >= 0) {
        const std::string slot_label =
            MainControlWindow::GetFocusPlayerSlotLabel(
                static_cast<size_t>(element.focus_player_index));
        if (!slot_label.empty()) {
            return slot_label;
        }
        return "Focus Player " +
            std::to_string(element.focus_player_index + 1);
    }
    if (!element.feed_name.empty()) {
        const bool found = std::any_of(
            feeds.begin(),
            feeds.end(),
            [&](const FeedConfig& f) { return f.name == element.feed_name; });
        return found
            ? ("Feed: " + element.feed_name)
            : ("Feed: " + element.feed_name + " (missing)");
    }
    if (!element.feed_element_name.empty()) {
        if (scene != nullptr) {
            const bool found =
                SceneConfig::FindElementByNameInList(
                    scene->elements, element.feed_element_name, "feed") !=
                nullptr;
            if (!found) {
                return "Feed Element: " + element.feed_element_name +
                    " (missing)";
            }
        }
        return "Feed Element: " + element.feed_element_name;
    }
    return "(None)";
}

void ElementPropertyInspector::SelectPlayerHudFocusPlayer(
    ElementConfig& element,
    int focus_player_index) {
    element.focus_player_index =
        (focus_player_index >= 0) ? focus_player_index : -1;
    element.feed_name.clear();
    element.feed_element_name.clear();
}

void ElementPropertyInspector::SelectPlayerHudFeed(
    ElementConfig& element,
    const std::string& feed_name) {
    element.feed_name = feed_name;
    element.focus_player_index = -1;
    element.feed_element_name.clear();
}

void ElementPropertyInspector::SelectPlayerHudFeedElement(
    ElementConfig& element,
    const std::string& feed_element_name) {
    element.feed_element_name = feed_element_name;
    element.focus_player_index = -1;
    element.feed_name.clear();
}

void ElementPropertyInspector::ClearPlayerHudSource(ElementConfig& element) {
    element.feed_name.clear();
    element.feed_element_name.clear();
    element.focus_player_index = -1;
}

void ElementPropertyInspector::RenderPlayerHudControls(
    ElementConfig& element,
    const UIConfig& ui_config,
    const std::vector<FeedConfig>& feeds,
    int active_window_index,
    int active_scene_id) {
    if (element.type != "player_hud") {
        return;
    }

    if (ImGui::CollapsingHeader(
            "Player HUD Settings", ImGuiTreeNodeFlags_DefaultOpen)) {
        std::vector<std::pair<int, std::string>> hud_tmpls;
        hud_tmpls.push_back({-1, "None (-1)"});
        for (const auto& t : ui_config.templates) {
            if (t.type == "player_hud") {
                hud_tmpls.push_back(
                    {t.id, "#" + std::to_string(t.id) + ": " + t.name});
            }
        }
        int cur_hud_idx = 0;
        for (size_t i = 0; i < hud_tmpls.size(); ++i) {
            if (hud_tmpls[i].first == element.player_hud_template_id) {
                cur_hud_idx = static_cast<int>(i);
            }
        }
        std::vector<const char*> hud_names;
        hud_names.reserve(hud_tmpls.size());
        for (const auto& h : hud_tmpls) {
            hud_names.push_back(h.second.c_str());
        }
        if (ImGui::Combo(
                "Player HUD Template",
                &cur_hud_idx,
                hud_names.data(),
                static_cast<int>(hud_names.size()))) {
            element.player_hud_template_id = hud_tmpls[cur_hud_idx].first;
        }

        const SceneConfig* active_scene = ResolveInspectorScene(
            ui_config, active_window_index, active_scene_id);
        std::vector<std::pair<std::string, std::string>> feed_element_options;
        auto collect_feed_elements =
            [&feed_element_options](const SceneConfig& scene) {
                const auto flat = FlattenElements(scene.elements);
                int feed_ordinal = 0;
                for (const auto& entry : flat) {
                    const ElementConfig* cand = entry.element;
                    if (!cand || cand->type != "feed") {
                        continue;
                    }
                    ++feed_ordinal;
                    if (!cand->name.empty()) {
                        std::string label = "Feed Element: " + cand->name;
                        if (!cand->feed_name.empty()) {
                            label += " [" + cand->feed_name + "]";
                        }
                        feed_element_options.emplace_back(cand->name, label);
                    } else {
                        std::string label = "(unnamed feed #" +
                            std::to_string(feed_ordinal) +
                            " - set Element Name)";
                        feed_element_options.emplace_back("", label);
                    }
                }
            };

        if (active_scene != nullptr) {
            collect_feed_elements(*active_scene);
        } else {
            for (const auto& scene : ui_config.scenes) {
                collect_feed_elements(scene);
            }
        }

        const SceneConfig* label_scene = active_scene;
        if (!label_scene && !element.feed_element_name.empty() &&
            !ui_config.scenes.empty()) {
            for (const auto& scene : ui_config.scenes) {
                if (SceneConfig::FindElementByNameInList(
                        scene.elements, element.feed_element_name, "feed") !=
                    nullptr) {
                    label_scene = &scene;
                    break;
                }
            }
            if (!label_scene) {
                label_scene = &ui_config.scenes.front();
            }
        }

        const std::string preview =
            GetPlayerHudSourceLabel(element, feeds, label_scene);
        if (ImGui::BeginCombo("Player Source##hud_source", preview.c_str())) {
            const bool none_selected =
                (element.focus_player_index < 0 &&
                 element.feed_name.empty() &&
                 element.feed_element_name.empty());
            if (ImGui::Selectable("(None)", none_selected)) {
                ClearPlayerHudSource(element);
            }
            if (none_selected) {
                ImGui::SetItemDefaultFocus();
            }

            const auto focus_slots =
                MainControlWindow::GetFocusPlayerSlotOptions();
            for (const auto& [slot_idx, slot_label] : focus_slots) {
                const bool is_selected =
                    (element.focus_player_index == static_cast<int>(slot_idx));
                ImGui::PushID(static_cast<int>(slot_idx));
                if (ImGui::Selectable(slot_label.c_str(), is_selected)) {
                    SelectPlayerHudFocusPlayer(
                        element, static_cast<int>(slot_idx));
                }
                if (is_selected) {
                    ImGui::SetItemDefaultFocus();
                }
                ImGui::PopID();
            }

            if (!feeds.empty()) {
                ImGui::Separator();
                for (size_t i = 0; i < feeds.size(); ++i) {
                    const bool is_selected =
                        (element.focus_player_index < 0 &&
                         element.feed_name == feeds[i].name);
                    const std::string label = "Feed: " + feeds[i].name;
                    ImGui::PushID(10000 + static_cast<int>(i));
                    if (ImGui::Selectable(label.c_str(), is_selected)) {
                        SelectPlayerHudFeed(element, feeds[i].name);
                    }
                    if (is_selected) {
                        ImGui::SetItemDefaultFocus();
                    }
                    ImGui::PopID();
                }
            }

            if (!feed_element_options.empty()) {
                ImGui::Separator();
                for (size_t i = 0; i < feed_element_options.size(); ++i) {
                    const auto& opt = feed_element_options[i];
                    if (opt.first.empty()) {
                        ImGui::BeginDisabled();
                        ImGui::Selectable(
                            (opt.second + "##unnamed_feed_el_" +
                             std::to_string(i)).c_str(),
                            false);
                        ImGui::EndDisabled();
                        continue;
                    }
                    const bool is_selected =
                        (element.focus_player_index < 0 &&
                         element.feed_name.empty() &&
                         element.feed_element_name == opt.first);
                    ImGui::PushID(20000 + static_cast<int>(i));
                    if (ImGui::Selectable(opt.second.c_str(), is_selected)) {
                        SelectPlayerHudFeedElement(element, opt.first);
                    }
                    if (is_selected) {
                        ImGui::SetItemDefaultFocus();
                    }
                    ImGui::PopID();
                }
            }
            ImGui::EndCombo();
        }
    }
}

void ElementPropertyInspector::RenderBackgroundSection(
    const char* title,
    const char* id_suffix,
    BackgroundConfig& bg) {
    if (ImGui::CollapsingHeader(title, ImGuiTreeNodeFlags_DefaultOpen)) {
        std::string enable_label = std::string("Enable Background") + id_suffix;
        if (ImGui::Checkbox(enable_label.c_str(), &bg.enabled) && bg.enabled) {
            if (bg.color.empty() && bg.image_file.empty() &&
                bg.movie_file.empty()) {
                bg.color = "#ffffff";
            }
        }
        if (bg.enabled) {
            RenderColorControl("Color", id_suffix, bg.color, true);

            std::string img_in = std::string("##img") + id_suffix;
            std::string img_btn = std::string("Browse...##img_btn") + id_suffix;
            RenderPathInputWithPicker(
                "Image File",
                img_in.c_str(),
                img_btn.c_str(),
                bg.image_file,
                PathPickerKind::Image);

            std::string mov_in = std::string("##mov") + id_suffix;
            std::string mov_btn = std::string("Browse...##mov_btn") + id_suffix;
            RenderPathInputWithPicker(
                "Video File",
                mov_in.c_str(),
                mov_btn.c_str(),
                bg.movie_file,
                PathPickerKind::Movie);

            std::string fit_label = std::string("Fit") + id_suffix;
            RenderFitAndZoomControls(bg, fit_label.c_str(), id_suffix);

            int aliasing_idx = AliasingIndex(bg.aliasing);
            std::string aliasing_label = std::string("Aliasing") + id_suffix;
            if (ImGui::Combo(
                    aliasing_label.c_str(),
                    &aliasing_idx,
                    kAliasingLabels,
                    IM_ARRAYSIZE(kAliasingLabels))) {
                bg.aliasing = kAliasingModes[aliasing_idx];
            }

            if (!bg.movie_file.empty()) {
                std::string spd_label =
                    std::string("Playback Speed") + id_suffix;
                ImGui::DragFloat(
                    spd_label.c_str(),
                    &bg.playback_speed,
                    0.1f, 0.1f, 5.0f, "%.2fx");
            }

            std::string tint_label =
                std::string("Tint Team Color") + id_suffix;
            ImGui::SliderFloat(
                tint_label.c_str(),
                &bg.tint_team_color,
                0.0f, 1.0f, "%.2f");

            std::string opac_label = std::string("Opacity") + id_suffix;
            ImGui::SliderFloat(
                opac_label.c_str(),
                &bg.opacity,
                0.0f, 1.0f, "%.2f");

            std::string rad_label =
                std::string("Corner Radius") + id_suffix;
            ImGui::DragFloat(
                rad_label.c_str(),
                &bg.corner_radius,
                0.5f, 0.0f, 100.0f, "%.1f px");
        }
    }
}

void ElementPropertyInspector::RenderBackgroundControls(
    ElementConfig& element) {
    const bool supports_background = (
        element.type == "game_scorecard" ||
        element.type == "team_scorecard" ||
        element.type == "team_roster" ||
        element.type == "group" ||
        IsTextualElementType(element.type));

    if (element.type == "game_scorecard") {
        RenderBackgroundSection(
            "Game Scorecard Background", "##game_bg", element.background);
        RenderBackgroundSection(
            "Team Scorecard Background", "##team_bg", element.team_background);
        return;
    }

    if (!supports_background && !element.background.enabled) return;

    RenderBackgroundSection("Background", "##bg", element.background);
}

void ElementPropertyInspector::RenderScrollerControls(ElementConfig& element) {
    if (element.type != "event_scroller") return;

    if (ImGui::CollapsingHeader("Event Scroller Settings", ImGuiTreeNodeFlags_DefaultOpen)) {
        SliderFloatWithInput::Render(
            "Tilt Angle",
            &element.tilt,
            -45.0f,
            45.0f,
            "deg");
    }
}

void ElementPropertyInspector::RenderMessagesDisplayControls(
    ElementConfig& element
) {
    if (element.type != "important_game_messages" &&
        element.type != "messages_display" &&
        element.type != "player_hud_player_events") {
        return;
    }

    const char* header_label =
        (element.type == "player_hud_player_events")
            ? "Player Events Settings"
            : "Important Messages Settings";
    if (ImGui::CollapsingHeader(
            header_label, ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::InputInt("Number of Lines", &element.lines);
        if (element.lines < 1) {
            element.lines = 1;
        }

        SliderFloatWithInput::Render(
            "Display Time",
            &element.display_time,
            0.5f,
            30.0f,
            "s");
        SliderFloatWithInput::Render(
            "Fadeout Time",
            &element.fadeout_time,
            0.0f,
            10.0f,
            "s");
    }
}

void ElementPropertyInspector::RenderPlayerProfileEffectsControls(
    ElementConfig& element) {
    if (ImGui::CollapsingHeader(
            "Player Profile Effects", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::SliderFloat(
            "Dim While Down",
            &element.dim_while_down,
            0.0f,
            1.0f,
            "%.2f");
        ImGui::TextUnformatted("Shake on Down:");
        ImGui::DragFloat(
            "Strength##shake_str",
            &element.shake_on_down.strength,
            0.5f,
            0.0f,
            100.0f,
            "%.1f px");
        ImGui::DragFloat(
            "Duration##shake_dur",
            &element.shake_on_down.duration,
            0.05f,
            0.0f,
            10.0f,
            "%.2f s");
    }
}

const std::vector<TemplateArgumentInfo>&
ElementPropertyInspector::GetTemplateArguments() {
    static const std::vector<TemplateArgumentInfo> kTemplateArgs = {
        {"{game_type}", "Game",
         "Current game type (for example, SM5 or Laserball)."},
        {"{center}", "Game",
         "Center name, or center ID if no name is configured."},
        {"{competition_name}", "Game",
         "Name of the active competition, or empty if none is selected."},
        {"{competition_team_1_name}", "Game",
         "Name of team 1 in the current scheduled competition game."},
        {"{competition_team_2_name}", "Game",
         "Name of team 2 in the current scheduled competition game."},
        {"{competition_team_1_short_name}", "Game",
         "Short name of team 1 in the current scheduled competition game."},
        {"{competition_team_2_short_name}", "Game",
         "Short name of team 2 in the current scheduled competition game."},
        {"{competition_team_1_wins}", "Game",
         "Number of matches won by team 1 in the competition so far."},
        {"{competition_team_1_wins_this_round}", "Game",
         "Number of games won by team 1 in the current match so far."},
        {"{competition_team_1_losses}", "Game",
         "Number of matches lost by team 1 in the competition so far."},
        {"{competition_team_2_wins}", "Game",
         "Number of matches won by team 2 in the competition so far."},
        {"{competition_team_2_wins_this_round}", "Game",
         "Number of games won by team 2 in the current match so far."},
        {"{competition_team_2_losses}", "Game",
         "Number of matches lost by team 2 in the competition so far."},
        {"{next_scheduled_game_team_1_name}", "Game",
         "Name of team 1 in the next scheduled game, or empty if none."},
        {"{next_scheduled_game_team_2_name}", "Game",
         "Name of team 2 in the next scheduled game, or empty if none."},
        {"{current_competition_short_game_name}", "Game",
         "Short game name for the current competition game (e.g. R1 M3 G2)."},
        {"{next_scheduled_competition_short_game_name}", "Game",
         "Short game name for the next scheduled competition game."},
        {"{current_competition_long_game_name}", "Game",
         "Long game name for the current competition game "
         "(e.g. R1 M3 G2: Team A vs Team B)."},
        {"{next_scheduled_competition_long_game_name}", "Game",
         "Long game name for the next scheduled competition game."},
        {"{current_competition_game_name_no_prefix}", "Game",
         "Game name without prefix for the current competition game "
         "(e.g. Team A vs Team B)."},
        {"{next_scheduled_competition_game_name_no_prefix}", "Game",
         "Game name without prefix for the next scheduled competition game."},
        {"{team_point_diff}", "Game",
         "Positive score difference between the two teams, or empty when tied."},
        {"{team_name}", "Team",
         "Resolved name of the team in team/player context, or empty."},
        {"{name}", "Player",
         "Player display name (empty for dummy or unfilled slots)."},
        {"{player_name}", "Player",
         "Alias for {name}; player display name."},
        {"{score}", "Player",
         "Player's current score."},
        {"{lives}", "Player",
         "Player's remaining lives."},
        {"{ammo}", "Player",
         "Player's remaining shots (ammo)."},
        {"{shots}", "Player",
         "Alias for {ammo}; player's remaining shots."},
        {"{missiles}", "Player",
         "Player's remaining missiles."},
        {"{hitpoints}", "Player",
         "Player's remaining hitpoints (shields)."},
        {"{special_points}", "Player",
         "Player's special points."},
        {"{role}", "Player",
         "Player's role (Commander, Heavy, Scout, Ammo, Medic, etc.)."},
        {"{goals}", "Player",
         "Player's goals scored."},
        {"{assists}", "Player",
         "Player's assists."},
        {"{clears}", "Player",
         "Player's clears."},
        {"{steals}", "Player",
         "Player's steals."},
        {"{zaps}", "Player",
         "Player's zaps (blocks)."},
        {"{medic_hits}", "Player",
         "Player's medic hits."},
        {"{medic_hits_string}", "Player",
         "Formatted medic hits string (enemy[/nukes][/-own])."},
        {"{shots_fired}", "Player",
         "Total shots fired by the player."},
        {"{shots_landed}", "Player",
         "Total shots landed by the player."},
        {"{accuracy}", "Player",
         "Player's shooting accuracy."},
        {"{nukes_activated}", "Player",
         "Number of nukes activated by the player."},
        {"{nukes_detonated}", "Player",
         "Number of nukes detonated by the player."},
        {"{nuke_accuracy_string}", "Player",
         "Nukes detonated/activated for Commander; empty for other roles."},
        {"{missiles_fired}", "Player",
         "Total missiles fired by the player."},
        {"{missiles_landed}", "Player",
         "Total missiles landed by the player."},
        {"{player_total_games}", "Player",
         "Player's total games played across all formats, or empty."},
        {"{player_top_center_1}", "Player",
         "Player's #1 most played center and mission count, or empty."},
        {"{player_top_center_2}", "Player",
         "Player's #2 most played center and mission count, or empty."},
        {"{player_top_center_3}", "Player",
         "Player's #3 most played center and mission count, or empty."},
        {"{player_top_sm5_role_1}", "Player",
         "Player's #1 most played SM5 role and game count, or empty."},
        {"{player_top_sm5_role_2}", "Player",
         "Player's #2 most played SM5 role and game count, or empty."},
        {"{player_top_sm5_role_3}", "Player",
         "Player's #3 most played SM5 role and game count, or empty."},
        {"{player_competition_role_avg_hit_diff}", "Player",
         "Player's average hit diff in current tournament (or social games) in "
         "this role, or empty."},
        {"{player_competition_role_highest_score}", "Player",
         "Player's highest score in current tournament (or social games) in "
         "this role, or empty."},
    };
    return kTemplateArgs;
}

void ElementPropertyInspector::InsertTemplateArgument(
    ElementConfig* target_element, std::string_view placeholder) {
    if (!target_element || placeholder.empty()) {
        return;
    }
    if (last_text_element_ != target_element) {
        last_text_element_ = target_element;
        text_cursor_pos_ = target_element->text.size();
    }
    const size_t insert_pos =
        std::min(text_cursor_pos_, target_element->text.size());
    target_element->text.insert(insert_pos, placeholder);
    text_cursor_pos_ = insert_pos + placeholder.size();
}

void ElementPropertyInspector::RenderTemplateArgumentsWindow(
    ElementConfig* target_element) {
    if (!show_template_args_window_) {
        return;
    }

    ImGui::SetNextWindowSize(ImVec2(640.0f, 440.0f), ImGuiCond_FirstUseEver);
    if (ImGui::Begin(
            "Template Arguments", &show_template_args_window_)) {
        ImGui::TextWrapped(
            "Click a placeholder below to insert it into Text Content / "
            "Pattern. Player placeholders apply inside player_profile and "
            "scorecard_row templates.");
        ImGui::Spacing();

        const float footer_height =
            ImGui::GetFrameHeightWithSpacing() +
            ImGui::GetStyle().ItemSpacing.y;
        const ImGuiTableFlags table_flags =
            ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
            ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable |
            ImGuiTableFlags_SizingStretchProp;
        if (ImGui::BeginTable(
                "TemplateArgsTable",
                3,
                table_flags,
                ImVec2(0.0f, -footer_height))) {
            ImGui::TableSetupScrollFreeze(0, 1);
            ImGui::TableSetupColumn(
                "Argument", ImGuiTableColumnFlags_WidthFixed, 230.0f);
            ImGui::TableSetupColumn(
                "Scope", ImGuiTableColumnFlags_WidthFixed, 70.0f);
            ImGui::TableSetupColumn(
                "Meaning", ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableHeadersRow();

            for (const auto& arg : GetTemplateArguments()) {
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                if (ImGui::Selectable(arg.placeholder, false)) {
                    InsertTemplateArgument(target_element, arg.placeholder);
                }
                if (target_element != nullptr && ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("Click to insert %s", arg.placeholder);
                }
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(arg.scope);
                ImGui::TableNextColumn();
                ImGui::TextWrapped("%s", arg.meaning);
            }
            ImGui::EndTable();
        }

        ImGui::Spacing();
        if (ImGui::Button("Close", ImVec2(100.0f, 0.0f))) {
            show_template_args_window_ = false;
        }
    }
    ImGui::End();
}

}  // namespace live_renderer

