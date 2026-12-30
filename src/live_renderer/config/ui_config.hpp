#ifndef LIVE_RENDERER_CONFIG_UI_CONFIG_HPP_
#define LIVE_RENDERER_CONFIG_UI_CONFIG_HPP_

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <string>
#include <vector>

namespace live_renderer {

/**
 * @brief Configuration for element backgrounds (lists, scorecards, etc.).
 */
struct BackgroundConfig {
  bool enabled = false;               // True if background is active
  std::string color;                  // Hex color (#RRGGBB or #RRGGBBAA)
  std::string image_file;             // Path to image asset
  std::string movie_file;             // Path to movie/video asset
  std::string fit = "stretch";        // "stretch", "scale", "crop"
  float zoom = 1.0f;                  // Zoom factor (>= 1.0) for "crop"
  float zoom_anchor_x = 0.5f;         // Horizontal zoom center (0.0 to 1.0)
  float zoom_anchor_y = 0.5f;         // Vertical zoom center (0.0 to 1.0)
  std::string aliasing = "trilinear"; // "trilinear", "bilinear", "nearest"
  float playback_speed = 1.0f;        // Playback speed multiplier
  float tint_team_color = 0.0f;       // Tint team color (0 to 1)
  float opacity = 1.0f;               // 0.0 to 1.0
  float corner_radius = 0.0f;         // Corner radius (scaled by win height)

  bool operator==(const BackgroundConfig &) const = default;
};

/**
 * @brief Insets specifying margins or paddings for an element.
 */
struct InsetsConfig {
  float left = 0.0f;
  float right = 0.0f;
  float up = 0.0f;
  float down = 0.0f;

  bool IsZero() const {
    return left == 0.0f && right == 0.0f && up == 0.0f && down == 0.0f;
  }

  bool operator==(const InsetsConfig &) const = default;
};

/**
 * @brief Configuration for shake effects (duration in seconds and strength).
 */
struct ShakeConfig {
  float duration = 0.5f; // Duration in seconds
  float strength = 0.0f; // Maximum translation amount in pixels

  bool IsEnabled() const { return duration > 0.0f && strength > 0.0f; }

  bool operator==(const ShakeConfig &) const = default;
};

/**
 * @brief Configuration for an element's border between margin and padding.
 */
struct BorderConfig {
  std::string color = "#ffffff"; // Hex color (#RRGGBB or #RRGGBBAA)
  float thickness = 0.0f;        // Relative thickness (0.0 = disabled)
  float hardness = 1.0f;         // 1.0 = uniform alpha, 0.0 = linear fade
  float roundness = 0.0f;        // Relative corner radius (0.0 = sharp)
  float tint_team_color = 0.0f;  // Tint team color (0 to 1)

  bool IsEnabled() const { return thickness > 0.0f; }

  bool operator==(const BorderConfig &) const = default;
};

/**
 * @brief Representation of an individual render element inside a template or
 * window.
 */
struct ElementConfig {
  std::string type; // "user_text", "game_timer", "player_name", etc.
  std::string name; // Optional element name (e.g. for map image lookup)
  std::array<float, 4> rect{
      0.0f, 0.0f, 1.0f, 1.0f};   // [x, y, width, height] relative (0.0 to 1.0)
  InsetsConfig padding;          // Padding: left/right/up/down
  InsetsConfig margin;           // Margin: left/right/up/down
  BorderConfig border;           // Border between margin and padding
  int z_position = 0;            // Z-order: higher renders on top
  std::string text;              // For user_text or placeholder strings
  std::string font = "default";  // Font family or asset path
  std::string color = "#ffffff"; // Hex color string (#RRGGBB or #RRGGBBAA)
  float font_size = 20.0f;       // Relative font size (20 = 1/40th of 800px)
  std::optional<float> text_border_alpha; // Optional override (0.0 to 1.0)
  std::optional<float>
      text_border_size; // Optional override (<0 auto, 0 none, >0 px)
  std::optional<float>
      text_tint_team_color;       // Optional player text team tint (0 to 1)
  std::string alignment = "left"; // "left", "center", "right"
  std::string vertical_alignment = "middle"; // "top", "middle", "bottom"
  std::string timer_mode =
      "remaining"; // For game_timer: "remaining" or "elapsed"
  std::string render_mode =
      "number"; // For bounded numeric elements: "number", "circle", or "ticks"
  std::string label =
      "right_full"; // For circle render_mode: "center", "center_logo",
                    // "left_logo", "right_full", "right_short"
  std::string tick_full_image;  // For ticks render_mode: full tick image path
  std::string tick_empty_image; // For ticks render_mode: empty tick image path
  int tick_minimum = 0;         // For ticks render_mode: minimum value
  int tick_maximum = 5;         // For ticks render_mode: maximum value
  int tick_frequency = 1;       // For ticks render_mode: value step per tick
  float tick_scale = 1.0f;      // For ticks render_mode: image size multiplier
  std::string image_file;       // Path to image asset
  std::string movie_file;       // Path to movie asset
  std::string feed_name;        // Feed name from GlobalConfig::feeds
  std::string feed_element_name; // For player_hud: referenced scene feed name
  std::string feed_container_name;      // Feed container name
  std::string fit = "stretch";          // "stretch", "scale", "crop"
  float zoom = 1.0f;                    // Zoom factor (>= 1.0) for "crop"
  float zoom_anchor_x = 0.5f;           // Horizontal zoom center (0.0 to 1.0)
  float zoom_anchor_y = 0.5f;           // Vertical zoom center (0.0 to 1.0)
  std::string aliasing = "trilinear";   // "trilinear", "bilinear", "nearest"
  float playback_speed = 1.0f;          // Playback speed multiplier
  float tint_team_color = 0.0f;         // Tint team color (0 to 1)
  float opacity = 1.0f;                 // 0.0 to 1.0
  float tilt = 10.0f;                   // Event scroller tilt degrees
  std::string orientation = "vertical"; // For lists: "horizontal" or "vertical"
  std::string sort_order = "ranking";   // "ranking", "index", or "role"
  bool add_totals = false;              // Add dummy player totals row
  int team_index = -1;         // Target 0-based team index (-1 for all/unbound)
  int row_template_id = -1;    // Template ID for scorecard row
  int header_template_id = -1; // Template ID for scorecard header row
  int player_profile_template_id = -1; // Template ID for player profile
  int player_hud_template_id = -1;     // Template ID for player HUD
  int focus_player_index = -1; // 0-based Stream Control focus slot (-1 = unset)
  // Animation: "none", "linear", "ease-in-and-ease-out"
  std::string change_animation = "none";
  float animation_duration = 0.5f; // Duration in seconds
  // Separate animations for player ranking and team ranking.
  // Empty string falls back to change_animation.
  std::string player_change_animation;
  float player_animation_duration = 0.0f;
  std::string team_change_animation;
  float team_animation_duration = 0.0f;
  float vertical_spacing = 0.0f;         // Spacing between lines/items
  int lines = 3;                         // Number of message lines
  float display_time = 4.0f;             // Seconds shown before fade
  float fadeout_time = 1.0f;             // Seconds to fade out
  BackgroundConfig background;           // Optional background
  BackgroundConfig team_background;      // Optional team background
  ShakeConfig shake_on_down;             // Shake effect when down
  float dim_while_down = 0.0f;           // Darkening (0.0 to 1.0)
  int momentum_max_diff = 30000;         // Point diff reaching top/bottom
  std::string momentum_scale = "linear"; // "linear" or "logarithmic"
  std::string map_definition_file; // For map: path to map definition YAML file
  std::string map_image_name; // For map: name of referenced user_image element
  // player_hud_border options
  float border_duration_hp_s = 0.5f;
  float border_duration_down_s = 1.0f;
  float border_max_scale = 1.2f;
  std::string border_color_zapped_hp = "#ffff00";
  std::string border_color_resupplied = "#ffffff";
  std::string border_color_other = "#ff0000";
  std::string border_color_penalty = "#ffff00";
  std::string border_color_ball_carrier = "#0000ff";
  float border_ball_pulse_speed = 1.0f;
  std::vector<ElementConfig> elements; // Child elements when type == "group"

  bool operator==(const ElementConfig &) const = default;
};

/**
 * @brief Template definition representing a reusable list of elements.
 */
struct TemplateConfig {
  int id = 0;
  std::string name;
  std::string type; // "scorecard_row", etc.
  // Template aspect ratio [width, height] (must be positive).
  std::array<float, 2> aspect_ratio{8.0f, 1.0f};
  std::vector<ElementConfig> elements;
  InsetsConfig padding;        // Padding: left/right/up/down
  InsetsConfig margin;         // Margin: left/right/up/down
  BorderConfig border;         // Border between margin and padding
  BackgroundConfig background; // Optional background
  ShakeConfig shake_on_down;   // Template-wide shake on down
  float dim_while_down = 0.0f; // Template-wide dim on down

  bool HasAspectRatio() const {
    return aspect_ratio[0] > 0.0f && aspect_ratio[1] > 0.0f;
  }

  float GetAspectRatioValue() const {
    return HasAspectRatio() ? (aspect_ratio[0] / aspect_ratio[1]) : 1.0f;
  }

  bool operator==(const TemplateConfig &) const = default;
};

/**
 * @brief UI layout definition representing a reusable scene shown in a window.
 */
struct SceneConfig {
  int id = 0;
  std::string name;
  std::vector<ElementConfig> elements;

  /**
   * @brief Finds the first element in this scene with the given non-empty name,
   *        optionally filtered by element type, searching recursively into
   *        group elements.
   */
  const ElementConfig *
  FindElementByName(const std::string &element_name,
                    const std::string &required_type = "") const {
    if (element_name.empty()) {
      return nullptr;
    }
    return FindElementByNameInList(elements, element_name, required_type);
  }

  static const ElementConfig *
  FindElementByNameInList(const std::vector<ElementConfig> &list,
                          const std::string &element_name,
                          const std::string &required_type = "") {
    if (element_name.empty()) {
      return nullptr;
    }
    for (const auto &el : list) {
      if ((required_type.empty() || el.type == required_type) &&
          el.name == element_name) {
        return &el;
      }
      if (!el.elements.empty()) {
        if (const ElementConfig *found = FindElementByNameInList(
                el.elements, element_name, required_type)) {
          return found;
        }
      }
    }
    return nullptr;
  }

  bool operator==(const SceneConfig &) const = default;
};

/**
 * @brief Spout output mode supported by a visualization window.
 */
enum class SpoutSupport {
  kNone = 0,
  kOpaque,
  kTransparent
};

inline const char* SpoutSupportToString(SpoutSupport support) {
  switch (support) {
    case SpoutSupport::kOpaque:
      return "Opaque";
    case SpoutSupport::kTransparent:
      return "Transparent";
    case SpoutSupport::kNone:
    default:
      return "None";
  }
}

inline SpoutSupport SpoutSupportFromString(const std::string& value) {
  if (value == "Opaque" || value == "opaque") {
    return SpoutSupport::kOpaque;
  }
  if (value == "Transparent" || value == "transparent") {
    return SpoutSupport::kTransparent;
  }
  return SpoutSupport::kNone;
}

/**
 * @brief Window layout configuration for a single rendering window.
 */
struct WindowConfig {
  int id = 0;
  std::string title;
  std::array<int, 4> rect{100, 100, 1280,
                          720}; // [x, y, width, height] in screen pixels
  int monitor_id = -1; // Preferred monitor (-1 for default/unspecified)
  int scene_id = -1;   // ID of the scene currently shown by this window
  std::vector<int>
      eligible_scene_ids; // IDs of scenes eligible to be shown by this window
  // Optional enforced aspect ratio [width, height]; <= 0 means unspecified.
  std::array<float, 2> aspect_ratio{0.0f, 0.0f};
  SpoutSupport spout_support = SpoutSupport::kNone; // Spout capability
  bool spout_enabled = false; // Expose window as a Spout source (Windows)
  std::string spout_source_name; // Spout sender name (falls back to title)

  bool HasAspectRatio() const {
    return aspect_ratio[0] > 0.0f && aspect_ratio[1] > 0.0f;
  }

  float GetAspectRatioValue() const {
    return HasAspectRatio() ? (aspect_ratio[0] / aspect_ratio[1]) : 0.0f;
  }

  bool IsSceneEligible(int target_scene_id) const {
    return std::find(eligible_scene_ids.begin(), eligible_scene_ids.end(),
                     target_scene_id) != eligible_scene_ids.end();
  }

  void AddEligibleScene(int target_scene_id) {
    if (target_scene_id >= 0 && !IsSceneEligible(target_scene_id)) {
      eligible_scene_ids.push_back(target_scene_id);
    }
  }

  bool RemoveEligibleScene(int target_scene_id) {
    auto it = std::find(eligible_scene_ids.begin(), eligible_scene_ids.end(),
                        target_scene_id);
    if (it == eligible_scene_ids.end()) {
      return false;
    }
    eligible_scene_ids.erase(it);
    return true;
  }

  bool operator==(const WindowConfig &) const = default;

  /**
   * @brief Computes window dimensions constrained to the given aspect ratio.
   *
   * Clamps dimensions to at least kMinWindowDim (100px). When prev_w/prev_h
   * are provided, uses the axis that changed to drive the calculation.
   */
  static std::array<int, 2>
  ComputeAspectRatioSize(int target_w, int target_h,
                         const std::array<float, 2> &ratio_pair, int prev_w = 0,
                         int prev_h = 0) {
    constexpr int kMinWindowDim = 100;
    const int clamped_w = std::max(kMinWindowDim, target_w);
    const int clamped_h = std::max(kMinWindowDim, target_h);

    if (ratio_pair[0] <= 0.0f || ratio_pair[1] <= 0.0f) {
      return {clamped_w, clamped_h};
    }

    const double ratio =
        static_cast<double>(ratio_pair[0]) / static_cast<double>(ratio_pair[1]);

    const int raw_h_for_w = static_cast<int>(std::lround(clamped_w / ratio));
    const int raw_w_for_h = static_cast<int>(std::lround(clamped_h * ratio));
    if ((raw_h_for_w >= kMinWindowDim && clamped_h == raw_h_for_w) ||
        (raw_w_for_h >= kMinWindowDim && clamped_w == raw_w_for_h)) {
      return {clamped_w, clamped_h};
    }

    bool drive_by_width = true;
    if (prev_w > 0 && prev_h > 0) {
      const bool w_changed = (target_w != prev_w);
      const bool h_changed = (target_h != prev_h);
      if (h_changed && !w_changed) {
        drive_by_width = false;
      } else if (w_changed && !h_changed) {
        drive_by_width = true;
      } else if (w_changed && h_changed) {
        const double rel_dw =
            std::abs(target_w - prev_w) / static_cast<double>(prev_w);
        const double rel_dh =
            std::abs(target_h - prev_h) / static_cast<double>(prev_h);
        drive_by_width = (rel_dw >= rel_dh);
      }
    }

    int out_w = clamped_w;
    int out_h = clamped_h;
    if (drive_by_width) {
      out_w = clamped_w;
      out_h = static_cast<int>(std::lround(out_w / ratio));
      if (out_h < kMinWindowDim) {
        out_h = kMinWindowDim;
        out_w = std::max(kMinWindowDim,
                         static_cast<int>(std::lround(out_h * ratio)));
      }
    } else {
      out_h = clamped_h;
      out_w = static_cast<int>(std::lround(out_h * ratio));
      if (out_w < kMinWindowDim) {
        out_w = kMinWindowDim;
        out_h = std::max(kMinWindowDim,
                         static_cast<int>(std::lround(out_w / ratio)));
      }
    }
    return {out_w, out_h};
  }
};

/**
 * @brief Supported event triggers for an automation rule.
 */
enum class AutomationTrigger {
  GameStart,
  EndOfGame,
};

/**
 * @brief Supported actions executed by an automation rule.
 */
enum class AutomationActionType {
  SetScene,
};

inline const char *AutomationTriggerToString(AutomationTrigger trigger) {
  switch (trigger) {
  case AutomationTrigger::GameStart:
    return "game_start";
  case AutomationTrigger::EndOfGame:
    return "end_of_game";
  }
  return "game_start";
}

inline const char *AutomationTriggerDisplayName(AutomationTrigger trigger) {
  switch (trigger) {
  case AutomationTrigger::GameStart:
    return "Game start";
  case AutomationTrigger::EndOfGame:
    return "End of game";
  }
  return "Game start";
}

inline AutomationTrigger AutomationTriggerFromString(const std::string &raw) {
  if (raw == "end_of_game" || raw == "end of game" || raw == "game_end" ||
      raw == "game end") {
    return AutomationTrigger::EndOfGame;
  }
  return AutomationTrigger::GameStart;
}

inline const char *AutomationActionTypeToString(AutomationActionType action) {
  switch (action) {
  case AutomationActionType::SetScene:
    return "set_scene";
  }
  return "set_scene";
}

inline const char *
AutomationActionTypeDisplayName(AutomationActionType action) {
  switch (action) {
  case AutomationActionType::SetScene:
    return "Set scene";
  }
  return "Set scene";
}

inline AutomationActionType
AutomationActionTypeFromString(const std::string &raw) {
  if (raw == "set_scene" || raw == "set scene") {
    return AutomationActionType::SetScene;
  }
  return AutomationActionType::SetScene;
}

/**
 * @brief Configuration for a single delayed automation rule.
 */
struct AutomationConfig {
  int id = 0;
  AutomationTrigger trigger = AutomationTrigger::GameStart;
  float delay_seconds = 0.0f;
  AutomationActionType action = AutomationActionType::SetScene;
  int window_id = -1;
  int scene_id = -1;

  bool operator==(const AutomationConfig &) const = default;
};

/**
 * @brief Complete UI configuration containing all templates, scenes, and
 * visualization windows.
 */
struct UIConfig {
  std::string default_font = "default"; // Global default font
  float text_border_alpha =
      1.0f; // Global default text border alpha (0.0 to 1.0)
  float text_border_size =
      -1.0f; // Global default text border size (<0 = auto, 0 = none, >0 = px)
  std::vector<TemplateConfig> templates;
  std::vector<SceneConfig> scenes;
  std::vector<WindowConfig> windows;
  std::vector<AutomationConfig> automations;

  SceneConfig *FindScene(int scene_id) {
    for (auto &scene : scenes) {
      if (scene.id == scene_id) {
        return &scene;
      }
    }
    return nullptr;
  }

  const SceneConfig *FindScene(int scene_id) const {
    for (const auto &scene : scenes) {
      if (scene.id == scene_id) {
        return &scene;
      }
    }
    return nullptr;
  }

  TemplateConfig *FindTemplate(int template_id) {
    for (auto &tmpl : templates) {
      if (tmpl.id == template_id) {
        return &tmpl;
      }
    }
    return nullptr;
  }

  const TemplateConfig *FindTemplate(int template_id) const {
    for (const auto &tmpl : templates) {
      if (tmpl.id == template_id) {
        return &tmpl;
      }
    }
    return nullptr;
  }

  /**
   * @brief Normalizes a window's eligible scene IDs against configured scenes.
   *
   * Deduplicates IDs, filters unknown IDs when `scenes` is non-empty,
   * ensures the window's active `scene_id` is included if valid, and picks a
   * valid active `scene_id` fallback if the current one is missing.
   */
  void NormalizeWindowEligibleScenes(WindowConfig &win) const {
    std::vector<int> normalized;
    normalized.reserve(win.eligible_scene_ids.size() + 1);
    for (int id : win.eligible_scene_ids) {
      if (id < 0) {
        continue;
      }
      if (!scenes.empty() && FindScene(id) == nullptr) {
        continue;
      }
      if (std::find(normalized.begin(), normalized.end(), id) ==
          normalized.end()) {
        normalized.push_back(id);
      }
    }
    win.eligible_scene_ids = std::move(normalized);

    if (win.scene_id >= 0 &&
        (scenes.empty() || FindScene(win.scene_id) != nullptr)) {
      win.AddEligibleScene(win.scene_id);
    } else if (!win.eligible_scene_ids.empty()) {
      win.scene_id = win.eligible_scene_ids.front();
    } else if (!scenes.empty()) {
      win.scene_id = scenes.front().id;
      win.AddEligibleScene(win.scene_id);
    }
  }

  /**
   * @brief Returns ordered eligible scenes configured for a window.
   */
  std::vector<const SceneConfig *>
  GetEligibleScenesForWindow(const WindowConfig &win) const {
    std::vector<const SceneConfig *> result;
    std::vector<int> seen_ids;
    for (int id : win.eligible_scene_ids) {
      if (std::find(seen_ids.begin(), seen_ids.end(), id) != seen_ids.end()) {
        continue;
      }
      if (const SceneConfig *scene = FindScene(id)) {
        seen_ids.push_back(id);
        result.push_back(scene);
      }
    }
    if (win.scene_id >= 0 && std::find(seen_ids.begin(), seen_ids.end(),
                                       win.scene_id) == seen_ids.end()) {
      if (const SceneConfig *active = FindScene(win.scene_id)) {
        result.push_back(active);
      }
    }
    return result;
  }

  bool operator==(const UIConfig &) const = default;
};

/**
 * @brief Mutable reference to an element in a flattened pre-order element tree.
 */
struct FlattenedElementEntry {
  ElementConfig *element = nullptr;
  std::vector<ElementConfig> *parent_list = nullptr;
  int depth = 0;
  float parent_x = 0.0f;
  float parent_y = 0.0f;
  int index_in_parent = -1;
  int parent_flat_index = -1;
};

/**
 * @brief Const reference to an element in a flattened pre-order element tree.
 */
struct ConstFlattenedElementEntry {
  const ElementConfig *element = nullptr;
  const std::vector<ElementConfig> *parent_list = nullptr;
  int depth = 0;
  float parent_x = 0.0f;
  float parent_y = 0.0f;
  int index_in_parent = -1;
  int parent_flat_index = -1;
};

namespace detail {

template <typename EntryT, typename VectorT>
void FlattenElementsImpl(VectorT &list, int depth, float parent_x,
                         float parent_y, int parent_flat_index,
                         std::vector<EntryT> &out) {
  for (int i = 0; i < static_cast<int>(list.size()); ++i) {
    auto &el = list[i];
    const int flat_idx = static_cast<int>(out.size());
    out.push_back(EntryT{&el, &list, depth, parent_x, parent_y, i,
                         parent_flat_index});
    if (el.type == "group" || !el.elements.empty()) {
      FlattenElementsImpl(el.elements, depth + 1, parent_x + el.rect[0],
                          parent_y + el.rect[1], flat_idx, out);
    }
  }
}

} // namespace detail

/**
 * @brief Flattens a hierarchical element list into pre-order entries.
 */
inline std::vector<FlattenedElementEntry>
FlattenElements(std::vector<ElementConfig> &elements) {
  std::vector<FlattenedElementEntry> out;
  detail::FlattenElementsImpl(elements, 0, 0.0f, 0.0f, -1, out);
  return out;
}

/**
 * @brief Flattens a const hierarchical element list into pre-order entries.
 */
inline std::vector<ConstFlattenedElementEntry>
FlattenElements(const std::vector<ElementConfig> &elements) {
  std::vector<ConstFlattenedElementEntry> out;
  detail::FlattenElementsImpl(elements, 0, 0.0f, 0.0f, -1, out);
  return out;
}

} // namespace live_renderer

#endif // LIVE_RENDERER_CONFIG_UI_CONFIG_HPP_
