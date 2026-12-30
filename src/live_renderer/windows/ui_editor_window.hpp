#ifndef LIVE_RENDERER_WINDOWS_UI_EDITOR_WINDOW_HPP_
#define LIVE_RENDERER_WINDOWS_UI_EDITOR_WINDOW_HPP_

#include <cstddef>
#include <functional>
#include <string>
#include <vector>
#include <SDL.h>
#include "live_renderer/config/global_config.hpp"
#include "live_renderer/config/ui_config.hpp"
#include "live_renderer/windows/element_property_inspector.hpp"

namespace live_renderer {

/**
 * @brief Control window active during UI Editor Mode.
 *
 * Replaces the main control window when editing layouts.
 * Supports window navigation, creating windows/templates, adding elements,
 * template-specific editing mode, and saving UI configuration back.
 */
class UIEditorWindow {
public:
    struct Callbacks {
        std::function<void()> on_save_and_back;
        std::function<void(int window_index)> on_active_window_changed;
        std::function<void(int template_id)> on_active_template_changed;
        std::function<void(int scene_id)> on_active_scene_changed;
    };

    explicit UIEditorWindow(UIConfig& ui_config, std::string ui_config_file = "");
    ~UIEditorWindow() = default;

    void SetCallbacks(Callbacks callbacks);
    void SetUIConfigFile(const std::string& path) { ui_config_file_ = path; }
    const std::string& GetUIConfigFile() const { return ui_config_file_; }
    void SetAvailableFeeds(const std::vector<FeedConfig>& feeds) {
        available_feeds_ = feeds;
    }
    const std::vector<FeedConfig>& GetAvailableFeeds() const {
        return available_feeds_;
    }

    /**
     * @brief Renders the UI Editor Control interface using Dear ImGui.
     */
    void RenderImGui();

    // Editor actions
    void ClickNewWindow();
    bool ConfirmNewWindow(
        const std::string& title,
        float aspect_w = 0.0f,
        float aspect_h = 0.0f);
    void CancelNewWindow();

    void ClickNextWindow();
    void ClickPreviousWindow();

    void ClickAddElement();
    bool ConfirmAddElement(
        const std::string& type_name,
        int target_group_flat_index = -1);
    void CancelAddElement();

    void ClickNewTemplate();
    bool ConfirmNewTemplate(const std::string& name, const std::string& type);
    void CancelNewTemplate();

    void ClickNewScene();
    bool ConfirmNewScene(const std::string& name);
    void CancelNewScene();

    void SelectTemplateForEditing(int template_id);
    void DoneWithTemplate();

    bool ClickSaveAndBack();
    bool ClickSaveAndExit();
    bool SaveAndExit();

    // Undo stack & keyboard shortcut handling
    bool CanUndo() const { return !undo_stack_.empty(); }
    size_t GetUndoStackSize() const { return undo_stack_.size(); }
    bool Undo();
    void ResetUndoHistory();
    bool HandleSdlEvent(const SDL_Event& event, bool want_text_input = false);

    // Coalesced canvas drag/resize edit tracking
    void BeginInteractionEdit();
    void EndInteractionEdit();
    bool IsInteractionEditActive() const { return interaction_edit_active_; }

    // Element selection and manipulation
    int GetSelectedElementIndex() const { return selected_element_index_; }
    void SetSelectedElementIndex(int index);
    const std::vector<int>& GetSelectedElementIndices() const {
        return selected_element_indices_;
    }
    void SetSelectedElementIndices(
        const std::vector<int>& indices,
        int primary_index = -1);
    void ToggleElementSelection(int index);
    bool IsElementSelected(int index) const;
    bool HasMultiSelection() const {
        return selected_element_indices_.size() > 1;
    }

    ElementConfig* GetSelectedElement();
    const ElementConfig* GetSelectedElement() const;
    std::vector<ElementConfig*> GetSelectedElements();
    std::vector<const ElementConfig*> GetSelectedElements() const;

    void DeleteSelectedElement();
    void MoveSelectedElementUp();
    void MoveSelectedElementDown();
    bool MoveElementToGroup(int element_flat_index, int target_group_flat_index);

    std::vector<ElementConfig>& GetActiveElements();
    const std::vector<ElementConfig>& GetActiveElements() const;

    // State queries
    int GetActiveWindowIndex() const { return active_window_index_; }
    void SetActiveWindowIndex(int index);
    WindowConfig* GetActiveWindow();
    const WindowConfig* GetActiveWindow() const;
    bool SetActiveWindowAspectRatio(float width_ratio, float height_ratio);
    void ClearActiveWindowAspectRatio();
    std::array<float, 2> GetActiveWindowAspectRatio() const;
    bool IsActiveWindowAspectRatioEnforced() const;
    void UpdateWindowDimensions(int window_id, int width, int height);
    bool SetActiveWindowScene(int scene_id);
    bool SetActiveWindowSpoutSupport(SpoutSupport support);
    bool SetActiveWindowSpoutSourceName(const std::string& name);
    bool IsSceneEligibleForActiveWindow(int scene_id) const;
    bool SetSceneEligibleForActiveWindow(int scene_id, bool eligible);

    int GetActiveSceneId() const { return active_scene_id_; }
    void SetActiveSceneId(int scene_id);
    SceneConfig* GetActiveScene();
    const SceneConfig* GetActiveScene() const;

    int GetSelectedTemplateId() const { return selected_template_id_; }
    bool IsEditingTemplate() const { return selected_template_id_ >= 0; }

    TemplateConfig* GetActiveTemplate();
    const TemplateConfig* GetActiveTemplate() const;
    bool SetActiveTemplateAspectRatio(float width_ratio, float height_ratio);
    std::array<float, 2> GetActiveTemplateAspectRatio() const;

    bool IsNewWindowModalOpen() const { return show_new_window_modal_; }
    bool IsNewSceneModalOpen() const { return show_new_scene_modal_; }
    bool IsNewTemplateModalOpen() const { return show_new_template_modal_; }
    bool IsAddElementModalOpen() const { return show_add_element_modal_; }
    bool IsAnyModalOpen() const {
        return show_new_window_modal_ ||
               show_new_scene_modal_ ||
               show_new_template_modal_ ||
               show_add_element_modal_;
    }

    // Helpers for element types allowed in current context
    std::vector<std::string> GetAvailableElementTypes() const;

private:
    struct UndoEntry {
        UIConfig ui_config;
        int active_window_index = 0;
        int active_scene_id = -1;
        int selected_template_id = -1;
        int selected_element_index = -1;
        std::vector<int> selected_element_indices;
    };

    static constexpr size_t kMaxUndoHistory = 100;

    UndoEntry CaptureUndoSnapshot() const;
    void PushUndoSnapshot(UndoEntry entry);
    void SyncPendingUndoBaseline();

    void RenderTopControls();
    void RenderGlobalProperties();
    void RenderScenesListBox();
    void RenderTemplatesListBox();
    void RenderActiveDetails();
    void RenderActiveWindowProperties(WindowConfig& win);
    void RenderElementsListBox();
    void RenderSelectedElementInspector();
    void RenderModals();

    int GenerateNextWindowId() const;
    int GenerateNextSceneId() const;
    int GenerateNextTemplateId() const;

    UIConfig& ui_config_;
    std::string ui_config_file_;
    Callbacks callbacks_;

    int active_window_index_ = 0;
    int active_scene_id_ = -1;
    int selected_template_id_ = -1; // -1 means viewing/editing scenes
    int selected_element_index_ = -1; // -1 means no element selected
    std::vector<int> selected_element_indices_; // sorted unique indices
    int last_focused_element_list_index_ = -1;

    ElementPropertyInspector property_inspector_;
    std::vector<FeedConfig> available_feeds_;

    // Modals state
    bool show_new_window_modal_ = false;
    bool pending_open_new_window_ = false;
    char new_window_title_buf_[256]{};
    bool new_window_enforce_aspect_ratio_ = false;
    float new_window_aspect_w_ = 16.0f;
    float new_window_aspect_h_ = 9.0f;

    bool show_new_template_modal_ = false;
    bool pending_open_new_template_ = false;
    char new_template_name_buf_[256]{};
    int new_template_type_index_ = 0;

    bool show_new_scene_modal_ = false;
    bool pending_open_new_scene_ = false;
    char new_scene_name_buf_[256]{};

    bool show_add_element_modal_ = false;
    bool pending_open_add_element_ = false;
    int add_element_type_index_ = 0;
    int add_element_target_group_index_ = -1;

    std::string editor_error_message_;

    std::vector<UndoEntry> undo_stack_;
    UndoEntry pending_imgui_snapshot_;
    bool imgui_edit_active_ = false;
    UndoEntry interaction_snapshot_;
    bool interaction_edit_active_ = false;
};

}  // namespace live_renderer

#endif  // LIVE_RENDERER_WINDOWS_UI_EDITOR_WINDOW_HPP_

