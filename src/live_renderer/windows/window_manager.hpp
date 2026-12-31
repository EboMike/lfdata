/**
 * @file window_manager.hpp
 * @brief Manages visualization window instances, placement, minimization, and rendering.
 */

#ifndef LIVE_RENDERER_WINDOWS_WINDOW_MANAGER_HPP_
#define LIVE_RENDERER_WINDOWS_WINDOW_MANAGER_HPP_

#include <memory>
#include <vector>
#include <unordered_map>
#include <SDL.h>
#include "live_renderer/color/lut_3d.hpp"
#include "live_renderer/config/global_config.hpp"
#include "live_renderer/config/preferences_manager.hpp"
#include "live_renderer/config/ui_config.hpp"
#include "live_renderer/feeds/feed_stream_manager.hpp"
#include "live_renderer/feeds/rtsp_feed_reader.hpp"
#include "live_renderer/render/font_renderer.hpp"
#include "live_renderer/render/movie_manager.hpp"
#include "live_renderer/render/spout_output.hpp"
#include "live_renderer/render/texture_manager.hpp"
#include "live_renderer/state/game_state_snapshot.hpp"
#include "live_renderer/windows/ui_editor_interaction.hpp"
#include "live_renderer/windows/visualization_window.hpp"

namespace live_renderer {

class UIEditorWindow;

/**
 * @brief Manages the creation, monitor positioning, persistence, and OpenGL rendering
 *        of all configured visualization windows.
 */
class WindowManager {
public:
    /**
     * @brief Constructs WindowManager with UI configuration and optional preferences manager.
     *
     * Initializes window manager, loads window geometry preferences if available,
     * and creates initial visualization window instances.
     *
     * @param ui_config Reference to active UI layout configuration.
     * @param shared_gl_context Shared OpenGL context for texture/resource sharing.
     * @param preferences_manager Optional pointer to PreferencesManager for geometry persistence.
     */
    WindowManager(
        const UIConfig& ui_config,
        SDL_GLContext shared_gl_context,
        PreferencesManager* preferences_manager = nullptr);

    ~WindowManager();

    /**
     * @brief Synchronizes window instances with the latest UI configuration.
     *
     * Creates new windows, updates existing ones, and destroys removed ones.
     *
     * @param ui_config Updated UI layout configuration.
     */
    void SyncWithConfig(const UIConfig& ui_config);

    /**
     * @brief Renders all active visualization windows for the current frame.
     *
     * Iterates through visible and non-minimized windows and draws their batches.
     *
     * @param state Current game state snapshot.
     * @param is_editor_mode Whether the UI Editor mode is active.
     * @param active_editor_window_index Index of window being edited in editor mode.
     * @param active_editor_template_id Template ID being edited, or -1 if window mode.
     * @param selected_element_index Element index to highlight, or -1 for none.
     */
    void RenderAllWindows(
        const GameStateSnapshot& state,
        bool is_editor_mode,
        int active_editor_window_index,
        int active_editor_template_id,
        int selected_element_index = -1,
        int active_editor_scene_id = -1,
        const std::vector<int>& selected_element_indices = {});

    /**
     * @brief Switches the visualization window at index to show the given scene.
     */
    bool SwitchWindowScene(size_t index, int scene_id);

    /**
     * @brief Transitions the visualization window at index to the given scene.
     */
    bool TransitionWindowScene(
        size_t index,
        int scene_id,
        float duration_s,
        int64_t start_time_ms = -1);

    /**
     * @brief Gets the number of managed visualization windows.
     *
     * @return Total count of visualization windows.
     */
    size_t GetWindowCount() const { return windows_.size(); }

    /**
     * @brief Gets the vector of VisualizationWindow pointers.
     *
     * @return Const reference to vector of VisualizationWindow unique pointers.
     */
    const std::vector<std::unique_ptr<VisualizationWindow>>& GetWindows() const {
        return windows_;
    }

    /**
     * @brief Gets a pointer to the VisualizationWindow at the given index.
     *
     * @param index Index of the window.
     * @return Pointer to VisualizationWindow or nullptr if out of range.
     */
    VisualizationWindow* GetWindow(size_t index) const;

    /**
     * @brief Gets the underlying SDL_Window pointer for a window index.
     *
     * @param index Index of the window.
     * @return Pointer to SDL_Window, or nullptr if out of range.
     */
    SDL_Window* GetSdlWindow(size_t index) const;

    /**
     * @brief Checks whether the window at the given index is minimized.
     *
     * @param index Index of the window.
     * @return True if minimized, false otherwise.
     */
    bool IsWindowMinimized(size_t index) const;

    /**
     * @brief Minimizes the visualization window at the given index.
     *
     * @param index Index of the window.
     */
    void MinimizeWindow(size_t index);

    /**
     * @brief Restores a minimized visualization window at the given index.
     *
     * @param index Index of the window.
     */
    void RestoreWindow(size_t index);

    /**
     * @brief Sets the anchor main control window pointer for placement.
     *
     * @param main_window Pointer to main SDL_Window.
     */
    void SetMainWindow(SDL_Window* main_window) {
        main_control_window_ = main_window;
    }

    /**
     * @brief Gets the active template visualization window pointer.
     *
     * @return Pointer to template VisualizationWindow or nullptr if none.
     */
    VisualizationWindow* GetTemplateWindow() const {
        return template_instance_
            ? template_instance_->vis_window.get()
            : nullptr;
    }

    /**
     * @brief Gets the underlying SDL_Window pointer for the template editor.
     *
     * @return Pointer to template SDL_Window, or nullptr if none.
     */
    SDL_Window* GetTemplateSdlWindow() const {
        return template_instance_ ? template_instance_->sdl_window : nullptr;
    }

    /**
     * @brief Synchronizes the template editor visualization window.
     *
     * @param active_template_id Template ID being edited, or -1 to hide.
     * @param tmpl Optional pointer to TemplateConfig.
     */
    void SyncTemplateWindow(
        int active_template_id, const TemplateConfig* tmpl);

    /**
     * @brief Sets or updates the preferences manager.
     *
     * @param preferences_manager Pointer to PreferencesManager.
     */
    void SetPreferencesManager(PreferencesManager* preferences_manager) {
        preferences_manager_ = preferences_manager;
    }

    /**
     * @brief Updates color correction profiles and loads their .cube LUTs.
     */
    void SetColorProfiles(
        const std::vector<ColorProfileConfig>& profiles,
        const std::string& base_dir = "");

    /**
     * @brief Sets the caller's working directory for resolving relative assets.
     *
     * @param dir Directory path from which the application was launched.
     */
    void SetCallerDirectory(const std::string& dir);

    /**
     * @brief Updates the configured live RTSP feeds available for "feed" elements.
     *
     * @param feeds Vector of FeedConfig entries from GlobalConfig.
     */
    void SetFeeds(const std::vector<FeedConfig>& feeds);

    /**
     * @brief Sets the shared FeedStreamManager used for persistent feed readers.
     */
    void SetFeedStreamManager(FeedStreamManager* stream_manager);

    /**
     * @brief Gets the current preferences manager pointer.
     *
     * @return Pointer to PreferencesManager, or nullptr if none set.
     */
    PreferencesManager* GetPreferencesManager() const {
        return preferences_manager_;
    }

    /**
     * @brief Processes SDL events for visualization windows.
     *
     * Handles window events (minimization on close, move/resize geometry persistence)
     * as well as interactive mouse dragging (move and resize) during UI Editor Mode.
     *
     * @param event SDL_Event to inspect and handle.
     * @param is_editor_mode Whether UI Editor mode is currently active.
     * @param editor_window Optional pointer to UIEditorWindow for element manipulation.
     * @return True if handled by a visualization window, false otherwise.
     */
    bool HandleEvent(
        const SDL_Event& event,
        bool is_editor_mode = false,
        UIEditorWindow* editor_window = nullptr);

    /**
     * @brief Gets the UI editor interaction handler.
     *
     * @return Reference to UIEditorInteraction.
     */
    UIEditorInteraction& GetEditorInteraction() { return editor_interaction_; }

    /**
     * @brief Gets the UI editor interaction handler (const).
     *
     * @return Const reference to UIEditorInteraction.
     */
    const UIEditorInteraction& GetEditorInteraction() const {
        return editor_interaction_;
    }

    /**
     * @brief Sets whether VSync is enabled on all managed OpenGL window contexts.
     */
    void SetVsyncEnabled(bool enabled);

    /**
     * @brief Returns whether VSync is enabled on managed OpenGL windows.
     */
    bool IsVsyncEnabled() const { return vsync_enabled_; }

    /**
     * @brief Destroys all visualization windows and releases their GL resources.
     */
    void DestroyAllWindows();

private:
    struct WindowInstance {
        int id = 0;
        SDL_Window* sdl_window = nullptr;
        SDL_GLContext gl_context = nullptr;
        std::unique_ptr<VisualizationWindow> vis_window;
        bool is_minimized = false;
        void* native_hwnd = nullptr;
        std::unique_ptr<SpoutOutput> spout_output;
    };

    void CreateWindowInstance(const WindowConfig& config, const UIConfig& ui_config);
    void DestroyWindowInstance(WindowInstance& instance);
    void ApplyWindowDimensions(
        WindowInstance& instance,
        size_t index,
        int width,
        int height,
        bool resize_sdl);
    void EnforceInstanceAspectRatio(WindowInstance& instance, size_t index);
    void RenderWindowBatch(
        WindowInstance& instance,
        const RenderBatch& batch,
        int64_t current_time_ms = 0);
    void RenderFeedQuad(const RenderCommand& cmd);

    struct FeedRenderSlot {
        std::string url;
        std::unique_ptr<RtspFeedReader> reader;
        unsigned int texture_id = 0;
        int width = 0;
        int height = 0;
        uint64_t frame_seq = 0;
        std::vector<uint8_t> rgba_buf;
    };

#ifdef _WIN32
    static void SDLCALL WindowsMessageHook(
        void* userdata,
        void* hWnd,
        unsigned int message,
        Uint64 wParam,
        Sint64 lParam);
    void HandleWindowsSizing(
        void* hwnd,
        unsigned int message,
        Uint64 wParam,
        Sint64 lParam);
#endif

    const UIConfig& ui_config_;
    SDL_GLContext shared_gl_context_ = nullptr;
    SDL_Window* main_control_window_ = nullptr;
    PreferencesManager* preferences_manager_ = nullptr;
    std::vector<WindowInstance> instances_;
    std::unique_ptr<WindowInstance> template_instance_;
    std::vector<std::unique_ptr<VisualizationWindow>> windows_;
    std::unique_ptr<FontRenderer> font_renderer_;
    std::unique_ptr<TextureManager> texture_manager_;
    std::unique_ptr<MovieManager> movie_manager_;
    std::vector<FeedConfig> feeds_;
    std::unordered_map<int, Lut3D> color_profile_luts_;
    FeedStreamManager* stream_manager_ = nullptr;
    std::unordered_map<std::string, FeedRenderSlot> feed_slots_;
    UIEditorInteraction editor_interaction_;
    bool vsync_enabled_ = true;
};

}  // namespace live_renderer

#endif  // LIVE_RENDERER_WINDOWS_WINDOW_MANAGER_HPP_
