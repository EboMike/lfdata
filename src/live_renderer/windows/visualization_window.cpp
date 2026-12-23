#include "live_renderer/windows/visualization_window.hpp"
#include <algorithm>
#include "live_renderer/components/game_momentum_component.hpp"
#include "live_renderer/components/game_timer_element.hpp"
#include "live_renderer/components/scorecard_helper.hpp"
#include "live_renderer/components/text_component.hpp"
#include "live_renderer/config/global_config.hpp"
#include "live_renderer/render/rich_text_layout.hpp"
#include "live_renderer/render/texture_downloader.hpp"

namespace live_renderer {

namespace {

template <typename FitConfig>
void ApplyFitSettings(RenderCommand& cmd, const FitConfig& cfg) {
    cmd.fit = cfg.fit.empty() ? "stretch" : cfg.fit;
    cmd.zoom = cfg.zoom;
    cmd.zoom_anchor_x = cfg.zoom_anchor_x;
    cmd.zoom_anchor_y = cfg.zoom_anchor_y;
}

std::string DimHex(const std::string& hex, float dim_factor) {
    if (hex.size() < 7 || hex[0] != '#') return hex;
    int r = 255, g = 255, b = 255;
    try {
        r = std::stoi(hex.substr(1, 2), nullptr, 16);
        g = std::stoi(hex.substr(3, 2), nullptr, 16);
        b = std::stoi(hex.substr(5, 2), nullptr, 16);
    } catch (...) {
        return hex;
    }
    const float factor = std::clamp(1.0f - dim_factor, 0.0f, 1.0f);
    r = std::clamp(static_cast<int>(r * factor + 0.5f), 0, 255);
    g = std::clamp(static_cast<int>(g * factor + 0.5f), 0, 255);
    b = std::clamp(static_cast<int>(b * factor + 0.5f), 0, 255);
    char buf[16];
    std::snprintf(buf, sizeof(buf), "#%02x%02x%02x", r, g, b);
    return std::string(buf);
}

bool IsPlayerDown(const PlayerSnapshot& player) {
    return !player.is_dummy &&
        (player.lives > 0 && player.state != 4) &&
        (player.state == 2 || player.state == 3 || player.hitpoints <= 0);
}

bool ShouldShakeOnDown(const PlayerSnapshot& player) {
    return IsPlayerDown(player) && !player.down_by_resupply;
}

std::pair<float, float> ComputeShakeOffset(
    ShakeTracker& tracker,
    const std::string& key,
    bool is_down,
    const ShakeConfig& shake_cfg,
    int64_t current_time_ms) {
    if (!shake_cfg.IsEnabled()) {
        return {0.0f, 0.0f};
    }
    return tracker.GetShakeOffset(
        key,
        is_down,
        current_time_ms,
        shake_cfg.duration,
        shake_cfg.strength);
}

bool IsTopLevelPlayerElementType(const std::string& type) {
    return type != "team_point_diff" &&
        type != "user_text" &&
        type != "competition_name" &&
        type != "competition_team_1_name" &&
        type != "competition_team_2_name" &&
        type != "next_scheduled_game_team_1_name" &&
        type != "next_scheduled_game_team_2_name" &&
        type != "game_timer" &&
        type != "game_momentum" &&
        type != "user_image" &&
        type != "image" &&
        type != "movie" &&
        type != "user_movie" &&
        type != "feed" &&
        type != "team_scorecard" &&
        type != "game_scorecard" &&
        type != "team_roster" &&
        type != "event_scroller" &&
        type != "important_game_messages" &&
        type != "messages_display" &&
        type != "team_logo" &&
        type != "team_name" &&
        type != "team_score" &&
        type != "map" &&
        type != "player_hud";
}

void EmitTeamNameElementCommands(
    const ElementConfig& resolved_el,
    const GameStateSnapshot& state,
    int team_id,
    const std::string& team_rgb,
    const std::array<float, 4>& pixel_rect,
    float ref_height_px,
    RenderBatch& batch) {
    ElementConfig text_el = resolved_el;
    if (text_el.text.empty()) {
        text_el.text = "{team_name}";
    }
    TextComponent::GenerateUserTextCommands(
        text_el,
        state,
        pixel_rect,
        ref_height_px,
        batch,
        team_rgb,
        ScorecardHelper::ResolveTeamName(state, team_id));
}

std::string ResolveTeamScoreText(
    const GameStateSnapshot& state,
    int team_id) {
    if (team_id <= 0) {
        return "";
    }
    auto tit = state.teams.find(team_id);
    if (tit == state.teams.end()) {
        return "";
    }
    return std::to_string(tit->second.score);
}

void EmitTeamScoreElementCommands(
    const ElementConfig& resolved_el,
    const GameStateSnapshot& state,
    int team_id,
    const std::string& team_rgb,
    const std::array<float, 4>& pixel_rect,
    float ref_height_px,
    RenderBatch& batch) {
    ElementConfig text_el = resolved_el;
    if (text_el.text.empty()) {
        text_el.text = "{team_score}";
    }
    const std::string score_str = ResolveTeamScoreText(state, team_id);
    const std::string token = "{team_score}";
    size_t pos = 0;
    while ((pos = text_el.text.find(token, pos)) != std::string::npos) {
        text_el.text.replace(pos, token.length(), score_str);
        pos += score_str.length();
    }
    TextComponent::GenerateUserTextCommands(
        text_el,
        state,
        pixel_rect,
        ref_height_px,
        batch,
        team_rgb,
        ScorecardHelper::ResolveTeamName(state, team_id));
}

void EmitPlayerContextUserTextCommands(
    const ElementConfig& resolved_el,
    const PlayerSnapshot& player,
    const GameStateSnapshot& state,
    const std::string& team_rgb,
    const std::string& resolved_team_name,
    const std::array<float, 4>& pixel_rect,
    float ref_height_px,
    RenderBatch& batch) {
    ElementConfig text_el = resolved_el;
    if (!resolved_team_name.empty()) {
        size_t pos = 0;
        while ((pos = text_el.text.find("{team_name}", pos)) !=
               std::string::npos) {
            text_el.text.replace(pos, 11, resolved_team_name);
            pos += resolved_team_name.size();
        }
    }
    const std::string score_str =
        ResolveTeamScoreText(state, player.team_id);
    {
        size_t pos = 0;
        while ((pos = text_el.text.find("{team_score}", pos)) !=
               std::string::npos) {
            text_el.text.replace(pos, 12, score_str);
            pos += score_str.size();
        }
    }
    text_el.text = RichTextLayout::SubstitutePlaceholders(
        text_el.text, state);
    TextComponent::GeneratePlayerElementCommands(
        text_el,
        player,
        team_rgb,
        pixel_rect,
        ref_height_px,
        batch,
        state.game_type,
        state.center_name);
}

void EmitPlayerContextElementCommands(
    const ElementConfig& resolved_el,
    const PlayerSnapshot& player,
    const GameStateSnapshot& state,
    const std::string& team_rgb,
    const std::string& resolved_team_name,
    const std::array<float, 4>& pixel_rect,
    float ref_height_px,
    bool skip_media_for_dummy,
    RenderBatch& batch) {
    if (resolved_el.type == "user_image" || resolved_el.type == "image") {
        if (skip_media_for_dummy && player.is_dummy) return;
        if (!resolved_el.image_file.empty()) {
            RenderCommand cmd;
            cmd.type = RenderCommand::Type::TexturedQuad;
            cmd.pixel_rect = pixel_rect;
            cmd.texture_asset = resolved_el.image_file;
            cmd.opacity = resolved_el.opacity;
            ApplyFitSettings(cmd, resolved_el);
            cmd.aliasing = resolved_el.aliasing.empty()
                ? "trilinear" : resolved_el.aliasing;
            if (resolved_el.tint_team_color > 0.0f) {
                cmd.color_rgba = ScorecardHelper::ComputeTeamTint(
                    team_rgb, resolved_el.tint_team_color);
            }
            batch.commands.push_back(std::move(cmd));
        }
    } else if (resolved_el.type == "user_text") {
        EmitPlayerContextUserTextCommands(
            resolved_el,
            player,
            state,
            team_rgb,
            resolved_team_name,
            pixel_rect,
            ref_height_px,
            batch);
    } else if (resolved_el.type == "player_profile_picture") {
        if (skip_media_for_dummy && player.is_dummy) return;
        RenderCommand cmd;
        cmd.type = RenderCommand::Type::TexturedQuad;
        cmd.pixel_rect = pixel_rect;
        cmd.texture_asset = !player.picture_url.empty()
            ? player.picture_url
            : (!resolved_el.image_file.empty()
                   ? resolved_el.image_file
                   : kDefaultProfilePictureAsset);
        cmd.texture_cache_subdir = TextureDownloader::kPlayerImagesSubdir;
        cmd.opacity = resolved_el.opacity;
        ApplyFitSettings(cmd, resolved_el);
        cmd.aliasing = resolved_el.aliasing.empty()
            ? "trilinear" : resolved_el.aliasing;
        if (resolved_el.tint_team_color > 0.0f) {
            cmd.color_rgba = ScorecardHelper::ComputeTeamTint(
                team_rgb, resolved_el.tint_team_color);
        }
        batch.commands.push_back(std::move(cmd));
    } else if (resolved_el.type == "team_logo") {
        if (skip_media_for_dummy && player.is_dummy) return;
        std::string logo = player.team_logo_url;
        if (logo.empty() && player.team_id > 0) {
            for (const auto& [pid, p] : state.players) {
                (void)pid;
                if (!p.is_dummy && p.team_id == player.team_id &&
                    !p.team_logo_url.empty()) {
                    logo = p.team_logo_url;
                    break;
                }
            }
        }
        if (logo.empty()) {
            logo = !resolved_el.image_file.empty()
                ? resolved_el.image_file
                : "assets/ball.png";
        }
        RenderCommand cmd;
        cmd.type = RenderCommand::Type::TexturedQuad;
        cmd.pixel_rect = pixel_rect;
        cmd.texture_asset = logo;
        cmd.texture_cache_subdir = TextureDownloader::kTeamLogosSubdir;
        cmd.opacity = resolved_el.opacity;
        ApplyFitSettings(cmd, resolved_el);
        cmd.aliasing = resolved_el.aliasing.empty()
            ? "trilinear" : resolved_el.aliasing;
        if (resolved_el.tint_team_color > 0.0f) {
            cmd.color_rgba = ScorecardHelper::ComputeTeamTint(
                team_rgb, resolved_el.tint_team_color);
        }
        batch.commands.push_back(std::move(cmd));
    } else if (resolved_el.type == "team_name") {
        ElementConfig text_el = resolved_el;
        if (text_el.text.empty()) {
            text_el.text = "{team_name}";
        }
        TextComponent::GenerateUserTextCommands(
            text_el,
            state,
            pixel_rect,
            ref_height_px,
            batch,
            team_rgb,
            resolved_team_name);
    } else if (resolved_el.type == "team_score") {
        EmitTeamScoreElementCommands(
            resolved_el,
            state,
            player.team_id,
            team_rgb,
            pixel_rect,
            ref_height_px,
            batch);
    } else {
        TextComponent::GeneratePlayerElementCommands(
            resolved_el,
            player,
            team_rgb,
            pixel_rect,
            ref_height_px,
            batch,
            state.game_type,
            state.center_name);
    }
}

std::vector<size_t> GetZSortedElementIndices(
    const std::vector<ElementConfig>& elements) {
    std::vector<size_t> indices(elements.size());
    for (size_t i = 0; i < elements.size(); ++i) {
        indices[i] = i;
    }
    std::stable_sort(
        indices.begin(),
        indices.end(),
        [&elements](size_t a, size_t b) {
            return elements[a].z_position < elements[b].z_position;
        });
    return indices;
}

PlayerSnapshot ResolvePlayerHudPreviewPlayer(const GameStateSnapshot& state) {
    for (int pid : state.focus_player_ids) {
        if (pid <= 0) continue;
        const auto it = state.players.find(pid);
        if (it != state.players.end() && !it->second.is_dummy) {
            return it->second;
        }
    }

    const PlayerSnapshot* down_candidate = nullptr;
    const PlayerSnapshot* any_candidate = nullptr;
    for (const auto& [pid, p] : state.players) {
        (void)pid;
        if (p.is_dummy) continue;
        if (!any_candidate || p.id < any_candidate->id) {
            any_candidate = &p;
        }
        if (IsPlayerDown(p) && !p.down_by_resupply) {
            if (!down_candidate || p.id < down_candidate->id) {
                down_candidate = &p;
            }
        }
    }
    if (down_candidate) {
        return *down_candidate;
    }
    if (any_candidate) {
        return *any_candidate;
    }
    return PlayerSnapshot{};
}

}  // namespace

VisualizationWindow::VisualizationWindow(WindowConfig config, const UIConfig& ui_config)
    : config_(std::move(config)),
      ui_config_(ui_config) {
    SyncSceneFromUIConfig();
}

void VisualizationWindow::SetConfig(const WindowConfig& config) {
    const bool scene_changed = (config_.scene_id != config.scene_id);
    config_ = config;
    if (scene_changed) {
        transition_.reset();
    }
    if (!transition_.has_value()) {
        SyncSceneFromUIConfig();
    }
}

void VisualizationWindow::SetScene(const SceneConfig& scene) {
    active_scene_ = scene;
    config_.scene_id = scene.id;
    transition_.reset();
}

bool VisualizationWindow::SwitchScene(int scene_id) {
    const SceneConfig* target = ui_config_.FindScene(scene_id);
    if (!target) {
        return false;
    }
    active_scene_ = *target;
    config_.scene_id = scene_id;
    transition_.reset();
    return true;
}

bool VisualizationWindow::TransitionToScene(
    int scene_id,
    float duration_s,
    int64_t start_time_ms) {
    const SceneConfig* target = ui_config_.FindScene(scene_id);
    if (!target) {
        return false;
    }
    const SceneConfig* current = GetActiveScene();
    if (duration_s <= 0.0f || !current || current->id == scene_id) {
        return SwitchScene(scene_id);
    }

    SceneTransitionState state;
    state.from_scene = *current;
    state.to_scene = *target;
    state.duration_ms = std::max<int64_t>(
        1, static_cast<int64_t>(std::lround(duration_s * 1000.0f)));
    state.start_time_ms = start_time_ms;
    state.start_on_next_frame = (start_time_ms < 0);

    transition_ = std::move(state);
    active_scene_ = *target;
    config_.scene_id = scene_id;
    return true;
}

void VisualizationWindow::SyncSceneFromUIConfig() {
    if (const SceneConfig* scene = ui_config_.FindScene(config_.scene_id)) {
        active_scene_ = *scene;
    } else if (config_.scene_id < 0 && !ui_config_.scenes.empty()) {
        active_scene_ = ui_config_.scenes.front();
        config_.scene_id = active_scene_->id;
    } else {
        active_scene_.reset();
    }
}

float VisualizationWindow::GetTransitionProgress(int64_t current_time_ms) const {
    if (!transition_.has_value()) {
        return 1.0f;
    }
    if (transition_->start_on_next_frame || transition_->duration_ms <= 0) {
        return 0.0f;
    }
    const float raw = static_cast<float>(
                          current_time_ms - transition_->start_time_ms) /
                      static_cast<float>(transition_->duration_ms);
    return std::clamp(raw, 0.0f, 1.0f);
}

int VisualizationWindow::GetActiveSceneId() const {
    if (const SceneConfig* scene = GetActiveScene()) {
        return scene->id;
    }
    return config_.scene_id;
}

const SceneConfig* VisualizationWindow::GetActiveScene() const {
    if (!transition_.has_value()) {
        if (const SceneConfig* live_scene =
                ui_config_.FindScene(config_.scene_id)) {
            return live_scene;
        }
    }
    if (active_scene_.has_value()) {
        return &(*active_scene_);
    }
    return nullptr;
}

const std::vector<ElementConfig>&
VisualizationWindow::GetActiveElements() const {
    static const std::vector<ElementConfig> empty_elements;
    if (preview_template_.has_value()) {
        return preview_template_->elements;
    }
    if (const SceneConfig* scene = GetActiveScene()) {
        return scene->elements;
    }
    return empty_elements;
}

void VisualizationWindow::SetDimensions(int width, int height) {
    config_.rect[2] = std::max(100, width);
    config_.rect[3] = std::max(100, height);
}

std::array<float, 4> VisualizationWindow::RelativeToPixelRect(
    const std::array<float, 4>& rel_rect) const {
    const float win_h = static_cast<float>(GetHeight());
    if (preview_template_.has_value()) {
        const float win_w = static_cast<float>(GetWidth());
        return {
            rel_rect[0] * win_w,
            rel_rect[1] * win_h,
            rel_rect[2] * win_w,
            rel_rect[3] * win_h
        };
    }
    const float unit_w = win_h * 16.0f / 9.0f;
    return {
        rel_rect[0] * unit_w,
        rel_rect[1] * win_h,
        rel_rect[2] * unit_w,
        rel_rect[3] * win_h
    };
}

std::array<float, 4> VisualizationWindow::ComputePaddingRect(
    const std::array<float, 4>& content_px,
    const InsetsConfig& padding,
    float ref_w,
    float ref_h) {
    const float pad_l = padding.left * ref_w;
    const float pad_r = padding.right * ref_w;
    const float pad_u = padding.up * ref_h;
    const float pad_d = padding.down * ref_h;
    return {
        content_px[0] - pad_l,
        content_px[1] - pad_u,
        content_px[2] + pad_l + pad_r,
        content_px[3] + pad_u + pad_d
    };
}

std::array<float, 4> VisualizationWindow::ComputeExtentsRect(
    const std::array<float, 4>& content_px,
    const InsetsConfig& padding,
    const InsetsConfig& margin,
    float ref_w,
    float ref_h) {
    const float pad_l = padding.left * ref_w;
    const float pad_r = padding.right * ref_w;
    const float pad_u = padding.up * ref_h;
    const float pad_d = padding.down * ref_h;

    const float mar_l = margin.left * ref_w;
    const float mar_r = margin.right * ref_w;
    const float mar_u = margin.up * ref_h;
    const float mar_d = margin.down * ref_h;

    return {
        content_px[0] - pad_l - mar_l,
        content_px[1] - pad_u - mar_u,
        content_px[2] + pad_l + pad_r + mar_l + mar_r,
        content_px[3] + pad_u + pad_d + mar_u + mar_d
    };
}

std::array<float, 4> VisualizationWindow::ComputePaddingPixelRect(
    const ElementConfig& element,
    const std::array<float, 4>& content_px_rect) const {
    const float win_h = static_cast<float>(GetHeight());
    const float ref_w = preview_template_.has_value()
        ? static_cast<float>(GetWidth())
        : (win_h * 16.0f / 9.0f);
    return ComputePaddingRect(
        content_px_rect, element.padding, ref_w, win_h);
}

std::array<float, 4> VisualizationWindow::ComputeExtentsPixelRect(
    const ElementConfig& element,
    const std::array<float, 4>& content_px_rect) const {
    const float win_h = static_cast<float>(GetHeight());
    const float ref_w = preview_template_.has_value()
        ? static_cast<float>(GetWidth())
        : (win_h * 16.0f / 9.0f);
    return ComputeExtentsRect(
        content_px_rect, element.padding, element.margin, ref_w, win_h);
}

const TemplateConfig* VisualizationWindow::FindTemplate(int template_id) const {
    if (template_id <= 0) return nullptr;
    for (const auto& tmpl : ui_config_.templates) {
        if (tmpl.id == template_id) {
            return &tmpl;
        }
    }
    return nullptr;
}

RenderBatch VisualizationWindow::GenerateBatch(
    const GameStateSnapshot& state,
    int64_t current_time_ms,
    int highlight_element_index) const {
    std::vector<int> indices;
    if (highlight_element_index >= 0) {
        indices.push_back(highlight_element_index);
    }
    return GenerateBatch(state, current_time_ms, indices);
}

RenderBatch VisualizationWindow::GenerateBatch(
    const GameStateSnapshot& state,
    int64_t current_time_ms,
    const std::vector<int>& highlight_element_indices) const {
    RenderBatch batch;
    batch.window_width = GetWidth();
    batch.window_height = GetHeight();

    // Handle active scene transition if in progress (and not previewing a template).
    if (!preview_template_.has_value() && transition_.has_value()) {
        if (transition_->start_on_next_frame) {
            transition_->start_time_ms = current_time_ms;
            transition_->start_on_next_frame = false;
        }
        const float raw_t = GetTransitionProgress(current_time_ms);
        if (raw_t >= 1.0f) {
            transition_.reset();
        } else {
            const float alpha = raw_t * raw_t * (3.0f - 2.0f * raw_t);

            struct TransitionElement {
                ElementConfig element;
                float opacity_scale = 1.0f;
            };
            std::vector<TransitionElement> transition_elements;
            const auto& from_els = transition_->from_scene.elements;
            const auto& to_els = transition_->to_scene.elements;
            transition_elements.reserve(from_els.size() + to_els.size());

            for (const auto& el : from_els) {
                if (!el.name.empty() &&
                    transition_->to_scene.FindElementByName(el.name) !=
                        nullptr) {
                    continue;
                }
                transition_elements.push_back({el, 1.0f - alpha});
            }

            for (const auto& el : to_els) {
                const ElementConfig* from_el =
                    transition_->from_scene.FindElementByName(el.name);
                if (from_el != nullptr) {
                    ElementConfig blended = el;
                    for (size_t k = 0; k < 4; ++k) {
                        blended.rect[k] = from_el->rect[k] +
                            (el.rect[k] - from_el->rect[k]) * alpha;
                    }
                    blended.opacity = from_el->opacity +
                        (el.opacity - from_el->opacity) * alpha;
                    transition_elements.push_back({std::move(blended), 1.0f});
                } else {
                    transition_elements.push_back({el, alpha});
                }
            }

            std::stable_sort(
                transition_elements.begin(),
                transition_elements.end(),
                [](const TransitionElement& a, const TransitionElement& b) {
                    return a.element.z_position < b.element.z_position;
                });

            for (const auto& item : transition_elements) {
                const size_t cmd_start = batch.commands.size();
                GenerateElementCommands(
                    item.element, state, current_time_ms, batch);
                if (item.opacity_scale < 1.0f) {
                    const float s = std::clamp(item.opacity_scale, 0.0f, 1.0f);
                    for (size_t c = cmd_start; c < batch.commands.size(); ++c) {
                        batch.commands[c].opacity *= s;
                        batch.commands[c].color_rgba[3] *= s;
                        batch.commands[c].outline_alpha *= s;
                    }
                }
            }
            return batch;
        }
    }

    const auto& active_elements = GetActiveElements();

    // Render elements in order of z_position (lower Z drawn first, higher Z on top)
    std::vector<const ElementConfig*> ordered_elements;
    ordered_elements.reserve(active_elements.size());
    for (const auto& el : active_elements) {
        ordered_elements.push_back(&el);
    }
    std::stable_sort(
        ordered_elements.begin(),
        ordered_elements.end(),
        [](const ElementConfig* a, const ElementConfig* b) {
            return a->z_position < b->z_position;
        });

    if (preview_template_.has_value()) {
        const float ext_w = static_cast<float>(GetWidth());
        const float ext_h = static_cast<float>(GetHeight());
        const std::array<float, 4> ext_rect{0.0f, 0.0f, ext_w, ext_h};
        const auto tmpl_pad_rect = ComputePaddingRect(
            ext_rect, preview_template_->padding, ext_w, ext_h);
        GenerateBackgroundCommands(
            preview_template_->background, tmpl_pad_rect, -1, state, batch);
    }

    for (const auto* el : ordered_elements) {
        GenerateElementCommands(*el, state, current_time_ms, batch);
    }

    if (preview_template_.has_value()) {
        const float ext_w = static_cast<float>(GetWidth());
        const float ext_h = static_cast<float>(GetHeight());
        const std::array<float, 4> ext_rect{0.0f, 0.0f, ext_w, ext_h};
        const auto tmpl_pad_rect = ComputePaddingRect(
            ext_rect, preview_template_->padding, ext_w, ext_h);
        GenerateBorderCommands(
            preview_template_->border, tmpl_pad_rect, -1, state, batch);
    }

    // If elements are highlighted (e.g. selected in UI Editor), append
    // orange rectangle outline around bounds (unfilled).
    const auto flat_elements = FlattenElements(active_elements);
    const bool show_resize_handle = (highlight_element_indices.size() == 1);
    for (int highlight_element_index : highlight_element_indices) {
        if (highlight_element_index < 0 ||
            highlight_element_index >= static_cast<int>(flat_elements.size())) {
            continue;
        }
        const auto& entry = flat_elements[highlight_element_index];
        const auto& el = *entry.element;
        std::array<float, 4> abs_rect = el.rect;
        abs_rect[0] += entry.parent_x;
        abs_rect[1] += entry.parent_y;
        const auto content_px = RelativeToPixelRect(abs_rect);
        const auto px = ComputeExtentsPixelRect(el, content_px);

        // 2px wide orange border outline around bounds
        constexpr float kBorder = 2.0f;

        RenderCommand top;
        top.type = RenderCommand::Type::SolidQuad;
        top.pixel_rect = {
            px[0] - kBorder,
            px[1] - kBorder,
            px[2] + 2.0f * kBorder,
            kBorder
        };
        top.color_rgba = {1.0f, 0.55f, 0.0f, 1.0f};
        batch.commands.push_back(top);

        RenderCommand bot;
        bot.type = RenderCommand::Type::SolidQuad;
        bot.pixel_rect = {
            px[0] - kBorder,
            px[1] + px[3],
            px[2] + 2.0f * kBorder,
            kBorder
        };
        bot.color_rgba = {1.0f, 0.55f, 0.0f, 1.0f};
        batch.commands.push_back(bot);

        RenderCommand left;
        left.type = RenderCommand::Type::SolidQuad;
        left.pixel_rect = {px[0] - kBorder, px[1], kBorder, px[3]};
        left.color_rgba = {1.0f, 0.55f, 0.0f, 1.0f};
        batch.commands.push_back(left);

        RenderCommand right;
        right.type = RenderCommand::Type::SolidQuad;
        right.pixel_rect = {px[0] + px[2], px[1], kBorder, px[3]};
        right.color_rgba = {1.0f, 0.55f, 0.0f, 1.0f};
        batch.commands.push_back(right);

        // Resize handle at bottom-right corner (only when single element selected)
        if (show_resize_handle) {
            constexpr float kHandle = 8.0f;
            RenderCommand handle;
            handle.type = RenderCommand::Type::SolidQuad;
            handle.pixel_rect = {
                px[0] + px[2] - kHandle,
                px[1] + px[3] - kHandle,
                kHandle + kBorder,
                kHandle + kBorder
            };
            handle.color_rgba = {1.0f, 0.55f, 0.0f, 1.0f};
            batch.commands.push_back(handle);
        }
    }

    // Visualize template extents in template preview window
    if (preview_template_.has_value()) {
        const float ext_w = static_cast<float>(GetWidth());
        const float ext_h = static_cast<float>(GetHeight());
        constexpr float kExtBorder = 2.0f;

        RenderCommand ext_top;
        ext_top.type = RenderCommand::Type::SolidQuad;
        ext_top.pixel_rect = {0.0f, 0.0f, ext_w, kExtBorder};
        ext_top.color_rgba = {0.0f, 0.85f, 1.0f, 0.9f};
        batch.commands.push_back(ext_top);

        RenderCommand ext_bot;
        ext_bot.type = RenderCommand::Type::SolidQuad;
        ext_bot.pixel_rect = {0.0f, ext_h - kExtBorder, ext_w, kExtBorder};
        ext_bot.color_rgba = {0.0f, 0.85f, 1.0f, 0.9f};
        batch.commands.push_back(ext_bot);

        RenderCommand ext_left;
        ext_left.type = RenderCommand::Type::SolidQuad;
        ext_left.pixel_rect = {0.0f, 0.0f, kExtBorder, ext_h};
        ext_left.color_rgba = {0.0f, 0.85f, 1.0f, 0.9f};
        batch.commands.push_back(ext_left);

        RenderCommand ext_right;
        ext_right.type = RenderCommand::Type::SolidQuad;
        ext_right.pixel_rect = {ext_w - kExtBorder, 0.0f, kExtBorder, ext_h};
        ext_right.color_rgba = {0.0f, 0.85f, 1.0f, 0.9f};
        batch.commands.push_back(ext_right);
    }

    return batch;
}

ElementConfig VisualizationWindow::ResolveElementFont(
    const ElementConfig& element) const {
    ElementConfig el = element;
    if (el.font.empty() || el.font == "default") {
        el.font = ui_config_.default_font;
    }
    if (!el.text_border_alpha.has_value()) {
        el.text_border_alpha = ui_config_.text_border_alpha;
    }
    if (!el.text_border_size.has_value()) {
        el.text_border_size = ui_config_.text_border_size;
    }
    return el;
}

void VisualizationWindow::GenerateElementCommands(
    const ElementConfig& element,
    const GameStateSnapshot& state,
    int64_t current_time_ms,
    RenderBatch& batch) const {
    const ElementConfig resolved_el = ResolveElementFont(element);
    auto content_px_rect = RelativeToPixelRect(resolved_el.rect);
    auto pad_px_rect = ComputePaddingPixelRect(
        resolved_el, content_px_rect);
    const float win_h = static_cast<float>(GetHeight());
    const float ref_h = win_h;
    const size_t cmd_start_idx = batch.commands.size();
    const float font_size_px = RichTextLayout::ComputePixelFontSize(
        resolved_el.font_size, win_h);

    const int resolved_team_id =
        (resolved_el.type == "team_scorecard" ||
         resolved_el.type == "team_roster" ||
         resolved_el.type == "team_logo" ||
         resolved_el.type == "team_name" ||
         resolved_el.type == "team_score")
            ? ScorecardHelper::ResolveEffectiveTeamId(
                  state, resolved_el.team_index)
            : ScorecardHelper::ResolveTeamId(state, resolved_el.team_index);

    if (resolved_el.shake_on_down.IsEnabled() &&
        IsTopLevelPlayerElementType(resolved_el.type)) {
        bool should_shake = false;
        if (resolved_el.type == "player_profile_picture") {
            const PlayerSnapshot* target_player = nullptr;
            for (const auto& [pid, p] : state.players) {
                if (!p.is_dummy &&
                    (resolved_el.team_index < 0 ||
                     p.team_id == resolved_team_id)) {
                    if (!target_player) {
                        target_player = &p;
                    }
                    if (!p.picture_url.empty()) {
                        target_player = &p;
                        break;
                    }
                }
            }
            if (target_player != nullptr) {
                should_shake = ShouldShakeOnDown(*target_player);
            }
        } else if (resolved_el.type == "elimination_image") {
            PlayerSnapshot sample_player{
                11, "AlphaCommander", "#101", 1, "commander",
                8200, 0, 45, 3, 20, 0, 4, false};
            for (const auto& [pid, p] : state.players) {
                if (!p.is_dummy &&
                    (resolved_el.team_index < 0 ||
                     p.team_id == resolved_team_id)) {
                    sample_player = p;
                    break;
                }
            }
            should_shake = ShouldShakeOnDown(sample_player);
        } else {
            PlayerSnapshot sample_player{
                11, "AlphaCommander", "#101", 1, "commander",
                8200, 12, 45, 3, 20, 2, 0, false};
            for (const auto& [pid, p] : state.players) {
                if (!p.is_dummy) {
                    sample_player = p;
                    break;
                }
            }
            should_shake = ShouldShakeOnDown(sample_player);
        }

        const std::string el_key = std::to_string(config_.id) +
            "_top_" + resolved_el.type +
            "_z_" + std::to_string(resolved_el.z_position) +
            "_" + std::to_string(resolved_el.rect[0]) +
            "_" + std::to_string(resolved_el.rect[1]);
        const auto el_shake = ComputeShakeOffset(
            shake_tracker_,
            el_key,
            should_shake,
            resolved_el.shake_on_down,
            current_time_ms);
        content_px_rect[0] += el_shake.first;
        content_px_rect[1] += el_shake.second;
        pad_px_rect[0] += el_shake.first;
        pad_px_rect[1] += el_shake.second;
    }

    if (resolved_el.type != "team_scorecard" &&
        resolved_el.type != "game_scorecard" &&
        resolved_el.type != "team_roster" &&
        resolved_el.type != "player_hud") {
        GenerateBackgroundCommands(
            resolved_el.background,
            pad_px_rect,
            resolved_team_id,
            state,
            batch);
    }

    if (resolved_el.type == "team_point_diff") {
        std::string leading_rgb;
        const std::string diff_str = RichTextLayout::ComputeTeamPointDiff(
            state, &leading_rgb);
        if (!diff_str.empty()) {
            ElementConfig text_el = resolved_el;
            if (text_el.text.empty()) {
                text_el.text = "{team_point_diff}";
            }
            if (!leading_rgb.empty()) {
                text_el.color = leading_rgb;
            }
            TextComponent::GenerateUserTextCommands(
                text_el,
                state,
                content_px_rect,
                static_cast<float>(GetHeight()),
                batch);
        }
    } else if (resolved_el.type == "team_name") {
        std::string team_rgb;
        if (resolved_team_id > 0) {
            auto tit = state.teams.find(resolved_team_id);
            if (tit != state.teams.end()) {
                team_rgb = tit->second.rgb;
            }
        }
        EmitTeamNameElementCommands(
            resolved_el,
            state,
            resolved_team_id,
            team_rgb,
            content_px_rect,
            static_cast<float>(GetHeight()),
            batch);
    } else if (resolved_el.type == "team_score") {
        std::string team_rgb;
        if (resolved_team_id > 0) {
            auto tit = state.teams.find(resolved_team_id);
            if (tit != state.teams.end()) {
                team_rgb = tit->second.rgb;
            }
        }
        EmitTeamScoreElementCommands(
            resolved_el,
            state,
            resolved_team_id,
            team_rgb,
            content_px_rect,
            static_cast<float>(GetHeight()),
            batch);
    } else if (preview_template_.has_value() &&
               (preview_template_->type == "player_hud" ||
                preview_template_->type == "player_profile" ||
                preview_template_->type == "scorecard_row") &&
               (resolved_el.type == "user_text" ||
                resolved_el.type == "user_image" ||
                resolved_el.type == "image")) {
        const PlayerSnapshot preview_player =
            ResolvePlayerHudPreviewPlayer(state);
        std::string team_rgb = "#FF5000";
        const auto tit = state.teams.find(preview_player.team_id);
        if (tit != state.teams.end() && !tit->second.rgb.empty()) {
            team_rgb = tit->second.rgb;
        }
        const std::string resolved_team_name = !preview_player.team_name.empty()
            ? preview_player.team_name
            : ScorecardHelper::ResolveTeamName(state, preview_player.team_id);
        EmitPlayerContextElementCommands(
            resolved_el,
            preview_player,
            state,
            team_rgb,
            resolved_team_name,
            content_px_rect,
            static_cast<float>(GetHeight()),
            false,
            batch);
    } else if (resolved_el.type == "user_text" ||
        resolved_el.type == "competition_name" ||
        resolved_el.type == "competition_team_1_name" ||
        resolved_el.type == "competition_team_2_name" ||
        resolved_el.type == "next_scheduled_game_team_1_name" ||
        resolved_el.type == "next_scheduled_game_team_2_name") {
        ElementConfig text_el = resolved_el;
        if (text_el.text.empty() && text_el.type != "user_text") {
            text_el.text = "{" + text_el.type + "}";
        }
        TextComponent::GenerateUserTextCommands(
            text_el,
            state,
            content_px_rect,
            static_cast<float>(GetHeight()),
            batch);
    } else if (resolved_el.type == "game_timer") {
        GenerateGameTimerCommands(resolved_el, state, current_time_ms, batch);
    } else if (resolved_el.type == "game_momentum") {
        GameMomentumComponent::GenerateCommands(
            resolved_el,
            state,
            content_px_rect,
            current_time_ms,
            batch);
    } else if (resolved_el.type == "user_image" ||
               resolved_el.type == "image") {
        if (!resolved_el.image_file.empty()) {
            RenderCommand cmd;
            cmd.type = RenderCommand::Type::TexturedQuad;
            cmd.pixel_rect = content_px_rect;
            cmd.texture_asset = resolved_el.image_file;
            cmd.opacity = resolved_el.opacity;
            ApplyFitSettings(cmd, resolved_el);
            cmd.aliasing = resolved_el.aliasing.empty()
                ? "trilinear" : resolved_el.aliasing;
            if (resolved_el.tint_team_color > 0.0f &&
                resolved_team_id > 0) {
                auto tit = state.teams.find(resolved_team_id);
                if (tit != state.teams.end()) {
                    cmd.color_rgba = ScorecardHelper::ComputeTeamTint(
                        tit->second.rgb, resolved_el.tint_team_color);
                }
            }
            batch.commands.push_back(cmd);
        }
    } else if (resolved_el.type == "map") {
        // Pre-load and cache map definition and resolve target user_image.
        // Map overlay rendering will be added in future updates.
        if (!resolved_el.map_definition_file.empty()) {
            (void)GetOrLoadMapDefinition(resolved_el.map_definition_file);
        }
        if (!resolved_el.map_image_name.empty()) {
            (void)MapDefinition::FindTargetUserImage(
                GetActiveElements(), resolved_el.map_image_name);
        }
    } else if (resolved_el.type == "movie" ||
               resolved_el.type == "user_movie") {
        if (!resolved_el.movie_file.empty()) {
            RenderCommand cmd;
            cmd.type = RenderCommand::Type::TexturedQuad;
            cmd.pixel_rect = content_px_rect;
            cmd.texture_asset = resolved_el.movie_file;
            cmd.opacity = resolved_el.opacity;
            ApplyFitSettings(cmd, resolved_el);
            cmd.is_movie = true;
            cmd.playback_speed = resolved_el.playback_speed;
            if (resolved_el.tint_team_color > 0.0f &&
                resolved_team_id > 0) {
                auto tit = state.teams.find(resolved_team_id);
                if (tit != state.teams.end()) {
                    cmd.color_rgba = ScorecardHelper::ComputeTeamTint(
                        tit->second.rgb, resolved_el.tint_team_color);
                }
            }
            batch.commands.push_back(cmd);
        }
    } else if (resolved_el.type == "feed") {
        RenderCommand cmd;
        cmd.type = RenderCommand::Type::TexturedQuad;
        cmd.pixel_rect = content_px_rect;
        cmd.texture_asset = resolved_el.feed_name;
        cmd.opacity = resolved_el.opacity;
        ApplyFitSettings(cmd, resolved_el);
        cmd.is_feed = true;
        batch.commands.push_back(cmd);
    } else if (resolved_el.type == "group") {
        std::vector<const ElementConfig*> ordered_children;
        ordered_children.reserve(resolved_el.elements.size());
        for (const auto& child : resolved_el.elements) {
            ordered_children.push_back(&child);
        }
        std::stable_sort(
            ordered_children.begin(),
            ordered_children.end(),
            [](const ElementConfig* a, const ElementConfig* b) {
                return a->z_position < b->z_position;
            });
        for (const auto* child : ordered_children) {
            ElementConfig child_abs = *child;
            child_abs.rect[0] += resolved_el.rect[0];
            child_abs.rect[1] += resolved_el.rect[1];
            GenerateElementCommands(child_abs, state, current_time_ms, batch);
        }
    } else if (resolved_el.type == "team_scorecard") {
        if (resolved_team_id > 0) {
            GenerateTeamScorecardCommands(
                resolved_el, resolved_team_id, state, current_time_ms, batch);
        }
    } else if (resolved_el.type == "game_scorecard") {
        GenerateGameScorecardCommands(
            resolved_el, state, current_time_ms, batch);
    } else if (resolved_el.type == "team_roster") {
        if (resolved_team_id > 0) {
            GenerateTeamRosterCommands(
                resolved_el, resolved_team_id, state, current_time_ms, batch);
        }
    } else if (resolved_el.type == "event_scroller") {
        GenerateEventScrollerCommands(
            resolved_el, state, current_time_ms, batch);
    } else if (resolved_el.type == "important_game_messages" ||
               resolved_el.type == "messages_display") {
        GenerateImportantMessagesCommands(
            resolved_el, state, current_time_ms, batch);
    } else if (resolved_el.type == "player_profile_picture") {
        RenderCommand cmd;
        cmd.type = RenderCommand::Type::TexturedQuad;
        cmd.pixel_rect = content_px_rect;
        std::string pic = resolved_el.image_file;
        if (pic.empty()) {
            for (const auto& [pid, p] : state.players) {
                if (!p.is_dummy && !p.picture_url.empty()) {
                    if (resolved_el.team_index < 0 ||
                        p.team_id == resolved_team_id) {
                        pic = p.picture_url;
                        break;
                    }
                }
            }
        }
        if (pic.empty()) {
            pic = kDefaultProfilePictureAsset;
        }
        cmd.texture_asset = pic;
        cmd.texture_cache_subdir = TextureDownloader::kPlayerImagesSubdir;
        cmd.opacity = resolved_el.opacity;
        ApplyFitSettings(cmd, resolved_el);
        cmd.aliasing = resolved_el.aliasing.empty()
            ? "trilinear" : resolved_el.aliasing;
        if (resolved_el.tint_team_color > 0.0f &&
            resolved_team_id > 0) {
            auto tit = state.teams.find(resolved_team_id);
            if (tit != state.teams.end()) {
                cmd.color_rgba = ScorecardHelper::ComputeTeamTint(
                    tit->second.rgb, resolved_el.tint_team_color);
            }
        }
        batch.commands.push_back(cmd);
    } else if (resolved_el.type == "team_logo") {
        const int team_id = resolved_team_id;
        std::string logo;
        if (team_id > 0) {
            auto tit = state.teams.find(team_id);
            if (tit != state.teams.end()) {
                for (int pid : tit->second.player_ids) {
                    auto pit = state.players.find(pid);
                    if (pit != state.players.end() && !pit->second.is_dummy &&
                        !pit->second.team_logo_url.empty()) {
                        logo = pit->second.team_logo_url;
                        break;
                    }
                }
            }
            if (logo.empty()) {
                for (const auto& [pid, p] : state.players) {
                    if (!p.is_dummy && p.team_id == team_id &&
                        !p.team_logo_url.empty()) {
                        logo = p.team_logo_url;
                        break;
                    }
                }
            }
        }
        if (logo.empty()) {
            logo = resolved_el.image_file.empty()
                ? "assets/ball.png"
                : resolved_el.image_file;
        }
        RenderCommand cmd;
        cmd.type = RenderCommand::Type::TexturedQuad;
        cmd.pixel_rect = content_px_rect;
        cmd.texture_asset = logo;
        cmd.texture_cache_subdir = TextureDownloader::kTeamLogosSubdir;
        cmd.opacity = resolved_el.opacity;
        ApplyFitSettings(cmd, resolved_el);
        cmd.aliasing = resolved_el.aliasing.empty()
            ? "trilinear" : resolved_el.aliasing;
        if (resolved_el.tint_team_color > 0.0f && team_id > 0) {
            auto tit = state.teams.find(team_id);
            if (tit != state.teams.end()) {
                cmd.color_rgba = ScorecardHelper::ComputeTeamTint(
                    tit->second.rgb, resolved_el.tint_team_color);
            }
        }
        batch.commands.push_back(cmd);
    } else if (resolved_el.type == "elimination_image") {
        PlayerSnapshot sample_player{
            11, "AlphaCommander", "#101", 1, "commander",
            8200, 0, 45, 3, 20, 0, 4, false};
        for (const auto& [pid, p] : state.players) {
            if (!p.is_dummy && (resolved_el.team_index < 0 ||
                                p.team_id == resolved_team_id)) {
                sample_player = p;
                break;
            }
        }
        const bool is_eliminated = !sample_player.is_dummy &&
            (sample_player.lives <= 0 || sample_player.state == 4);
        if (is_eliminated) {
            RenderCommand cmd;
            cmd.type = RenderCommand::Type::TexturedQuad;
            cmd.pixel_rect = content_px_rect;
            cmd.texture_asset = !resolved_el.image_file.empty()
                ? resolved_el.image_file
                : kDefaultEliminationImageAsset;
            cmd.opacity = resolved_el.opacity;
            ApplyFitSettings(cmd, resolved_el);
            cmd.aliasing = resolved_el.aliasing.empty()
                ? "trilinear" : resolved_el.aliasing;
            if (resolved_el.tint_team_color > 0.0f &&
                resolved_team_id > 0) {
                auto tit = state.teams.find(resolved_team_id);
                if (tit != state.teams.end()) {
                    cmd.color_rgba = ScorecardHelper::ComputeTeamTint(
                        tit->second.rgb, resolved_el.tint_team_color);
                }
            }
            batch.commands.push_back(cmd);
        }
    } else if (resolved_el.type == "player_hud") {
        const TemplateConfig* hud_tmpl =
            FindTemplate(resolved_el.player_hud_template_id);
        if (!hud_tmpl || hud_tmpl->type != "player_hud") {
            return;
        }
        const auto resolved_player =
            ResolvePlayerForPlayerHud(resolved_el, state);
        if (!resolved_player.has_value()) {
            return;
        }
        if (resolved_el.shake_on_down.IsEnabled()) {
            const std::string el_key = std::to_string(config_.id) +
                "_top_player_hud_z_" +
                std::to_string(resolved_el.z_position) +
                "_" + std::to_string(resolved_el.rect[0]) +
                "_" + std::to_string(resolved_el.rect[1]);
            const auto el_shake = ComputeShakeOffset(
                shake_tracker_,
                el_key,
                ShouldShakeOnDown(*resolved_player),
                resolved_el.shake_on_down,
                current_time_ms);
            content_px_rect[0] += el_shake.first;
            content_px_rect[1] += el_shake.second;
            pad_px_rect[0] += el_shake.first;
            pad_px_rect[1] += el_shake.second;
        }
        if (resolved_el.background.enabled) {
            GenerateBackgroundCommands(
                resolved_el.background,
                pad_px_rect,
                resolved_player->team_id,
                state,
                batch);
        }
        RenderPlayerHud(
            *hud_tmpl,
            *resolved_player,
            content_px_rect,
            state,
            current_time_ms,
            batch);
        if (resolved_el.border.IsEnabled()) {
            GenerateBorderCommands(
                resolved_el.border,
                pad_px_rect,
                resolved_player->team_id,
                state,
                batch);
        }
        return;
    } else if (resolved_el.type == "player_hud_downtime_bar") {
        const PlayerSnapshot hud_player =
            ResolvePlayerHudPreviewPlayer(state);
        if (!GeneratePlayerHudDowntimeBarCommands(
                resolved_el,
                hud_player,
                content_px_rect,
                state,
                current_time_ms,
                batch)) {
            batch.commands.resize(cmd_start_idx);
            return;
        }
    } else if (resolved_el.type == "player_hud_border") {
        const PlayerSnapshot hud_player =
            ResolvePlayerHudPreviewPlayer(state);
        if (!GeneratePlayerHudBorderCommands(
                resolved_el,
                hud_player,
                content_px_rect,
                state,
                current_time_ms,
                batch)) {
            batch.commands.resize(cmd_start_idx);
            return;
        }
    } else if (resolved_el.type == "player_hud_player_events") {
        const PlayerSnapshot hud_player =
            ResolvePlayerHudPreviewPlayer(state);
        GeneratePlayerHudPlayerEventsCommands(
            resolved_el,
            hud_player,
            content_px_rect,
            static_cast<float>(GetHeight()),
            current_time_ms,
            batch);
    } else {
        // Player elements: player_name, player_role, player_score, etc.
        PlayerSnapshot sample_player{
            11, "AlphaCommander", "#101", 1, "commander",
            8200, 12, 45, 3, 20, 2, 0, false};
        std::string team_color = "#FF5000";

        for (const auto& [pid, p] : state.players) {
            if (!p.is_dummy) {
                sample_player = p;
                auto tit = state.teams.find(p.team_id);
                if (tit != state.teams.end()) {
                    team_color = tit->second.rgb;
                }
                break;
            }
        }
        TextComponent::GeneratePlayerElementCommands(
            resolved_el,
            sample_player,
            team_color,
            content_px_rect,
            static_cast<float>(GetHeight()),
            batch,
            state.game_type,
            state.center_name);
    }

    if (resolved_el.border.IsEnabled()) {
        const float border_radius_px =
            std::max(0.0f, resolved_el.border.roundness * ref_h);
        const float px_l = pad_px_rect[0];
        const float px_t = pad_px_rect[1];
        const float px_r = pad_px_rect[0] + pad_px_rect[2];
        const float px_b = pad_px_rect[1] + pad_px_rect[3];
        for (size_t i = cmd_start_idx; i < batch.commands.size(); ++i) {
            auto& cmd = batch.commands[i];
            if (cmd.type != RenderCommand::Type::SolidQuad &&
                cmd.type != RenderCommand::Type::TexturedQuad) {
                continue;
            }
            const float cl = std::max(px_l, cmd.pixel_rect[0]);
            const float ct = std::max(px_t, cmd.pixel_rect[1]);
            const float cr =
                std::min(px_r, cmd.pixel_rect[0] + cmd.pixel_rect[2]);
            const float cb =
                std::min(px_b, cmd.pixel_rect[1] + cmd.pixel_rect[3]);
            cmd.pixel_rect = {
                cl,
                ct,
                std::max(0.0f, cr - cl),
                std::max(0.0f, cb - ct)
            };
            if (border_radius_px > 0.0f) {
                const float min_inset = std::max(
                    0.0f,
                    std::min({
                        cmd.pixel_rect[0] - px_l,
                        px_r - (cmd.pixel_rect[0] + cmd.pixel_rect[2]),
                        cmd.pixel_rect[1] - px_t,
                        px_b - (cmd.pixel_rect[1] + cmd.pixel_rect[3])
                    }));
                cmd.corner_radius = std::max(
                    cmd.corner_radius,
                    std::max(0.0f, border_radius_px - min_inset));
            }
        }
    }

    GenerateBorderCommands(
        resolved_el.border, pad_px_rect, resolved_team_id, state, batch);
}

void VisualizationWindow::GenerateBorderCommands(
    const BorderConfig& border,
    const std::array<float, 4>& pixel_rect,
    int team_id,
    const GameStateSnapshot& state,
    RenderBatch& batch) const {
    if (!border.IsEnabled()) {
        return;
    }

    const float win_h = static_cast<float>(GetHeight());
    const float ref_h = win_h;

    std::string team_rgb;
    if (team_id > 0) {
        auto tit = state.teams.find(team_id);
        if (tit != state.teams.end()) {
            team_rgb = tit->second.rgb;
        }
    }

    auto rgba = ScorecardHelper::ParseHexColor(
        border.color.empty() ? "#ffffff" : border.color, 1.0f);
    if (border.tint_team_color > 0.0f && !team_rgb.empty()) {
        const auto tint = ScorecardHelper::ComputeTeamTint(
            team_rgb, border.tint_team_color);
        rgba[0] *= tint[0];
        rgba[1] *= tint[1];
        rgba[2] *= tint[2];
    }

    RenderCommand cmd;
    cmd.type = RenderCommand::Type::Border;
    cmd.pixel_rect = pixel_rect;
    cmd.color_rgba = rgba;
    cmd.border_thickness_px = std::max(0.0f, border.thickness * ref_h);
    cmd.border_hardness = std::clamp(border.hardness, 0.0f, 1.0f);
    cmd.corner_radius = std::max(0.0f, border.roundness * ref_h);
    batch.commands.push_back(cmd);
}

void VisualizationWindow::GenerateBackgroundCommands(
    const BackgroundConfig& bg,
    const std::array<float, 4>& pixel_rect,
    int team_id,
    const GameStateSnapshot& state,
    RenderBatch& batch) const {
    if (!bg.enabled) {
        return;
    }

    const float win_h = static_cast<float>(GetHeight());
    const float scaled_radius =
        RichTextLayout::ComputePixelCornerRadius(bg.corner_radius, win_h);
    const float alpha = std::clamp(bg.opacity, 0.0f, 1.0f);

    std::string team_rgb;
    if (team_id > 0) {
        auto tit = state.teams.find(team_id);
        if (tit != state.teams.end()) {
            team_rgb = tit->second.rgb;
        }
    }

    // 1. Solid color background
    const bool tint_only_fallback =
        bg.color.empty() && bg.image_file.empty() && bg.movie_file.empty() &&
        bg.tint_team_color > 0.0f && !team_rgb.empty();
    if (!bg.color.empty() || tint_only_fallback) {
        auto rgba = ScorecardHelper::ParseHexColor(
            bg.color.empty() ? "#ffffff" : bg.color, 1.0f);
        if (bg.tint_team_color > 0.0f && !team_rgb.empty()) {
            const auto tint = ScorecardHelper::ComputeTeamTint(
                team_rgb, bg.tint_team_color);
            rgba[0] *= tint[0];
            rgba[1] *= tint[1];
            rgba[2] *= tint[2];
        }
        rgba[3] *= alpha;
        RenderCommand cmd;
        cmd.type = RenderCommand::Type::SolidQuad;
        cmd.pixel_rect = pixel_rect;
        cmd.color_rgba = rgba;
        cmd.corner_radius = scaled_radius;
        batch.commands.push_back(cmd);
    }

    // 2. Video background
    if (!bg.movie_file.empty()) {
        RenderCommand cmd;
        cmd.type = RenderCommand::Type::TexturedQuad;
        cmd.pixel_rect = pixel_rect;
        cmd.texture_asset = bg.movie_file;
        cmd.opacity = alpha;
        ApplyFitSettings(cmd, bg);
        cmd.is_movie = true;
        cmd.playback_speed = bg.playback_speed;
        cmd.corner_radius = scaled_radius;
        if (bg.tint_team_color > 0.0f && !team_rgb.empty()) {
            cmd.color_rgba = ScorecardHelper::ComputeTeamTint(
                team_rgb, bg.tint_team_color);
        }
        batch.commands.push_back(cmd);
    }

    // 3. Image background
    if (!bg.image_file.empty()) {
        RenderCommand cmd;
        cmd.type = RenderCommand::Type::TexturedQuad;
        cmd.pixel_rect = pixel_rect;
        cmd.texture_asset = bg.image_file;
        cmd.opacity = alpha;
        ApplyFitSettings(cmd, bg);
        cmd.aliasing = bg.aliasing.empty() ? "trilinear" : bg.aliasing;
        cmd.corner_radius = scaled_radius;
        if (bg.tint_team_color > 0.0f && !team_rgb.empty()) {
            cmd.color_rgba = ScorecardHelper::ComputeTeamTint(
                team_rgb, bg.tint_team_color);
        }
        batch.commands.push_back(cmd);
    }
}

void VisualizationWindow::GenerateGameTimerCommands(
    const ElementConfig& element,
    const GameStateSnapshot& state,
    int64_t current_time_ms,
    RenderBatch& batch) const {
    const auto px_rect = RelativeToPixelRect(element.rect);
    const float font_size_px = RichTextLayout::ComputePixelFontSize(
        element.font_size, static_cast<float>(GetHeight()));

    RenderCommand cmd;
    cmd.type = RenderCommand::Type::Text;
    cmd.pixel_rect = px_rect;
    const GameTimerMode mode = GameTimerElement::ParseMode(element.timer_mode);
    cmd.text = GameTimerElement::FormatTime(state, mode, current_time_ms);
    cmd.font = (element.font.empty() || element.font == "default")
        ? ui_config_.default_font
        : element.font;
    cmd.hex_color = element.color.empty() ? "#ffffff" : element.color;
    cmd.font_size_px = font_size_px;
    cmd.alignment = element.alignment.empty() ? "center" : element.alignment;
    cmd.vertical_alignment = element.vertical_alignment.empty()
        ? "middle"
        : element.vertical_alignment;
    cmd.black_outline = true;
    cmd.outline_alpha =
        element.text_border_alpha.value_or(ui_config_.text_border_alpha);
    cmd.outline_size_px =
        element.text_border_size.value_or(ui_config_.text_border_size);
    batch.commands.push_back(cmd);
}

float VisualizationWindow::ComputeTeamScorecardHeightPx(
    const ElementConfig& element,
    int team_id,
    const GameStateSnapshot& state) const {
    const float win_h = static_cast<float>(GetHeight());
    const auto base_px_rect = RelativeToPixelRect(element.rect);
    const float container_w_px = base_px_rect[2];

    float row_height_px = 32.0f;
    const TemplateConfig* row_tmpl = FindTemplate(element.row_template_id);
    if (row_tmpl) {
        row_height_px = container_w_px / row_tmpl->GetAspectRatioValue();
    }

    const float scaled_spacing =
        RichTextLayout::ComputePixelVerticalSpacing(
            element.vertical_spacing, win_h);
    float height = 0.0f;

    const TemplateConfig* header_tmpl =
        FindTemplate(element.header_template_id);
    if (header_tmpl != nullptr && !header_tmpl->elements.empty()) {
        const float header_height_px =
            container_w_px / header_tmpl->GetAspectRatioValue();
        const float h_mar_v =
            (header_tmpl->margin.up + header_tmpl->margin.down) *
            header_height_px;
        height += header_height_px + h_mar_v + 4.0f + scaled_spacing;
    }

    const PlayerSortOrder sort_order =
        ScorecardHelper::ParsePlayerSortOrder(element.sort_order);
    const auto player_ids = ScorecardHelper::GetSortedPlayerIds(
        state, team_id, sort_order, element.add_totals);

    if (!player_ids.empty()) {
        const float r_mar_v = row_tmpl
            ? (row_tmpl->margin.up + row_tmpl->margin.down) * row_height_px
            : 0.0f;
        const float row_spacing = 2.0f + scaled_spacing;
        height += static_cast<float>(player_ids.size()) *
            (row_height_px + r_mar_v + row_spacing);
    }

    return height;
}

void VisualizationWindow::GenerateTeamScorecardCommands(
    const ElementConfig& element,
    int team_id,
    const GameStateSnapshot& state,
    int64_t current_time_ms,
    RenderBatch& batch) const {
    const auto it = state.teams.find(team_id);
    if (it == state.teams.end()) return;
    const auto& team = it->second;

    const auto base_px_rect = RelativeToPixelRect(element.rect);
    const auto pad_px_rect = ComputePaddingPixelRect(element, base_px_rect);
    GenerateBackgroundCommands(
        element.background, pad_px_rect, team_id, state, batch);

    const float win_h = static_cast<float>(GetHeight());

    const TemplateConfig* header_tmpl =
        FindTemplate(element.header_template_id);
    const TemplateConfig* row_tmpl =
        FindTemplate(element.row_template_id);

    const float row_width_px = base_px_rect[2];
    const float row_height_px = row_tmpl
        ? (row_width_px / row_tmpl->GetAspectRatioValue())
        : 32.0f;

    const float header_width_px = base_px_rect[2];
    const float header_height_px = header_tmpl
        ? (header_width_px / header_tmpl->GetAspectRatioValue())
        : row_height_px;

    const float header_offset_x = 0.0f;
    const float row_offset_x = 0.0f;

    const float scaled_spacing =
        RichTextLayout::ComputePixelVerticalSpacing(
            element.vertical_spacing, win_h);
    float current_y = base_px_rect[1];

    // Optional header template
    if (header_tmpl != nullptr && !header_tmpl->elements.empty()) {
        const float h_mar_u = header_tmpl->margin.up * header_height_px;
        const float h_mar_d = header_tmpl->margin.down * header_height_px;
        const std::array<float, 4> header_rect{
            base_px_rect[0] + header_offset_x,
            current_y + h_mar_u,
            header_width_px,
            header_height_px
        };
        const auto header_pad_rect = ComputePaddingRect(
            header_rect, header_tmpl->padding, header_width_px, header_height_px);
        GenerateBackgroundCommands(
            header_tmpl->background, header_pad_rect, team_id, state, batch);

        const auto header_order = GetZSortedElementIndices(
            header_tmpl->elements);
        for (size_t h_idx : header_order) {
            const auto& hel = header_tmpl->elements[h_idx];
            std::array<float, 4> hp_rect{
                header_rect[0] + (hel.rect[0] * header_width_px),
                header_rect[1] + (hel.rect[1] * header_height_px),
                hel.rect[2] * header_width_px,
                hel.rect[3] * header_height_px
            };
            if (hel.background.enabled) {
                const auto hel_pad_rect = ComputePaddingRect(
                    hp_rect, hel.padding, header_width_px, header_height_px);
                GenerateBackgroundCommands(
                    hel.background, hel_pad_rect, team_id, state, batch);
            }
            if (hel.type == "user_image" || hel.type == "image") {
                if (!hel.image_file.empty()) {
                    RenderCommand cmd;
                    cmd.type = RenderCommand::Type::TexturedQuad;
                    cmd.pixel_rect = hp_rect;
                    cmd.texture_asset = hel.image_file;
                    cmd.opacity = hel.opacity;
                    ApplyFitSettings(cmd, hel);
                    cmd.aliasing = hel.aliasing.empty()
                        ? "trilinear" : hel.aliasing;
                    if (hel.tint_team_color > 0.0f) {
                        cmd.color_rgba = ScorecardHelper::ComputeTeamTint(
                            team.rgb, hel.tint_team_color);
                    }
                    batch.commands.push_back(cmd);
                }
            } else if (hel.type == "movie" || hel.type == "user_movie") {
                if (!hel.movie_file.empty()) {
                    RenderCommand cmd;
                    cmd.type = RenderCommand::Type::TexturedQuad;
                    cmd.pixel_rect = hp_rect;
                    cmd.texture_asset = hel.movie_file;
                    cmd.opacity = hel.opacity;
                    ApplyFitSettings(cmd, hel);
                    cmd.is_movie = true;
                    cmd.playback_speed = hel.playback_speed;
                    if (hel.tint_team_color > 0.0f) {
                        cmd.color_rgba = ScorecardHelper::ComputeTeamTint(
                            team.rgb, hel.tint_team_color);
                    }
                    batch.commands.push_back(cmd);
                }
            } else if (hel.type == "team_name") {
                EmitTeamNameElementCommands(
                    ResolveElementFont(hel),
                    state,
                    team_id,
                    team.rgb,
                    hp_rect,
                    header_height_px,
                    batch);
            } else if (hel.type == "team_score") {
                EmitTeamScoreElementCommands(
                    ResolveElementFont(hel),
                    state,
                    team_id,
                    team.rgb,
                    hp_rect,
                    header_height_px,
                    batch);
            } else {
                TextComponent::GenerateCommands(
                    ResolveElementFont(hel),
                    hel.text.empty() ? "PLAYER" : hel.text,
                    hp_rect,
                    team.rgb,
                    false,
                    header_height_px,
                    batch);
            }
            if (hel.border.IsEnabled()) {
                const auto hel_pad_rect = ComputePaddingRect(
                    hp_rect, hel.padding, header_width_px, header_height_px);
                GenerateBorderCommands(
                    hel.border, hel_pad_rect, team_id, state, batch);
            }
        }
        GenerateBorderCommands(
            header_tmpl->border, header_pad_rect, team_id, state, batch);
        current_y += h_mar_u + header_height_px + h_mar_d + 4.0f + scaled_spacing;
    }

    const float start_players_y = current_y;

    // Sorted player rows
    const PlayerSortOrder sort_order =
        ScorecardHelper::ParsePlayerSortOrder(element.sort_order);
    const auto player_ids = ScorecardHelper::GetSortedPlayerIds(
        state, team_id, sort_order, element.add_totals);

    const std::string list_key =
        std::to_string(config_.id) + "_team_" + std::to_string(team_id);

    const float r_mar_u = row_tmpl ? (row_tmpl->margin.up * row_height_px) : 0.0f;
    const float r_mar_d = row_tmpl ? (row_tmpl->margin.down * row_height_px) : 0.0f;
    const float row_spacing = 2.0f + scaled_spacing;
    const std::vector<size_t> row_order = row_tmpl
        ? GetZSortedElementIndices(row_tmpl->elements)
        : std::vector<size_t>{};
    for (size_t row_idx = 0; row_idx < player_ids.size(); ++row_idx) {
        int pid = player_ids[row_idx];
        auto pit = state.players.find(pid);
        if (pit == state.players.end()) continue;
        const auto& player = pit->second;

        const float target_row_y = start_players_y +
            static_cast<float>(row_idx) *
                (row_height_px + r_mar_u + r_mar_d + row_spacing);

        const std::string player_anim =
            !element.player_change_animation.empty()
                ? element.player_change_animation
                : (!element.change_animation.empty()
                       ? element.change_animation
                       : "none");
        const float player_dur =
            element.player_animation_duration > 0.0f
                ? element.player_animation_duration
                : (element.animation_duration > 0.0f
                       ? element.animation_duration
                       : 0.5f);

        const float row_y = list_animation_tracker_.GetAnimatedPosition(
            list_key,
            pid,
            target_row_y,
            current_time_ms,
            player_anim,
            player_dur);

        const bool should_shake = ShouldShakeOnDown(player);
        const std::string sc_key = std::to_string(config_.id) +
            "_sc_" + std::to_string(team_id) +
            "_z_" + std::to_string(element.z_position) +
            "_rt_" + std::to_string(element.row_template_id) +
            "_p_" + std::to_string(player.id);
        const auto sc_shake = ComputeShakeOffset(
            shake_tracker_,
            sc_key,
            should_shake,
            element.shake_on_down,
            current_time_ms);

        std::pair<float, float> tmpl_shake{0.0f, 0.0f};
        if (row_tmpl != nullptr && row_tmpl->shake_on_down.IsEnabled()) {
            const std::string tmpl_key = std::to_string(config_.id) +
                "_sc_tmpl_" + std::to_string(row_tmpl->id) +
                "_t_" + std::to_string(team_id) +
                "_p_" + std::to_string(player.id);
            tmpl_shake = ComputeShakeOffset(
                shake_tracker_,
                tmpl_key,
                should_shake,
                row_tmpl->shake_on_down,
                current_time_ms);
        }
        const float row_shake_x = sc_shake.first + tmpl_shake.first;
        const float row_shake_y = sc_shake.second + tmpl_shake.second;

        if (row_tmpl != nullptr && !row_tmpl->elements.empty()) {
            const std::array<float, 4> row_rect{
                base_px_rect[0] + row_offset_x + row_shake_x,
                row_y + r_mar_u + row_shake_y,
                row_width_px,
                row_height_px
            };
            const auto row_pad_rect = ComputePaddingRect(
                row_rect, row_tmpl->padding, row_width_px, row_height_px);
            GenerateBackgroundCommands(
                row_tmpl->background, row_pad_rect, team_id, state, batch);

            for (size_t rel_idx : row_order) {
                const auto& rel = row_tmpl->elements[rel_idx];
                std::pair<float, float> el_shake{0.0f, 0.0f};
                if (rel.shake_on_down.IsEnabled()) {
                    const std::string el_key = std::to_string(config_.id) +
                        "_sc_tmpl_" + std::to_string(row_tmpl->id) +
                        "_t_" + std::to_string(team_id) +
                        "_p_" + std::to_string(player.id) +
                        "_el_" + std::to_string(rel_idx);
                    el_shake = ComputeShakeOffset(
                        shake_tracker_,
                        el_key,
                        should_shake,
                        rel.shake_on_down,
                        current_time_ms);
                }
                std::array<float, 4> rpx_rect{
                    row_rect[0] + (rel.rect[0] * row_width_px) +
                        el_shake.first,
                    row_rect[1] + (rel.rect[1] * row_height_px) +
                        el_shake.second,
                    rel.rect[2] * row_width_px,
                    rel.rect[3] * row_height_px
                };
                if (rel.background.enabled) {
                    const auto rel_pad_rect = ComputePaddingRect(
                        rpx_rect, rel.padding, row_width_px, row_height_px);
                    GenerateBackgroundCommands(
                        rel.background, rel_pad_rect, team_id, state, batch);
                }
                if (rel.type == "user_image" || rel.type == "image") {
                    if (!rel.image_file.empty()) {
                        RenderCommand cmd;
                        cmd.type = RenderCommand::Type::TexturedQuad;
                        cmd.pixel_rect = rpx_rect;
                        cmd.texture_asset = rel.image_file;
                        cmd.opacity = rel.opacity;
                        ApplyFitSettings(cmd, rel);
                        cmd.aliasing = rel.aliasing.empty()
                            ? "trilinear" : rel.aliasing;
                        if (rel.tint_team_color > 0.0f) {
                            cmd.color_rgba = ScorecardHelper::ComputeTeamTint(
                                team.rgb, rel.tint_team_color);
                        }
                        batch.commands.push_back(cmd);
                    }
                } else if (rel.type == "movie" || rel.type == "user_movie") {
                    if (!rel.movie_file.empty()) {
                        RenderCommand cmd;
                        cmd.type = RenderCommand::Type::TexturedQuad;
                        cmd.pixel_rect = rpx_rect;
                        cmd.texture_asset = rel.movie_file;
                        cmd.opacity = rel.opacity;
                        ApplyFitSettings(cmd, rel);
                        cmd.is_movie = true;
                        cmd.playback_speed = rel.playback_speed;
                        if (rel.tint_team_color > 0.0f) {
                            cmd.color_rgba = ScorecardHelper::ComputeTeamTint(
                                team.rgb, rel.tint_team_color);
                        }
                        batch.commands.push_back(cmd);
                    }
                } else if (rel.type == "player_profile_picture") {
                    if (!player.is_dummy) {
                        RenderCommand cmd;
                        cmd.type = RenderCommand::Type::TexturedQuad;
                        cmd.pixel_rect = rpx_rect;
                        std::string pic = !player.picture_url.empty()
                            ? player.picture_url
                            : (!rel.image_file.empty()
                                   ? rel.image_file
                                   : kDefaultProfilePictureAsset);
                        cmd.texture_asset = pic;
                        cmd.texture_cache_subdir =
                            TextureDownloader::kPlayerImagesSubdir;
                        cmd.opacity = rel.opacity;
                        ApplyFitSettings(cmd, rel);
                        cmd.aliasing = rel.aliasing.empty()
                            ? "trilinear" : rel.aliasing;
                        if (rel.tint_team_color > 0.0f) {
                            cmd.color_rgba = ScorecardHelper::ComputeTeamTint(
                                team.rgb, rel.tint_team_color);
                        }
                        batch.commands.push_back(cmd);
                    }
                } else if (rel.type == "team_logo") {
                    if (!player.is_dummy) {
                        RenderCommand cmd;
                        cmd.type = RenderCommand::Type::TexturedQuad;
                        cmd.pixel_rect = rpx_rect;
                        std::string logo = !player.team_logo_url.empty()
                            ? player.team_logo_url
                            : (!rel.image_file.empty()
                                   ? rel.image_file
                                   : "assets/ball.png");
                        cmd.texture_asset = logo;
                        cmd.texture_cache_subdir =
                            TextureDownloader::kTeamLogosSubdir;
                        cmd.opacity = rel.opacity;
                        ApplyFitSettings(cmd, rel);
                        cmd.aliasing = rel.aliasing.empty()
                            ? "trilinear" : rel.aliasing;
                        if (rel.tint_team_color > 0.0f) {
                            cmd.color_rgba = ScorecardHelper::ComputeTeamTint(
                                team.rgb, rel.tint_team_color);
                        }
                        batch.commands.push_back(cmd);
                    }
                } else if (rel.type == "team_name") {
                    EmitTeamNameElementCommands(
                        ResolveElementFont(rel),
                        state,
                        team_id,
                        team.rgb,
                        rpx_rect,
                        row_height_px,
                        batch);
                } else if (rel.type == "team_score") {
                    EmitTeamScoreElementCommands(
                        ResolveElementFont(rel),
                        state,
                        team_id,
                        team.rgb,
                        rpx_rect,
                        row_height_px,
                        batch);
                } else if (rel.type == "player_hud_downtime_bar") {
                    if (!player.is_dummy) {
                        GeneratePlayerHudDowntimeBarCommands(
                            rel,
                            player,
                            rpx_rect,
                            state,
                            current_time_ms,
                            batch);
                    }
                } else if (rel.type == "user_text") {
                    const std::string resolved_team_name =
                        !player.team_name.empty()
                            ? player.team_name
                            : ScorecardHelper::ResolveTeamName(state, team_id);
                    EmitPlayerContextUserTextCommands(
                        ResolveElementFont(rel),
                        player,
                        state,
                        team.rgb,
                        resolved_team_name,
                        rpx_rect,
                        row_height_px,
                        batch);
                } else {
                    TextComponent::GeneratePlayerElementCommands(
                        ResolveElementFont(rel),
                        player,
                        team.rgb,
                        rpx_rect,
                        row_height_px,
                        batch,
                        state.game_type,
                        state.center_name);
                }
                if (rel.border.IsEnabled()) {
                    const auto rel_pad_rect = ComputePaddingRect(
                        rpx_rect, rel.padding, row_width_px, row_height_px);
                    GenerateBorderCommands(
                        rel.border, rel_pad_rect, team_id, state, batch);
                }
            }
            GenerateBorderCommands(
                row_tmpl->border, row_pad_rect, team_id, state, batch);
        } else {
            // Default row formatting if no template specified
            ElementConfig d_name_el;
            d_name_el.type = "player_name";
            d_name_el.font =
                (element.font.empty() || element.font == "default")
                    ? ui_config_.default_font
                    : element.font;
            d_name_el.font_size = 18.0f;
            d_name_el.alignment = "left";
            d_name_el.text_border_alpha =
                element.text_border_alpha.value_or(ui_config_.text_border_alpha);
            d_name_el.text_border_size =
                element.text_border_size.value_or(ui_config_.text_border_size);
            TextComponent::GeneratePlayerElementCommands(
                d_name_el, player, team.rgb,
                {base_px_rect[0] + row_shake_x,
                 row_y + row_shake_y,
                 base_px_rect[2] * 0.60f,
                 row_height_px},
                static_cast<float>(GetHeight()), batch);

            ElementConfig d_score_el;
            d_score_el.type = "player_score";
            d_score_el.font =
                (element.font.empty() || element.font == "default")
                    ? ui_config_.default_font
                    : element.font;
            d_score_el.font_size = 18.0f;
            d_score_el.alignment = "right";
            d_score_el.text_border_alpha =
                element.text_border_alpha.value_or(ui_config_.text_border_alpha);
            d_score_el.text_border_size =
                element.text_border_size.value_or(ui_config_.text_border_size);
            TextComponent::GeneratePlayerElementCommands(
                d_score_el, player, team.rgb,
                {base_px_rect[0] + base_px_rect[2] * 0.65f + row_shake_x,
                 row_y + row_shake_y,
                 base_px_rect[2] * 0.35f, row_height_px},
                static_cast<float>(GetHeight()), batch);
        }
    }
}

void VisualizationWindow::GenerateGameScorecardCommands(
    const ElementConfig& element,
    const GameStateSnapshot& state,
    int64_t current_time_ms,
    RenderBatch& batch) const {
    const TeamSortOrder t_sort =
        ScorecardHelper::ParseTeamSortOrder(element.sort_order);
    const auto team_ids = ScorecardHelper::GetSortedTeamIds(state, t_sort);
    if (team_ids.empty()) return;

    const auto base_px_rect = RelativeToPixelRect(element.rect);
    const auto pad_px_rect = ComputePaddingPixelRect(element, base_px_rect);
    GenerateBackgroundCommands(
        element.background, pad_px_rect, -1, state, batch);

    const float win_h = static_cast<float>(GetHeight());
    const std::string team_list_key =
        std::to_string(config_.id) + "_game_teams";

    const std::string team_anim =
        !element.team_change_animation.empty()
            ? element.team_change_animation
            : (!element.change_animation.empty()
                   ? element.change_animation
                   : "none");
    const float team_dur =
        element.team_animation_duration > 0.0f
            ? element.team_animation_duration
            : (element.animation_duration > 0.0f
                   ? element.animation_duration
                   : 0.5f);

    if (element.orientation == "horizontal") {
        const float section_width_rel =
            1.0f / static_cast<float>(team_ids.size());

        for (size_t i = 0; i < team_ids.size(); ++i) {
            ElementConfig sub_el = element;
            sub_el.team_index = team_ids[i];
            sub_el.background = element.team_background;
            const float target_rel_x =
                element.rect[0] +
                (static_cast<float>(i) * section_width_rel * element.rect[2]);
            const float anim_rel_x =
                list_animation_tracker_.GetAnimatedPosition(
                    team_list_key,
                    team_ids[i],
                    target_rel_x,
                    current_time_ms,
                    team_anim,
                    team_dur);
            sub_el.rect[0] = anim_rel_x;
            sub_el.rect[2] = section_width_rel * element.rect[2];

            GenerateTeamScorecardCommands(
                sub_el, team_ids[i], state, current_time_ms, batch);
        }
    } else {
        // Vertical orientation: render team scorecards one below the other
        float curr_px_y = base_px_rect[1];

        for (size_t i = 0; i < team_ids.size(); ++i) {
            ElementConfig sub_el = element;
            sub_el.team_index = team_ids[i];
            sub_el.background = element.team_background;

            const float target_rel_y = curr_px_y / win_h;
            const float anim_rel_y =
                list_animation_tracker_.GetAnimatedPosition(
                    team_list_key,
                    team_ids[i],
                    target_rel_y,
                    current_time_ms,
                    team_anim,
                    team_dur);

            float team_h_px = ComputeTeamScorecardHeightPx(
                sub_el, team_ids[i], state);
            if (team_h_px <= 0.0f) {
                team_h_px = base_px_rect[3] /
                    static_cast<float>(team_ids.size());
            }

            sub_el.rect[1] = anim_rel_y;
            sub_el.rect[3] = team_h_px / win_h;

            GenerateTeamScorecardCommands(
                sub_el, team_ids[i], state, current_time_ms, batch);

            const float scaled_spacing =
                RichTextLayout::ComputePixelVerticalSpacing(
                    element.vertical_spacing, win_h);
            const float team_spacing_px = 16.0f + scaled_spacing;
            curr_px_y += team_h_px + team_spacing_px;
        }
    }
}

void VisualizationWindow::RenderPlayerProfileCard(
    const TemplateConfig* profile_tmpl,
    const PlayerSnapshot& player,
    const std::string& team_rgb,
    const std::array<float, 4>& card_px_rect,
    float win_h,
    RenderBatch& batch,
    int64_t current_time_ms,
    const ShakeConfig& container_shake,
    const std::string& resolved_team_name,
    int team_score,
    const std::string& game_type,
    const std::string& center) const {
    const bool is_down = IsPlayerDown(player);
    const bool should_shake = ShouldShakeOnDown(player);

    const float tmpl_dim = (profile_tmpl && is_down)
        ? std::clamp(profile_tmpl->dim_while_down, 0.0f, 1.0f)
        : 0.0f;

    std::pair<float, float> container_offset{0.0f, 0.0f};
    if (container_shake.IsEnabled()) {
        const std::string roster_key = std::to_string(config_.id) +
            "_roster_p_" + std::to_string(player.id);
        container_offset = ComputeShakeOffset(
            shake_tracker_,
            roster_key,
            should_shake,
            container_shake,
            current_time_ms);
    }

    std::pair<float, float> tmpl_shake{0.0f, 0.0f};
    if (profile_tmpl && profile_tmpl->shake_on_down.IsEnabled()) {
        const std::string tmpl_key = std::to_string(config_.id) +
            "_tmpl_" + std::to_string(profile_tmpl->id) +
            "_p_" + std::to_string(player.id);
        tmpl_shake = ComputeShakeOffset(
            shake_tracker_,
            tmpl_key,
            should_shake,
            profile_tmpl->shake_on_down,
            current_time_ms);
    }
    const float card_shake_x = container_offset.first + tmpl_shake.first;
    const float card_shake_y = container_offset.second + tmpl_shake.second;

    if (!profile_tmpl || profile_tmpl->elements.empty()) {
        ElementConfig d_name;
        d_name.type = "player_name";
        d_name.font_size = 18.0f;
        std::array<float, 4> nrect{
            card_px_rect[0] + 4.0f + card_shake_x,
            card_px_rect[1] + 2.0f + card_shake_y,
            card_px_rect[2] - 8.0f,
            card_px_rect[3] * 0.5f
        };
        const size_t cmd_start = batch.commands.size();
        TextComponent::GeneratePlayerElementCommands(
            d_name, player, team_rgb, nrect, win_h, batch);
        if (tmpl_dim > 0.0f) {
            const float b = 1.0f - tmpl_dim;
            for (size_t c = cmd_start; c < batch.commands.size(); ++c) {
                batch.commands[c].color_rgba[0] *= b;
                batch.commands[c].color_rgba[1] *= b;
                batch.commands[c].color_rgba[2] *= b;
                if (batch.commands[c].type == RenderCommand::Type::Text) {
                    batch.commands[c].hex_color = DimHex(
                        batch.commands[c].hex_color, tmpl_dim);
                }
            }
        }
        return;
    }

    const float mar_l = profile_tmpl->margin.left * card_px_rect[2];
    const float mar_r = profile_tmpl->margin.right * card_px_rect[2];
    const float mar_u = profile_tmpl->margin.up * card_px_rect[3];
    const float mar_d = profile_tmpl->margin.down * card_px_rect[3];
    const std::array<float, 4> inner_card_rect{
        card_px_rect[0] + mar_l + card_shake_x,
        card_px_rect[1] + mar_u + card_shake_y,
        std::max(0.0f, card_px_rect[2] - mar_l - mar_r),
        std::max(0.0f, card_px_rect[3] - mar_u - mar_d)
    };
    const auto tmpl_pad_rect = ComputePaddingRect(
        inner_card_rect,
        profile_tmpl->padding,
        inner_card_rect[2],
        inner_card_rect[3]);

    if (profile_tmpl->background.enabled) {
        GameStateSnapshot dummy_state;
        dummy_state.teams[player.team_id].rgb = team_rgb;
        const size_t bg_start = batch.commands.size();
        GenerateBackgroundCommands(
            profile_tmpl->background,
            tmpl_pad_rect,
            player.team_id,
            dummy_state,
            batch);
        if (tmpl_dim > 0.0f) {
            const float b = 1.0f - tmpl_dim;
            for (size_t c = bg_start; c < batch.commands.size(); ++c) {
                batch.commands[c].color_rgba[0] *= b;
                batch.commands[c].color_rgba[1] *= b;
                batch.commands[c].color_rgba[2] *= b;
            }
        }
    }

    const auto profile_order = GetZSortedElementIndices(
        profile_tmpl->elements);
    for (size_t el_idx : profile_order) {
        const auto& pel = profile_tmpl->elements[el_idx];

        std::pair<float, float> el_shake{0.0f, 0.0f};
        if (pel.shake_on_down.IsEnabled()) {
            const std::string el_key = std::to_string(config_.id) +
                "_tmpl_" + std::to_string(profile_tmpl->id) +
                "_p_" + std::to_string(player.id) +
                "_el_" + std::to_string(el_idx);
            el_shake = shake_tracker_.GetShakeOffset(
                el_key,
                should_shake,
                current_time_ms,
                pel.shake_on_down.duration,
                pel.shake_on_down.strength);
        }

        std::array<float, 4> pel_rect{
            inner_card_rect[0] + (pel.rect[0] * inner_card_rect[2]) +
                el_shake.first,
            inner_card_rect[1] + (pel.rect[1] * inner_card_rect[3]) +
                el_shake.second,
            pel.rect[2] * inner_card_rect[2],
            pel.rect[3] * inner_card_rect[3]
        };

        const float el_dim = is_down
            ? std::clamp(pel.dim_while_down, 0.0f, 1.0f)
            : 0.0f;
        const float brightness = (1.0f - tmpl_dim) * (1.0f - el_dim);
        const float eff_dim = 1.0f - brightness;
        const size_t cmd_start = batch.commands.size();

        if (pel.background.enabled) {
            const auto pel_pad = ComputePaddingRect(
                pel_rect,
                pel.padding,
                inner_card_rect[2],
                inner_card_rect[3]);
            GameStateSnapshot dummy_state;
            dummy_state.teams[player.team_id].rgb = team_rgb;
            GenerateBackgroundCommands(
                pel.background, pel_pad, player.team_id, dummy_state, batch);
        }

        if (pel.type == "user_image" || pel.type == "image") {
            if (!pel.image_file.empty()) {
                RenderCommand cmd;
                cmd.type = RenderCommand::Type::TexturedQuad;
                cmd.pixel_rect = pel_rect;
                cmd.texture_asset = pel.image_file;
                cmd.opacity = pel.opacity;
                ApplyFitSettings(cmd, pel);
                cmd.aliasing = pel.aliasing.empty()
                    ? "trilinear" : pel.aliasing;
                if (pel.tint_team_color > 0.0f) {
                    cmd.color_rgba = ScorecardHelper::ComputeTeamTint(
                        team_rgb, pel.tint_team_color);
                }
                batch.commands.push_back(cmd);
            }
        } else if (pel.type == "movie" || pel.type == "user_movie") {
            if (!pel.movie_file.empty()) {
                RenderCommand cmd;
                cmd.type = RenderCommand::Type::TexturedQuad;
                cmd.pixel_rect = pel_rect;
                cmd.texture_asset = pel.movie_file;
                cmd.opacity = pel.opacity;
                ApplyFitSettings(cmd, pel);
                cmd.is_movie = true;
                cmd.playback_speed = pel.playback_speed;
                if (pel.tint_team_color > 0.0f) {
                    cmd.color_rgba = ScorecardHelper::ComputeTeamTint(
                        team_rgb, pel.tint_team_color);
                }
                batch.commands.push_back(cmd);
            }
        } else if (pel.type == "player_profile_picture") {
            RenderCommand cmd;
            cmd.type = RenderCommand::Type::TexturedQuad;
            cmd.pixel_rect = pel_rect;
            std::string pic = !player.picture_url.empty()
                ? player.picture_url
                : (!pel.image_file.empty()
                       ? pel.image_file
                       : kDefaultProfilePictureAsset);
            cmd.texture_asset = pic;
            cmd.texture_cache_subdir = TextureDownloader::kPlayerImagesSubdir;
            cmd.opacity = pel.opacity;
            ApplyFitSettings(cmd, pel);
            cmd.aliasing = pel.aliasing.empty()
                ? "trilinear" : pel.aliasing;
            if (pel.tint_team_color > 0.0f) {
                cmd.color_rgba = ScorecardHelper::ComputeTeamTint(
                    team_rgb, pel.tint_team_color);
            }
            batch.commands.push_back(cmd);
        } else if (pel.type == "elimination_image") {
            const bool is_eliminated = !player.is_dummy &&
                (player.lives <= 0 || player.state == 4);
            if (is_eliminated) {
                RenderCommand cmd;
                cmd.type = RenderCommand::Type::TexturedQuad;
                cmd.pixel_rect = pel_rect;
                cmd.texture_asset = !pel.image_file.empty()
                    ? pel.image_file
                    : kDefaultEliminationImageAsset;
                cmd.opacity = pel.opacity;
                ApplyFitSettings(cmd, pel);
                cmd.aliasing = pel.aliasing.empty()
                    ? "trilinear" : pel.aliasing;
                if (pel.tint_team_color > 0.0f) {
                    cmd.color_rgba = ScorecardHelper::ComputeTeamTint(
                        team_rgb, pel.tint_team_color);
                }
                batch.commands.push_back(cmd);
            }
        } else if (pel.type == "team_logo") {
            RenderCommand cmd;
            cmd.type = RenderCommand::Type::TexturedQuad;
            cmd.pixel_rect = pel_rect;
            std::string logo = !player.team_logo_url.empty()
                ? player.team_logo_url
                : (!pel.image_file.empty()
                       ? pel.image_file
                       : "assets/ball.png");
            cmd.texture_asset = logo;
            cmd.texture_cache_subdir = TextureDownloader::kTeamLogosSubdir;
            cmd.opacity = pel.opacity;
            ApplyFitSettings(cmd, pel);
            cmd.aliasing = pel.aliasing.empty()
                ? "trilinear" : pel.aliasing;
            if (pel.tint_team_color > 0.0f) {
                cmd.color_rgba = ScorecardHelper::ComputeTeamTint(
                    team_rgb, pel.tint_team_color);
            }
            batch.commands.push_back(cmd);
        } else if (pel.type == "team_name") {
            const std::string& tname = !player.team_name.empty()
                ? player.team_name
                : resolved_team_name;
            GameStateSnapshot dummy_state;
            dummy_state.teams[player.team_id].name = tname;
            dummy_state.teams[player.team_id].rgb = team_rgb;
            EmitTeamNameElementCommands(
                ResolveElementFont(pel),
                dummy_state,
                player.team_id,
                team_rgb,
                pel_rect,
                inner_card_rect[3],
                batch);
        } else if (pel.type == "team_score") {
            const std::string& tname = !player.team_name.empty()
                ? player.team_name
                : resolved_team_name;
            GameStateSnapshot dummy_state;
            dummy_state.teams[player.team_id].name = tname;
            dummy_state.teams[player.team_id].rgb = team_rgb;
            dummy_state.teams[player.team_id].score = team_score;
            EmitTeamScoreElementCommands(
                ResolveElementFont(pel),
                dummy_state,
                player.team_id,
                team_rgb,
                pel_rect,
                inner_card_rect[3],
                batch);
        } else {
            TextComponent::GeneratePlayerElementCommands(
                ResolveElementFont(pel),
                player,
                team_rgb,
                pel_rect,
                inner_card_rect[3],
                batch,
                game_type,
                center);
        }

        if (pel.border.IsEnabled()) {
            const auto pel_pad = ComputePaddingRect(
                pel_rect,
                pel.padding,
                inner_card_rect[2],
                inner_card_rect[3]);
            GameStateSnapshot dummy_state;
            dummy_state.teams[player.team_id].rgb = team_rgb;
            GenerateBorderCommands(
                pel.border, pel_pad, player.team_id, dummy_state, batch);
        }

        if (brightness < 1.0f) {
            for (size_t c = cmd_start; c < batch.commands.size(); ++c) {
                batch.commands[c].color_rgba[0] *= brightness;
                batch.commands[c].color_rgba[1] *= brightness;
                batch.commands[c].color_rgba[2] *= brightness;
                if (batch.commands[c].type == RenderCommand::Type::Text) {
                    batch.commands[c].hex_color = DimHex(
                        batch.commands[c].hex_color, eff_dim);
                }
            }
        }
    }

    if (profile_tmpl->border.IsEnabled()) {
        const size_t border_start = batch.commands.size();
        GameStateSnapshot dummy_state;
        dummy_state.teams[player.team_id].rgb = team_rgb;
        GenerateBorderCommands(
            profile_tmpl->border,
            tmpl_pad_rect,
            player.team_id,
            dummy_state,
            batch);
        if (tmpl_dim > 0.0f) {
            const float b = 1.0f - tmpl_dim;
            for (size_t c = border_start; c < batch.commands.size(); ++c) {
                batch.commands[c].color_rgba[0] *= b;
                batch.commands[c].color_rgba[1] *= b;
                batch.commands[c].color_rgba[2] *= b;
            }
        }
    }
}

std::optional<PlayerSnapshot> VisualizationWindow::ResolvePlayerForPlayerHud(
    const ElementConfig& element,
    const GameStateSnapshot& state) const {
    int focus_idx = element.focus_player_index;
    std::string resolved_feed_name = element.feed_name;
    if (focus_idx < 0 && resolved_feed_name.empty() &&
        !element.feed_element_name.empty()) {
        const ElementConfig* feed_el = SceneConfig::FindElementByNameInList(
            GetActiveElements(), element.feed_element_name, "feed");
        if (!feed_el && transition_.has_value()) {
            feed_el = SceneConfig::FindElementByNameInList(
                transition_->from_scene.elements,
                element.feed_element_name,
                "feed");
        }
        if (feed_el) {
            resolved_feed_name = feed_el->feed_name;
        }
    }

    if (focus_idx < 0 && !resolved_feed_name.empty()) {
        if (stream_manager_) {
            const auto attached =
                stream_manager_->GetAttachedPlayer(resolved_feed_name);
            if (attached.has_value()) {
                const auto pit = state.players.find(attached->id);
                if (pit != state.players.end() && !pit->second.is_dummy) {
                    return pit->second;
                }
                if (!state.in_session) {
                    return attached;
                }
            }
            focus_idx = stream_manager_->GetFocusPlayerIndex(resolved_feed_name);
        }
        if (focus_idx < 0) {
            for (const auto& feed : feeds_) {
                if (feed.name == resolved_feed_name) {
                    focus_idx = feed.focus_player_index;
                    break;
                }
            }
        }
    }

    if (focus_idx < 0 ||
        static_cast<size_t>(focus_idx) >= state.focus_player_ids.size()) {
        return std::nullopt;
    }
    const int pid = state.focus_player_ids[static_cast<size_t>(focus_idx)];
    if (pid <= 0) {
        return std::nullopt;
    }
    const auto it = state.players.find(pid);
    if (it == state.players.end() || it->second.is_dummy) {
        return std::nullopt;
    }
    return it->second;
}

std::optional<float> VisualizationWindow::ComputeDowntimeProgress(
    const PlayerSnapshot& player,
    const GameStateSnapshot& state,
    int64_t current_time_ms) {
    if (!IsPlayerDown(player)) {
        return std::nullopt;
    }

    const int64_t duration_ms = (player.downtime_duration_ms > 0)
        ? player.downtime_duration_ms
        : 8000;
    if (player.downtime_start_ms < 0) {
        return 0.0f;
    }

    int64_t now_game_ms = current_time_ms;
    if (state.game_start_time_local_ms > 0) {
        now_game_ms = GameTimerElement::ComputeElapsedMs(
            state, current_time_ms);
    } else if (state.latest_event_time_ms > 0) {
        now_game_ms = state.latest_event_time_ms;
    }

    const int64_t elapsed_ms = std::max<int64_t>(
        0, now_game_ms - player.downtime_start_ms);
    if (elapsed_ms >= duration_ms) {
        return std::nullopt;
    }

    return std::clamp(
        static_cast<float>(elapsed_ms) / static_cast<float>(duration_ms),
        0.0f,
        1.0f);
}

bool VisualizationWindow::GeneratePlayerHudDowntimeBarCommands(
    const ElementConfig& element,
    const PlayerSnapshot& player,
    const std::array<float, 4>& pixel_rect,
    const GameStateSnapshot& state,
    int64_t current_time_ms,
    RenderBatch& batch) const {
    if (pixel_rect[2] <= 0.0f || pixel_rect[3] <= 0.0f) {
        return false;
    }
    const std::optional<float> progress_opt =
        ComputeDowntimeProgress(player, state, current_time_ms);
    if (!progress_opt.has_value()) {
        return false;
    }

    const float progress = *progress_opt;
    const float x = pixel_rect[0];
    const float y = pixel_rect[1];
    const float w = pixel_rect[2];
    const float h = pixel_rect[3];
    const float split_x = w * progress;

    if (element.render_mode == "simple_line") {
        if (progress < 1.0f && (w - split_x) > 0.0f) {
            const float mid_x = w * 0.5f;
            if (split_x < mid_x) {
                RenderCommand yellow_cmd;
                yellow_cmd.type = RenderCommand::Type::SolidQuad;
                yellow_cmd.pixel_rect = {x + split_x, y, mid_x - split_x, h};
                yellow_cmd.color_rgba = {1.0f, 1.0f, 0.0f, element.opacity};
                batch.commands.push_back(std::move(yellow_cmd));

                RenderCommand red_cmd;
                red_cmd.type = RenderCommand::Type::SolidQuad;
                red_cmd.pixel_rect = {x + mid_x, y, w - mid_x, h};
                red_cmd.color_rgba = {1.0f, 0.0f, 0.0f, element.opacity};
                batch.commands.push_back(std::move(red_cmd));
            } else {
                RenderCommand red_cmd;
                red_cmd.type = RenderCommand::Type::SolidQuad;
                red_cmd.pixel_rect = {x + split_x, y, w - split_x, h};
                red_cmd.color_rgba = {1.0f, 0.0f, 0.0f, element.opacity};
                batch.commands.push_back(std::move(red_cmd));
            }
        }
        return true;
    }

    const std::string aliasing =
        element.aliasing.empty() ? "trilinear" : element.aliasing;

    if (progress > 0.0f && split_x > 0.0f) {
        RenderCommand empty_cmd;
        empty_cmd.type = RenderCommand::Type::TexturedQuad;
        empty_cmd.pixel_rect = {x, y, split_x, h};
        empty_cmd.texture_asset = kDefaultDowntimeEmptyAsset;
        empty_cmd.opacity = element.opacity;
        empty_cmd.fit = "stretch";
        empty_cmd.aliasing = aliasing;
        empty_cmd.uv_rect = {0.0f, 0.0f, progress, 1.0f};
        batch.commands.push_back(std::move(empty_cmd));
    }

    if (progress < 1.0f && (w - split_x) > 0.0f) {
        RenderCommand full_cmd;
        full_cmd.type = RenderCommand::Type::TexturedQuad;
        full_cmd.pixel_rect = {x + split_x, y, w - split_x, h};
        full_cmd.texture_asset = kDefaultDowntimeFullAsset;
        full_cmd.opacity = element.opacity;
        full_cmd.fit = "stretch";
        full_cmd.aliasing = aliasing;
        full_cmd.uv_rect = {progress, 0.0f, 1.0f, 1.0f};
        batch.commands.push_back(std::move(full_cmd));
    }

    return true;
}

bool VisualizationWindow::GeneratePlayerHudBorderCommands(
    const ElementConfig& element,
    const PlayerSnapshot& player,
    const std::array<float, 4>& pixel_rect,
    const GameStateSnapshot& state,
    int64_t current_time_ms,
    RenderBatch& batch) const {
    if (pixel_rect[2] <= 0.0f || pixel_rect[3] <= 0.0f) {
        return false;
    }

    const std::string aliasing =
        element.aliasing.empty() ? "trilinear" : element.aliasing;
    bool drew_any = false;

    auto emit_border = [&](const std::string& tint_hex,
                           float scale,
                           float fade_alpha) {
        const float w = pixel_rect[2];
        const float h = pixel_rect[3];
        const float scaled_w = w * scale;
        const float scaled_h = h * scale;
        const float scaled_x = pixel_rect[0] - (scaled_w - w) * 0.5f;
        const float scaled_y = pixel_rect[1] - (scaled_h - h) * 0.5f;

        RenderCommand cmd;
        cmd.type = RenderCommand::Type::TexturedQuad;
        cmd.pixel_rect = {scaled_x, scaled_y, scaled_w, scaled_h};
        cmd.texture_asset = kDefaultHitBorderAsset;
        cmd.fit = "stretch";
        cmd.aliasing = aliasing;
        cmd.color_rgba = ScorecardHelper::ComputeTeamTint(tint_hex, 1.0f);
        cmd.opacity = std::clamp(element.opacity * fade_alpha, 0.0f, 1.0f);
        batch.commands.push_back(std::move(cmd));
        drew_any = true;
    };

    if (player.id > 0 && state.ball_carrier_player_id == player.id) {
        constexpr float kPi = 3.14159265358979323846f;
        const float phase =
            2.0f * kPi * element.border_ball_pulse_speed *
            (static_cast<float>(current_time_ms) / 1000.0f);
        const float pulse = 0.5f + 0.5f * std::sin(phase);
        const float ball_scale =
            1.0f + (element.border_max_scale - 1.0f) * 0.5f * pulse;
        const float ball_alpha = 0.3f + 0.7f * pulse;
        emit_border(element.border_color_ball_carrier, ball_scale, ball_alpha);
    }

    int64_t now_game_ms = current_time_ms;
    if (state.game_start_time_local_ms > 0 &&
        !(state.game_start_time_local_ms > 1000000 &&
          current_time_ms < 1000000)) {
        now_game_ms = GameTimerElement::ComputeElapsedMs(
            state, current_time_ms);
    } else if (state.game_start_time_local_ms <= 0 &&
               current_time_ms >= 1000000 &&
               state.latest_event_time_ms > 0) {
        now_game_ms = state.latest_event_time_ms;
    }

    for (const auto& flash : player.hit_border_flashes) {
        const float dur_s = flash.is_down
            ? element.border_duration_down_s
            : element.border_duration_hp_s;
        const int64_t duration_ms = static_cast<int64_t>(
            std::max(0.01f, dur_s) * 1000.0f);
        if (flash.start_ms <= now_game_ms &&
            now_game_ms < flash.start_ms + duration_ms) {
            const float elapsed =
                static_cast<float>(now_game_ms - flash.start_ms);
            const float p = elapsed / static_cast<float>(duration_ms);
            const float fade_alpha = 1.0f - p;
            const float scale =
                1.0f + (element.border_max_scale - 1.0f) * p;
            std::string tint_hex = element.border_color_other;
            if (flash.category == HitBorderCategory::ZappedHp) {
                tint_hex = element.border_color_zapped_hp;
            } else if (flash.category == HitBorderCategory::Resupplied) {
                tint_hex = element.border_color_resupplied;
            }
            emit_border(tint_hex, scale, fade_alpha);
        }
    }

    return drew_any;
}

void VisualizationWindow::RenderPlayerHud(
    const TemplateConfig& hud_tmpl,
    const PlayerSnapshot& player,
    const std::array<float, 4>& hud_px_rect,
    const GameStateSnapshot& state,
    int64_t current_time_ms,
    RenderBatch& batch) const {
    const float mar_l = hud_tmpl.margin.left * hud_px_rect[2];
    const float mar_r = hud_tmpl.margin.right * hud_px_rect[2];
    const float mar_u = hud_tmpl.margin.up * hud_px_rect[3];
    const float mar_d = hud_tmpl.margin.down * hud_px_rect[3];
    const std::array<float, 4> inner_hud_rect{
        hud_px_rect[0] + mar_l,
        hud_px_rect[1] + mar_u,
        std::max(0.0f, hud_px_rect[2] - mar_l - mar_r),
        std::max(0.0f, hud_px_rect[3] - mar_u - mar_d)
    };
    const auto tmpl_pad_rect = ComputePaddingRect(
        inner_hud_rect,
        hud_tmpl.padding,
        inner_hud_rect[2],
        inner_hud_rect[3]);

    std::string team_rgb = "#ffffff";
    const auto tit = state.teams.find(player.team_id);
    if (tit != state.teams.end() && !tit->second.rgb.empty()) {
        team_rgb = tit->second.rgb;
    }
    GameStateSnapshot dummy_state;
    dummy_state.teams[player.team_id].rgb = team_rgb;

    if (hud_tmpl.background.enabled) {
        GenerateBackgroundCommands(
            hud_tmpl.background,
            tmpl_pad_rect,
            player.team_id,
            dummy_state,
            batch);
    }

    const std::string resolved_team_name = !player.team_name.empty()
        ? player.team_name
        : ScorecardHelper::ResolveTeamName(state, player.team_id);
    const bool should_shake = ShouldShakeOnDown(player);

    const auto hud_order = GetZSortedElementIndices(hud_tmpl.elements);
    for (size_t el_idx : hud_order) {
        const ElementConfig hel = ResolveElementFont(hud_tmpl.elements[el_idx]);
        std::pair<float, float> el_shake{0.0f, 0.0f};
        if (hel.shake_on_down.IsEnabled()) {
            const std::string el_key = std::to_string(config_.id) +
                "_hud_tmpl_" + std::to_string(hud_tmpl.id) +
                "_p_" + std::to_string(player.id) +
                "_el_" + std::to_string(el_idx);
            el_shake = ComputeShakeOffset(
                shake_tracker_,
                el_key,
                should_shake,
                hel.shake_on_down,
                current_time_ms);
        }
        const std::array<float, 4> hel_rect{
            inner_hud_rect[0] + (hel.rect[0] * inner_hud_rect[2]) +
                el_shake.first,
            inner_hud_rect[1] + (hel.rect[1] * inner_hud_rect[3]) +
                el_shake.second,
            hel.rect[2] * inner_hud_rect[2],
            hel.rect[3] * inner_hud_rect[3]
        };

        const size_t el_cmd_start = batch.commands.size();
        if (hel.background.enabled) {
            const auto hel_pad = ComputePaddingRect(
                hel_rect, hel.padding, inner_hud_rect[2], inner_hud_rect[3]);
            GenerateBackgroundCommands(
                hel.background, hel_pad, player.team_id, dummy_state, batch);
        }

        bool drew_element = true;
        if (hel.type == "player_hud_downtime_bar") {
            drew_element = GeneratePlayerHudDowntimeBarCommands(
                hel,
                player,
                hel_rect,
                state,
                current_time_ms,
                batch);
            if (!drew_element) {
                batch.commands.resize(el_cmd_start);
                continue;
            }
        } else if (hel.type == "player_hud_border") {
            drew_element = GeneratePlayerHudBorderCommands(
                hel,
                player,
                hel_rect,
                state,
                current_time_ms,
                batch);
            if (!drew_element) {
                batch.commands.resize(el_cmd_start);
                continue;
            }
        } else if (hel.type == "player_hud_player_events") {
            GeneratePlayerHudPlayerEventsCommands(
                hel,
                player,
                hel_rect,
                inner_hud_rect[3],
                current_time_ms,
                batch);
        } else {
            EmitPlayerContextElementCommands(
                hel,
                player,
                state,
                team_rgb,
                resolved_team_name,
                hel_rect,
                inner_hud_rect[3],
                false,
                batch);
        }

        if (drew_element && hel.border.IsEnabled()) {
            const auto hel_pad = ComputePaddingRect(
                hel_rect, hel.padding, inner_hud_rect[2], inner_hud_rect[3]);
            GenerateBorderCommands(
                hel.border, hel_pad, player.team_id, dummy_state, batch);
        }
    }

    if (hud_tmpl.border.IsEnabled()) {
        GenerateBorderCommands(
            hud_tmpl.border,
            tmpl_pad_rect,
            player.team_id,
            dummy_state,
            batch);
    }
}

void VisualizationWindow::GenerateTeamRosterCommands(
    const ElementConfig& element,
    int team_id,
    const GameStateSnapshot& state,
    int64_t current_time_ms,
    RenderBatch& batch) const {
    const auto it = state.teams.find(team_id);
    if (it == state.teams.end()) return;
    const auto& team = it->second;

    const auto base_px_rect = RelativeToPixelRect(element.rect);
    const auto pad_px_rect = ComputePaddingPixelRect(element, base_px_rect);
    GenerateBackgroundCommands(
        element.background, pad_px_rect, team_id, state, batch);

    const PlayerSortOrder sort_order =
        ScorecardHelper::ParsePlayerSortOrder(element.sort_order);
    const auto player_ids = ScorecardHelper::GetSortedPlayerIds(
        state, team_id, sort_order, false);
    if (player_ids.empty()) return;

    const TemplateConfig* profile_tmpl =
        FindTemplate(element.player_profile_template_id);
    if (!profile_tmpl) {
        for (const auto& t : ui_config_.templates) {
            if (t.type == "player_profile") {
                profile_tmpl = &t;
                break;
            }
        }
    }

    const float win_h = static_cast<float>(GetHeight());
    const float scaled_spacing =
        RichTextLayout::ComputePixelVerticalSpacing(
            element.vertical_spacing, win_h);
    const float item_spacing = scaled_spacing;

    float card_w = base_px_rect[2];
    float card_h = base_px_rect[3];
    if (profile_tmpl) {
        const float ar = profile_tmpl->GetAspectRatioValue();
        if (element.orientation == "horizontal") {
            card_h = base_px_rect[3];
            card_w = card_h * ar;
        } else {
            card_w = base_px_rect[2];
            card_h = card_w / ar;
        }
    }

    const std::string anim_type =
        !element.player_change_animation.empty()
            ? element.player_change_animation
            : (!element.change_animation.empty()
                   ? element.change_animation
                   : "none");
    const float anim_dur =
        element.player_animation_duration > 0.0f
            ? element.player_animation_duration
            : (element.animation_duration > 0.0f
                   ? element.animation_duration
                   : 0.5f);
    const std::string list_key =
        std::to_string(config_.id) + "_roster_" + std::to_string(team_id);

    const size_t num_players = player_ids.size();
    if (element.orientation == "horizontal") {
        const float total_w = static_cast<float>(num_players) * card_w +
            (num_players > 1
                 ? static_cast<float>(num_players - 1) * item_spacing
                 : 0.0f);

        float offset_x = 0.0f;
        if (element.alignment == "center") {
            offset_x = (base_px_rect[2] - total_w) / 2.0f;
        } else if (element.alignment == "right") {
            offset_x = base_px_rect[2] - total_w;
        }

        for (size_t i = 0; i < num_players; ++i) {
            const int pid = player_ids[i];
            const auto pit = state.players.find(pid);
            if (pit == state.players.end()) continue;

            const float target_x = base_px_rect[0] + offset_x +
                static_cast<float>(i) * (card_w + item_spacing);
            const float anim_x = list_animation_tracker_.GetAnimatedPosition(
                list_key, pid, target_x, current_time_ms, anim_type, anim_dur);
            const std::array<float, 4> card_rect{
                anim_x, base_px_rect[1], card_w, card_h};
            RenderPlayerProfileCard(
                profile_tmpl,
                pit->second,
                team.rgb,
                card_rect,
                win_h,
                batch,
                current_time_ms,
                element.shake_on_down,
                ScorecardHelper::ResolveTeamName(state, team_id),
                team.score,
                state.game_type,
                state.center_name);
        }
    } else {
        const float total_h = static_cast<float>(num_players) * card_h +
            (num_players > 1
                 ? static_cast<float>(num_players - 1) * item_spacing
                 : 0.0f);

        float offset_x = 0.0f;
        if (element.alignment == "center") {
            offset_x = (base_px_rect[2] - card_w) / 2.0f;
        } else if (element.alignment == "right") {
            offset_x = base_px_rect[2] - card_w;
        }

        for (size_t i = 0; i < num_players; ++i) {
            const int pid = player_ids[i];
            const auto pit = state.players.find(pid);
            if (pit == state.players.end()) continue;

            const float target_y = base_px_rect[1] +
                static_cast<float>(i) * (card_h + item_spacing);
            const float anim_y = list_animation_tracker_.GetAnimatedPosition(
                list_key, pid, target_y, current_time_ms, anim_type, anim_dur);
            const std::array<float, 4> card_rect{
                base_px_rect[0] + offset_x, anim_y, card_w, card_h};
            RenderPlayerProfileCard(
                profile_tmpl,
                pit->second,
                team.rgb,
                card_rect,
                win_h,
                batch,
                current_time_ms,
                element.shake_on_down,
                ScorecardHelper::ResolveTeamName(state, team_id),
                team.score,
                state.game_type,
                state.center_name);
        }
    }
}

void VisualizationWindow::GenerateEventScrollerCommands(
    const ElementConfig& element,
    const GameStateSnapshot& state,
    int64_t current_time_ms,
    RenderBatch& batch) const {
    if (state.event_scroller.empty()) return;

    const auto base_px_rect = RelativeToPixelRect(element.rect);
    const float win_h = static_cast<float>(GetHeight());
    const float font_size_px = RichTextLayout::ComputePixelFontSize(
        element.font_size > 0.0f ? element.font_size : 16.0f, win_h);
    const float line_h = font_size_px * 1.4f;
    const float scaled_spacing =
        RichTextLayout::ComputePixelVerticalSpacing(
            element.vertical_spacing, win_h);
    const float line_spacing = font_size_px * 0.15f + scaled_spacing;
    const float step_y = line_h + line_spacing;

    const size_t num_events = state.event_scroller.size();
    std::string scroller_key =
        std::to_string(element.z_position) + "_" +
        std::to_string(element.rect[0]) + "_" +
        std::to_string(element.rect[1]);

    const std::string anim_type =
        element.change_animation == "linear" ? "linear" : "ease-in-and-ease-out";
    const float duration_s =
        element.animation_duration > 0.0f ? element.animation_duration : 0.5f;

    float y_scroll = event_scroller_tracker_.GetScrollOffset(
        scroller_key,
        num_events,
        step_y,
        current_time_ms,
        anim_type,
        duration_s);

    ElementConfig line_el = element;
    line_el.font = (element.font.empty() || element.font == "default")
        ? ui_config_.default_font
        : element.font;
    line_el.font_size = element.font_size > 0.0f ? element.font_size : 16.0f;
    line_el.alignment = element.alignment.empty() ? "left" : element.alignment;
    line_el.color = element.color.empty() ? "#ffffff" : element.color;

    const float container_bottom = base_px_rect[1] + base_px_rect[3];
    for (size_t i = 0; i < num_events; ++i) {
        float y = (container_bottom - line_h) +
            (static_cast<float>(i) * step_y - y_scroll);

        if (y + line_h < base_px_rect[1] || y > container_bottom) {
            continue;
        }

        const auto& ev = state.event_scroller[i];
        TextComponent::GenerateCommands(
            line_el,
            ev.formatted_message,
            {base_px_rect[0], y, base_px_rect[2], line_h},
            line_el.color,
            false,
            win_h,
            batch,
            element.tilt,
            base_px_rect,
            true);
    }
}

void VisualizationWindow::GeneratePlayerHudPlayerEventsCommands(
    const ElementConfig& element,
    const PlayerSnapshot& player,
    const std::array<float, 4>& pixel_rect,
    float hud_ref_height_px,
    int64_t current_time_ms,
    RenderBatch& batch
) const {
    const std::string display_key =
        "player_hud_events_" + std::to_string(player.id) + "_" +
        std::to_string(element.z_position) + "_" +
        std::to_string(element.rect[0]) + "_" +
        std::to_string(element.rect[1]);
    RenderTrackedMessagesCommands(
        element,
        player.player_events,
        display_key,
        pixel_rect,
        hud_ref_height_px,
        "left",
        current_time_ms,
        batch);
}

void VisualizationWindow::GenerateImportantMessagesCommands(
    const ElementConfig& element,
    const GameStateSnapshot& state,
    int64_t current_time_ms,
    RenderBatch& batch
) const {
    const auto base_px_rect = RelativeToPixelRect(element.rect);
    const std::string display_key =
        std::to_string(element.z_position) + "_" +
        std::to_string(element.rect[0]) + "_" +
        std::to_string(element.rect[1]);
    RenderTrackedMessagesCommands(
        element,
        state.important_events,
        display_key,
        base_px_rect,
        static_cast<float>(GetHeight()),
        "center",
        current_time_ms,
        batch);
}

void VisualizationWindow::RenderTrackedMessagesCommands(
    const ElementConfig& element,
    const std::vector<ImportantEventItem>& events,
    const std::string& display_key,
    const std::array<float, 4>& base_px_rect,
    float ref_height_px,
    const std::string& default_alignment,
    int64_t current_time_ms,
    RenderBatch& batch
) const {
    const int num_lines = std::max(1, element.lines);
    const float display_time_s =
        element.display_time > 0.0f ? element.display_time : 4.0f;
    const float fadeout_time_s =
        element.fadeout_time >= 0.0f ? element.fadeout_time : 1.0f;

    messages_display_tracker_.Update(
        display_key,
        events,
        num_lines,
        display_time_s,
        fadeout_time_s,
        current_time_ms);

    const auto& slots = messages_display_tracker_.GetSlots(display_key);
    const float font_size_px = RichTextLayout::ComputePixelFontSize(
        element.font_size > 0.0f ? element.font_size : 20.0f, ref_height_px);
    const float line_h = font_size_px * 1.4f;
    const float scaled_spacing =
        RichTextLayout::ComputePixelVerticalSpacing(
            element.vertical_spacing, ref_height_px);

    float step_y = line_h + scaled_spacing;
    if (element.vertical_spacing == 0.0f && num_lines > 0) {
        float auto_slot_h = base_px_rect[3] / static_cast<float>(num_lines);
        if (auto_slot_h >= line_h) {
            step_y = auto_slot_h;
        }
    }

    ElementConfig line_el = element;
    line_el.font = (element.font.empty() || element.font == "default")
        ? ui_config_.default_font
        : element.font;
    line_el.font_size = element.font_size > 0.0f ? element.font_size : 20.0f;
    line_el.alignment =
        element.alignment.empty() ? default_alignment : element.alignment;
    line_el.color = element.color.empty() ? "#ffffff" : element.color;

    for (size_t i = 0; i < slots.size(); ++i) {
        if (!slots[i].active || slots[i].opacity <= 0.0f) {
            continue;
        }
        float y = base_px_rect[1] + static_cast<float>(i) * step_y;
        if (y + line_h < base_px_rect[1] ||
            y > base_px_rect[1] + base_px_rect[3]) {
            continue;
        }

        line_el.opacity = element.opacity * slots[i].opacity;
        TextComponent::GenerateCommands(
            line_el,
            slots[i].message,
            {base_px_rect[0], y, base_px_rect[2], line_h},
            line_el.color,
            false,
            ref_height_px,
            batch,
            0.0f,
            base_px_rect,
            true);
    }
}

const MapDefinition* VisualizationWindow::GetOrLoadMapDefinition(
    const std::string& path) const {
    if (path.empty()) {
        return nullptr;
    }
    auto it = cached_map_definitions_.find(path);
    if (it != cached_map_definitions_.end()) {
        return &it->second;
    }
    if (failed_map_definitions_.count(path) > 0) {
        return nullptr;
    }
    MapDefinition def;
    if (!MapDefinitionLoader::LoadFromFile(path, def)) {
        failed_map_definitions_.insert(path);
        return nullptr;
    }
    auto [inserted, _] = cached_map_definitions_.emplace(path, std::move(def));
    return &inserted->second;
}

}  // namespace live_renderer

