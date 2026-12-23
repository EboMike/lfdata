#ifndef LIVE_RENDERER_WINDOWS_ELEMENT_PROPERTY_INSPECTOR_HPP_
#define LIVE_RENDERER_WINDOWS_ELEMENT_PROPERTY_INSPECTOR_HPP_

#include <functional>
#include <string>
#include <string_view>
#include <vector>
#include "live_renderer/config/global_config.hpp"
#include "live_renderer/config/ui_config.hpp"

namespace live_renderer {

/**
 * @brief Describes a single template placeholder argument and its meaning.
 */
struct TemplateArgumentInfo {
    const char* placeholder;
    const char* scope;
    const char* meaning;
};

/**
 * @brief Property inspector component for viewing and modifying ElementConfig properties.
 *
 * Renders Dear ImGui widgets for element position, typography, colors, asset paths,
 * scorecard/roster layout options, and element deletion/reordering callbacks.
 */
class ElementPropertyInspector {
public:
    struct Callbacks {
        std::function<void()> on_delete;
        std::function<void()> on_move_up;
        std::function<void()> on_move_down;
    };

    ElementPropertyInspector() = default;
    ~ElementPropertyInspector() = default;

    void SetConfigDirectory(const std::string& dir) { config_dir_ = dir; }
    const std::string& GetConfigDirectory() const { return config_dir_; }

    /**
     * @brief Renders the property inspector UI for the given element.
     * @param element Reference to the ElementConfig being inspected and edited.
     * @param ui_config Const reference to UIConfig (used to populate template dropdowns).
     * @param callbacks Actions for element deletion and reordering.
     */
    void Render(
        ElementConfig& element,
        const UIConfig& ui_config,
        const Callbacks& callbacks = {},
        const std::vector<FeedConfig>& feeds = {},
        int active_window_index = -1,
        int selected_count = 1,
        int active_scene_id = -1);

    /**
     * @brief Renders the property inspector for one or more selected elements
     *        and propagates any modified field values to all selected items.
     * @param elements Pointers to all currently selected elements.
     * @param primary Primary selected element whose values are displayed.
     * @param ui_config Const reference to UIConfig.
     * @param callbacks Actions for element deletion and reordering.
     * @param feeds Available live video feeds.
     * @param active_window_index Active window index or -1 in template mode.
     * @param active_scene_id Active scene ID or -1 to fall back to window scene.
     */
    void RenderMulti(
        const std::vector<ElementConfig*>& elements,
        ElementConfig* primary,
        const UIConfig& ui_config,
        const Callbacks& callbacks = {},
        const std::vector<FeedConfig>& feeds = {},
        int active_window_index = -1,
        int active_scene_id = -1);

    /**
     * @brief Propagates every field that differs between @p before and @p after
     *        to all elements in @p targets.
     */
    static void ApplyChangedElementFields(
        const ElementConfig& before,
        const ElementConfig& after,
        const std::vector<ElementConfig*>& targets);

    /**
     * @brief Renders margin, padding, border, and background controls for a
     *        template.
     * @param tmpl Template configuration to inspect and modify.
     */
    void RenderTemplateBoxControls(TemplateConfig& tmpl);

    /**
     * @brief Renders the floating Template Arguments reference window when open.
     * @param target_element Optional element whose text field receives clicked
     *        template arguments.
     */
    void RenderTemplateArgumentsWindow(ElementConfig* target_element = nullptr);

    /**
     * @brief Inserts a template placeholder into the target element's text at
     *        the tracked cursor position and advances the cursor.
     * @param target_element Element whose text receives the placeholder.
     * @param placeholder Template placeholder string to insert.
     */
    void InsertTemplateArgument(
        ElementConfig* target_element, std::string_view placeholder);

    size_t GetTextCursorPos() const { return text_cursor_pos_; }
    void SetTextCursorPos(size_t pos) { text_cursor_pos_ = pos; }

    bool IsTemplateArgumentsWindowOpen() const {
        return show_template_args_window_;
    }

    void SetTemplateArgumentsWindowOpen(bool open) {
        show_template_args_window_ = open;
    }

    /**
     * @brief Returns all supported template placeholder arguments and meanings.
     * @return Const reference to the static list of TemplateArgumentInfo entries.
     */
    static const std::vector<TemplateArgumentInfo>& GetTemplateArguments();

    /**
     * @brief Parses a #RRGGBB or #RRGGBBAA hex string into normalized RGBA floats.
     */
    static void ParseHexToRgba(const std::string& hex, float rgba[4]);

    /**
     * @brief Formats normalized RGBA floats into #RRGGBB (or #RRGGBBAA when alpha < 255).
     */
    static std::string RgbaToHex(const float rgba[4]);

    /**
     * @brief Returns the display label for a player_hud element's player source.
     */
    static std::string GetPlayerHudSourceLabel(
        const ElementConfig& element,
        const std::vector<FeedConfig>& feeds,
        const SceneConfig* scene = nullptr);

    /**
     * @brief Assigns a Stream Control focus player index to a player_hud element.
     */
    static void SelectPlayerHudFocusPlayer(
        ElementConfig& element,
        int focus_player_index);

    /**
     * @brief Assigns a live feed to a player_hud element.
     */
    static void SelectPlayerHudFeed(
        ElementConfig& element,
        const std::string& feed_name);

    /**
     * @brief Assigns a scene feed element (by Element Name) to a player_hud element.
     */
    static void SelectPlayerHudFeedElement(
        ElementConfig& element,
        const std::string& feed_element_name);

    /**
     * @brief Clears all player source bindings on a player_hud element.
     */
    static void ClearPlayerHudSource(ElementConfig& element);

    /**
     * @brief Adds (@p dx, @p dy) to the relative (X, Y) position of all elements.
     */
    static void ApplyGroupOffset(
        const std::vector<ElementConfig*>& elements,
        float dx,
        float dy);

    /**
     * @brief Returns true if at least 2 elements are provided and none overlap
     *        horizontally.
     */
    static bool CanDistributeAlongX(
        const std::vector<ElementConfig*>& elements);

    /**
     * @brief Returns true if at least 2 elements are provided and none overlap
     *        vertically.
     */
    static bool CanDistributeAlongY(
        const std::vector<ElementConfig*>& elements);

    /**
     * @brief Spaces elements evenly between the leftmost and rightmost edges
     *        when none overlap horizontally.
     * @return True if distribution was applied, false if overlapping or < 2.
     */
    static bool DistributeAlongX(const std::vector<ElementConfig*>& elements);

    /**
     * @brief Spaces elements evenly between the topmost and bottommost edges
     *        when none overlap vertically.
     * @return True if distribution was applied, false if overlapping or < 2.
     */
    static bool DistributeAlongY(const std::vector<ElementConfig*>& elements);

private:
    void RenderHeaderAndActions(
        const ElementConfig& element,
        const Callbacks& callbacks,
        int selected_count = 1);

    void RenderGeometryControls(ElementConfig& element);
    void RenderPaddingAndMarginControls(
        InsetsConfig& padding,
        InsetsConfig& margin,
        const char* id_suffix);
    void RenderBorderControls(ElementConfig& element);
    void RenderBorderConfigControls(
        BorderConfig& border,
        const char* id_suffix);
    void RenderCounterControls(ElementConfig& element);
    void RenderMomentumControls(ElementConfig& element);
    void RenderTextControls(ElementConfig& element, const UIConfig& ui_config);
    void RenderImageControls(ElementConfig& element);
    void RenderDowntimeBarControls(ElementConfig& element);
    void RenderPlayerHudBorderControls(ElementConfig& element);
    void RenderMovieControls(ElementConfig& element);
    void RenderFeedControls(
        ElementConfig& element, const std::vector<FeedConfig>& feeds);
    void RenderMapControls(
        ElementConfig& element,
        const UIConfig& ui_config,
        int active_window_index,
        int active_scene_id);
    void RenderScorecardControls(
        ElementConfig& element, const UIConfig& ui_config);
    void RenderPlayerHudControls(
        ElementConfig& element,
        const UIConfig& ui_config,
        const std::vector<FeedConfig>& feeds,
        int active_window_index,
        int active_scene_id);
    void RenderBackgroundControls(ElementConfig& element);
    void RenderBackgroundSection(
        const char* title,
        const char* id_suffix,
        BackgroundConfig& bg);
    void RenderColorControl(
        const char* label,
        const char* id_suffix,
        std::string& color_hex,
        bool with_alpha);
    void RenderScrollerControls(ElementConfig& element);
    void RenderMessagesDisplayControls(ElementConfig& element);
    void RenderPlayerProfileEffectsControls(ElementConfig& element);
    void RenderGroupTranslationControls(
        const std::vector<ElementConfig*>& elements);

    enum class PathPickerKind {
        Image,
        Movie,
        Yaml,
    };

    void RenderPathInputWithPicker(
        const char* label,
        const char* input_id,
        const char* browse_id,
        std::string& path_value,
        PathPickerKind kind);

    std::string config_dir_;
    bool show_template_args_window_ = false;
    const ElementConfig* last_text_element_ = nullptr;
    size_t text_cursor_pos_ = 0;
    std::string cached_map_path_;
    std::string cached_map_base_dir_;
    bool cached_map_valid_ = false;
    size_t cached_map_location_count_ = 0;
    std::string cached_map_error_;
    float group_x_offset_ = 0.0f;
    float group_y_offset_ = 0.0f;
};

}  // namespace live_renderer

#endif  // LIVE_RENDERER_WINDOWS_ELEMENT_PROPERTY_INSPECTOR_HPP_

