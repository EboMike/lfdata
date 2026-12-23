#ifndef LIVE_RENDERER_WINDOWS_VISUALIZATION_WINDOW_HPP_
#define LIVE_RENDERER_WINDOWS_VISUALIZATION_WINDOW_HPP_

#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "live_renderer/components/event_scroller_tracker.hpp"
#include "live_renderer/components/list_animation_tracker.hpp"
#include "live_renderer/components/messages_display_tracker.hpp"
#include "live_renderer/components/shake_tracker.hpp"
#include "live_renderer/config/global_config.hpp"
#include "live_renderer/config/map_definition.hpp"
#include "live_renderer/config/ui_config.hpp"
#include "live_renderer/feeds/feed_stream_manager.hpp"
#include "live_renderer/render/render_batch.hpp"
#include "live_renderer/state/game_state_snapshot.hpp"

namespace live_renderer {

/**
 * @brief Manages visualization and element layout computation for a single render window.
 *
 * Transforms relative coordinates (0.0 to 1.0) into pixel coordinates, resolves
 * placeholders, evaluates game state (scores, timers, rosters, events), and
 * generates an optimized RenderBatch for OpenGL rendering.
 */
class VisualizationWindow {
public:
    VisualizationWindow(WindowConfig config, const UIConfig& ui_config);
    ~VisualizationWindow() = default;

    const WindowConfig& GetConfig() const { return config_; }
    void SetConfig(const WindowConfig& config);

    void SetScene(const SceneConfig& scene);
    bool SwitchScene(int scene_id);
    bool TransitionToScene(
        int scene_id,
        float duration_s,
        int64_t start_time_ms = -1);
    void SyncSceneFromUIConfig();
    bool IsTransitioning() const { return transition_.has_value(); }
    float GetTransitionProgress(int64_t current_time_ms) const;
    int GetActiveSceneId() const;
    const SceneConfig* GetActiveScene() const;

    int GetId() const { return config_.id; }
    const std::string& GetTitle() const { return config_.title; }
    int GetWidth() const { return config_.rect[2]; }
    int GetHeight() const { return config_.rect[3]; }

    void SetDimensions(int width, int height);

    void SetFeeds(const std::vector<FeedConfig>& feeds) { feeds_ = feeds; }
    void SetFeedStreamManager(const FeedStreamManager* stream_manager) {
        stream_manager_ = stream_manager;
    }

    void SetPreviewTemplate(const TemplateConfig& tmpl) {
        preview_template_ = tmpl;
    }
    void ClearPreviewTemplate() {
        preview_template_.reset();
    }
    bool IsTemplatePreview() const {
        return preview_template_.has_value();
    }

    /**
     * @brief Generates all 2D draw commands for the window given the active game state snapshot.
     * @param state Active GameStateSnapshot (or mock state if previewing in editor).
     * @return Prepared RenderBatch containing ordered draw commands.
     */
    RenderBatch GenerateBatch(
        const GameStateSnapshot& state,
        int64_t current_time_ms = 0,
        int highlight_element_index = -1) const;

    /**
     * @brief Generates all 2D draw commands for the window, highlighting
     *        multiple selected elements.
     */
    RenderBatch GenerateBatch(
        const GameStateSnapshot& state,
        int64_t current_time_ms,
        const std::vector<int>& highlight_element_indices) const;

    /**
     * @brief Converts relative rect [x, y, w, h] to absolute window pixels.
     *
     * Coordinates assume a 16:9 aspect ratio anchored at top-left (0,0),
     * where y=1.0 represents the window height and x=1.0 represents
     * height * 16 / 9.
     */
    std::array<float, 4> RelativeToPixelRect(
        const std::array<float, 4>& rel_rect) const;

    /**
     * @brief Computes padding rect enclosing content rect plus padding.
     */
    static std::array<float, 4> ComputePaddingRect(
        const std::array<float, 4>& content_px,
        const InsetsConfig& padding,
        float ref_w,
        float ref_h);

    /**
     * @brief Computes extents rect enclosing content rect + padding + margin.
     */
    static std::array<float, 4> ComputeExtentsRect(
        const std::array<float, 4>& content_px,
        const InsetsConfig& padding,
        const InsetsConfig& margin,
        float ref_w,
        float ref_h);

    /**
     * @brief Computes padding pixel rect for an element in this window.
     */
    std::array<float, 4> ComputePaddingPixelRect(
        const ElementConfig& element,
        const std::array<float, 4>& content_px_rect) const;

    /**
     * @brief Computes extents pixel rect for an element in this window.
     */
    std::array<float, 4> ComputeExtentsPixelRect(
        const ElementConfig& element,
        const std::array<float, 4>& content_px_rect) const;

    /**
     * @brief Renders all elements of a player_hud template in a player context.
     */
    void RenderPlayerHud(
        const TemplateConfig& hud_tmpl,
        const PlayerSnapshot& player,
        const std::array<float, 4>& hud_px_rect,
        const GameStateSnapshot& state,
        int64_t current_time_ms,
        RenderBatch& batch) const;

    /**
     * @brief Resolves the player attached to a player_hud element via focus
     *        player index, assigned feed, or linked scene feed element.
     */
    std::optional<PlayerSnapshot> ResolvePlayerForPlayerHud(
        const ElementConfig& element,
        const GameStateSnapshot& state) const;

    /**
     * @brief Computes downtime elapsed progress [0, 1) if player is down.
     */
    static std::optional<float> ComputeDowntimeProgress(
        const PlayerSnapshot& player,
        const GameStateSnapshot& state,
        int64_t current_time_ms);

private:
    bool GeneratePlayerHudDowntimeBarCommands(
        const ElementConfig& element,
        const PlayerSnapshot& player,
        const std::array<float, 4>& pixel_rect,
        const GameStateSnapshot& state,
        int64_t current_time_ms,
        RenderBatch& batch) const;
    bool GeneratePlayerHudBorderCommands(
        const ElementConfig& element,
        const PlayerSnapshot& player,
        const std::array<float, 4>& pixel_rect,
        const GameStateSnapshot& state,
        int64_t current_time_ms,
        RenderBatch& batch) const;
    void GeneratePlayerHudPlayerEventsCommands(
        const ElementConfig& element,
        const PlayerSnapshot& player,
        const std::array<float, 4>& pixel_rect,
        float hud_ref_height_px,
        int64_t current_time_ms,
        RenderBatch& batch) const;
    void GenerateElementCommands(
        const ElementConfig& element,
        const GameStateSnapshot& state,
        int64_t current_time_ms,
        RenderBatch& batch) const;

    void GenerateGameTimerCommands(
        const ElementConfig& element,
        const GameStateSnapshot& state,
        int64_t current_time_ms,
        RenderBatch& batch) const;

    void GenerateTeamScorecardCommands(
        const ElementConfig& element,
        int team_id,
        const GameStateSnapshot& state,
        int64_t current_time_ms,
        RenderBatch& batch) const;

    void GenerateGameScorecardCommands(
        const ElementConfig& element,
        const GameStateSnapshot& state,
        int64_t current_time_ms,
        RenderBatch& batch) const;

    void GenerateTeamRosterCommands(
        const ElementConfig& element,
        int team_id,
        const GameStateSnapshot& state,
        int64_t current_time_ms,
        RenderBatch& batch) const;

    void RenderPlayerProfileCard(
        const TemplateConfig* profile_tmpl,
        const PlayerSnapshot& player,
        const std::string& team_rgb,
        const std::array<float, 4>& card_px_rect,
        float win_h,
        RenderBatch& batch,
        int64_t current_time_ms = 0,
        const ShakeConfig& container_shake = ShakeConfig{},
        const std::string& resolved_team_name = "",
        int team_score = 0,
        const std::string& game_type = "",
        const std::string& center = "") const;

    void GenerateEventScrollerCommands(
        const ElementConfig& element,
        const GameStateSnapshot& state,
        int64_t current_time_ms,
        RenderBatch& batch) const;

    void GenerateImportantMessagesCommands(
        const ElementConfig& element,
        const GameStateSnapshot& state,
        int64_t current_time_ms,
        RenderBatch& batch) const;

    void RenderTrackedMessagesCommands(
        const ElementConfig& element,
        const std::vector<ImportantEventItem>& events,
        const std::string& display_key,
        const std::array<float, 4>& base_px_rect,
        float ref_height_px,
        const std::string& default_alignment,
        int64_t current_time_ms,
        RenderBatch& batch) const;

    void GenerateBackgroundCommands(
        const BackgroundConfig& bg,
        const std::array<float, 4>& pixel_rect,
        int team_id,
        const GameStateSnapshot& state,
        RenderBatch& batch) const;

    void GenerateBorderCommands(
        const BorderConfig& border,
        const std::array<float, 4>& pixel_rect,
        int team_id,
        const GameStateSnapshot& state,
        RenderBatch& batch) const;

    const TemplateConfig* FindTemplate(int template_id) const;
    const std::vector<ElementConfig>& GetActiveElements() const;
    ElementConfig ResolveElementFont(const ElementConfig& element) const;
    float ComputeTeamScorecardHeightPx(
        const ElementConfig& element,
        int team_id,
        const GameStateSnapshot& state) const;
    const MapDefinition* GetOrLoadMapDefinition(
        const std::string& path) const;

    struct SceneTransitionState {
        SceneConfig from_scene;
        SceneConfig to_scene;
        int64_t start_time_ms = 0;
        int64_t duration_ms = 0;
        bool start_on_next_frame = false;
    };

    WindowConfig config_;
    const UIConfig& ui_config_;
    std::optional<SceneConfig> active_scene_;
    mutable std::optional<SceneTransitionState> transition_;
    std::vector<FeedConfig> feeds_;
    const FeedStreamManager* stream_manager_ = nullptr;
    std::optional<TemplateConfig> preview_template_;
    mutable ListAnimationTracker list_animation_tracker_;
    mutable MessagesDisplayTracker messages_display_tracker_;
    mutable EventScrollerTracker event_scroller_tracker_;
    mutable ShakeTracker shake_tracker_;
    mutable std::unordered_map<std::string, MapDefinition>
        cached_map_definitions_;
    mutable std::unordered_set<std::string> failed_map_definitions_;
};

}  // namespace live_renderer

#endif  // LIVE_RENDERER_WINDOWS_VISUALIZATION_WINDOW_HPP_

