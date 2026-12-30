#include "live_renderer/windows/ui_editor_window.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <imgui.h>
#include "live_renderer/config/config_serializer.hpp"
#include "live_renderer/widgets/font_dialog.hpp"
#include "live_renderer/windows/ui_editor_constants.hpp"

namespace live_renderer {

UIEditorWindow::UIEditorWindow(UIConfig& ui_config, std::string ui_config_file)
    : ui_config_(ui_config),
      ui_config_file_(std::move(ui_config_file)) {
    if (ui_config_.scenes.empty()) {
        SceneConfig default_scene;
        default_scene.id = 1;
        default_scene.name = "Main Scoreboard Scene";
        ui_config_.scenes.push_back(default_scene);
    }
    if (ui_config_.windows.empty()) {
        WindowConfig default_win;
        default_win.id = 1;
        default_win.title = "Main Scoreboard Window";
        default_win.rect = {100, 100, 1280, 720};
        default_win.scene_id = ui_config_.scenes.front().id;
        default_win.AddEligibleScene(default_win.scene_id);
        ui_config_.windows.push_back(default_win);
    }
    for (auto& win : ui_config_.windows) {
        ui_config_.NormalizeWindowEligibleScenes(win);
    }
    active_scene_id_ = ui_config_.windows.front().scene_id;
    ResetUndoHistory();
}

void UIEditorWindow::SetCallbacks(Callbacks callbacks) {
    callbacks_ = std::move(callbacks);
}

void UIEditorWindow::SetActiveWindowIndex(int index) {
    if (ui_config_.windows.empty()) {
        active_window_index_ = 0;
        SetSelectedElementIndex(-1);
        return;
    }
    if (index < 0) {
        active_window_index_ = static_cast<int>(ui_config_.windows.size()) - 1;
    } else if (index >= static_cast<int>(ui_config_.windows.size())) {
        active_window_index_ = 0;
    } else {
        active_window_index_ = index;
    }
    const int win_scene_id = ui_config_.windows[active_window_index_].scene_id;
    if (ui_config_.FindScene(win_scene_id) != nullptr) {
        active_scene_id_ = win_scene_id;
    }
    SetSelectedElementIndex(-1);
    if (callbacks_.on_active_window_changed) {
        callbacks_.on_active_window_changed(active_window_index_);
    }
}

int UIEditorWindow::GenerateNextWindowId() const {
    int max_id = 0;
    for (const auto& w : ui_config_.windows) {
        if (w.id > max_id) max_id = w.id;
    }
    return max_id + 1;
}

int UIEditorWindow::GenerateNextSceneId() const {
    int max_id = 0;
    for (const auto& s : ui_config_.scenes) {
        if (s.id > max_id) max_id = s.id;
    }
    return max_id + 1;
}

int UIEditorWindow::GenerateNextTemplateId() const {
    int max_id = 0;
    for (const auto& t : ui_config_.templates) {
        if (t.id > max_id) max_id = t.id;
    }
    return max_id + 1;
}

std::vector<std::string> UIEditorWindow::GetAvailableElementTypes() const {
    std::vector<std::string> types;
    if (selected_template_id_ < 0) {
        for (const char* t : kTopLevelElementTypes) {
            types.push_back(t);
        }
        return types;
    }

    const auto it = std::find_if(
        ui_config_.templates.begin(),
        ui_config_.templates.end(),
        [this](const TemplateConfig& t) { return t.id == selected_template_id_; });

    if (it != ui_config_.templates.end()) {
        if (it->type == "scorecard_row") {
            for (const char* t : kScorecardRowElementTypes) types.push_back(t);
        } else if (it->type == "scorecard_header_row") {
            for (const char* t : kScorecardHeaderElementTypes) types.push_back(t);
        } else if (it->type == "player_profile") {
            for (const char* t : kPlayerProfileElementTypes) types.push_back(t);
        } else if (it->type == "player_hud") {
            for (const char* t : kPlayerHudElementTypes) types.push_back(t);
        }
    }
    return types;
}

void UIEditorWindow::ClickNewWindow() {
    if (IsEditingTemplate()) return;
    std::snprintf(new_window_title_buf_, sizeof(new_window_title_buf_), "Window %d", GenerateNextWindowId());
    new_window_enforce_aspect_ratio_ = false;
    new_window_aspect_w_ = 16.0f;
    new_window_aspect_h_ = 9.0f;
    show_new_window_modal_ = true;
    pending_open_new_window_ = true;
}

bool UIEditorWindow::ConfirmNewWindow(
    const std::string& title,
    float aspect_w,
    float aspect_h) {
    if (title.empty()) {
        editor_error_message_ = "Window title cannot be empty.";
        return false;
    }
    if ((aspect_w > 0.0f && aspect_h <= 0.0f) ||
        (aspect_h > 0.0f && aspect_w <= 0.0f) ||
        aspect_w < 0.0f || aspect_h < 0.0f) {
        editor_error_message_ = "Aspect ratio values must be positive.";
        return false;
    }
    UndoEntry pre_snapshot = CaptureUndoSnapshot();
    SceneConfig scene;
    scene.id = GenerateNextSceneId();
    scene.name = title;
    ui_config_.scenes.push_back(scene);

    WindowConfig win;
    win.id = GenerateNextWindowId();
    win.title = title;
    win.rect = {100, 100, 1280, 720};
    win.scene_id = scene.id;
    win.AddEligibleScene(scene.id);
    if (aspect_w > 0.0f && aspect_h > 0.0f) {
        win.aspect_ratio = {aspect_w, aspect_h};
        const auto enforced = WindowConfig::ComputeAspectRatioSize(
            win.rect[2], win.rect[3], win.aspect_ratio);
        win.rect[2] = enforced[0];
        win.rect[3] = enforced[1];
    }
    ui_config_.windows.push_back(win);
    SetActiveWindowIndex(static_cast<int>(ui_config_.windows.size()) - 1);
    PushUndoSnapshot(std::move(pre_snapshot));

    show_new_window_modal_ = false;
    pending_open_new_window_ = false;
    editor_error_message_.clear();
    return true;
}

void UIEditorWindow::CancelNewWindow() {
    show_new_window_modal_ = false;
    pending_open_new_window_ = false;
    editor_error_message_.clear();
}

WindowConfig* UIEditorWindow::GetActiveWindow() {
    if (active_window_index_ < 0 ||
        active_window_index_ >= static_cast<int>(ui_config_.windows.size())) {
        return nullptr;
    }
    return &ui_config_.windows[active_window_index_];
}

const WindowConfig* UIEditorWindow::GetActiveWindow() const {
    if (active_window_index_ < 0 ||
        active_window_index_ >= static_cast<int>(ui_config_.windows.size())) {
        return nullptr;
    }
    return &ui_config_.windows[active_window_index_];
}

bool UIEditorWindow::SetActiveWindowAspectRatio(
    float width_ratio,
    float height_ratio) {
    if (width_ratio <= 0.0f || height_ratio <= 0.0f) {
        return false;
    }
    WindowConfig* win = GetActiveWindow();
    if (!win) {
        return false;
    }
    UndoEntry pre_snapshot = CaptureUndoSnapshot();
    win->aspect_ratio = {width_ratio, height_ratio};
    const auto enforced = WindowConfig::ComputeAspectRatioSize(
        win->rect[2], win->rect[3], win->aspect_ratio, win->rect[2], win->rect[3]);
    win->rect[2] = enforced[0];
    win->rect[3] = enforced[1];
    PushUndoSnapshot(std::move(pre_snapshot));
    return true;
}

void UIEditorWindow::ClearActiveWindowAspectRatio() {
    WindowConfig* win = GetActiveWindow();
    if (win) {
        UndoEntry pre_snapshot = CaptureUndoSnapshot();
        win->aspect_ratio = {0.0f, 0.0f};
        PushUndoSnapshot(std::move(pre_snapshot));
    }
}

std::array<float, 2> UIEditorWindow::GetActiveWindowAspectRatio() const {
    const WindowConfig* win = GetActiveWindow();
    if (win) {
        return win->aspect_ratio;
    }
    return {0.0f, 0.0f};
}

bool UIEditorWindow::IsActiveWindowAspectRatioEnforced() const {
    const WindowConfig* win = GetActiveWindow();
    return win ? win->HasAspectRatio() : false;
}

void UIEditorWindow::UpdateWindowDimensions(
    int window_id,
    int width,
    int height) {
    for (auto& win : ui_config_.windows) {
        if (win.id == window_id) {
            win.rect[2] = std::max(100, width);
            win.rect[3] = std::max(100, height);
            break;
        }
    }
    if (!imgui_edit_active_) {
        SyncPendingUndoBaseline();
    }
}

void UIEditorWindow::ClickNextWindow() {
    if (IsEditingTemplate() || ui_config_.windows.empty()) return;
    SetActiveWindowIndex(active_window_index_ + 1);
}

void UIEditorWindow::ClickPreviousWindow() {
    if (IsEditingTemplate() || ui_config_.windows.empty()) return;
    SetActiveWindowIndex(active_window_index_ - 1);
}

void UIEditorWindow::ClickAddElement() {
    add_element_type_index_ = 0;
    add_element_target_group_index_ = -1;
    if (const ElementConfig* sel = GetSelectedElement();
        sel != nullptr && sel->type == "group") {
        add_element_target_group_index_ = selected_element_index_;
    }
    show_add_element_modal_ = true;
    pending_open_add_element_ = true;
}

bool UIEditorWindow::ConfirmAddElement(
    const std::string& type_name,
    int target_group_flat_index) {
    if (type_name.empty()) return false;

    UndoEntry pre_snapshot = CaptureUndoSnapshot();
    ElementConfig el;
    el.type = type_name;
    if (type_name == "player_hud_downtime_bar") {
        el.rect = {0.30f, 0.14f, 0.40f, 0.03f};
        el.render_mode = "bar_image";
    } else if (type_name == "player_hud_player_events") {
        el.rect = {0.05f, 0.25f, 0.40f, 0.25f};
    } else if (type_name == "player_hud" || type_name == "player_hud_border") {
        el.rect = {0.0f, 0.0f, 1.0f, 1.0f};
    } else if (type_name == "group") {
        el.rect = {0.05f, 0.05f, 0.40f, 0.30f};
    } else {
        el.rect = {0.05f, 0.05f, 0.40f, 0.10f};
    }

    auto& active_elements = GetActiveElements();
    bool has_container = false;
    if (selected_template_id_ < 0) {
        has_container = (GetActiveScene() != nullptr);
    } else {
        has_container = (GetActiveTemplate() != nullptr);
    }
    if (has_container) {
        const ElementConfig* added_ptr = nullptr;
        auto flat = FlattenElements(active_elements);
        if (target_group_flat_index >= 0 &&
            target_group_flat_index < static_cast<int>(flat.size()) &&
            flat[target_group_flat_index].element->type == "group") {
            auto& target_children =
                flat[target_group_flat_index].element->elements;
            target_children.push_back(el);
            added_ptr = &target_children.back();
        } else {
            active_elements.push_back(el);
            added_ptr = &active_elements.back();
        }
        const auto new_flat = FlattenElements(active_elements);
        int new_idx = -1;
        for (int i = 0; i < static_cast<int>(new_flat.size()); ++i) {
            if (new_flat[i].element == added_ptr) {
                new_idx = i;
                break;
            }
        }
        SetSelectedElementIndex(new_idx);
    }
    PushUndoSnapshot(std::move(pre_snapshot));

    show_add_element_modal_ = false;
    pending_open_add_element_ = false;
    editor_error_message_.clear();
    return true;
}

void UIEditorWindow::CancelAddElement() {
    show_add_element_modal_ = false;
    pending_open_add_element_ = false;
    editor_error_message_.clear();
}

void UIEditorWindow::ClickNewTemplate() {
    if (IsEditingTemplate()) return;
    std::snprintf(new_template_name_buf_, sizeof(new_template_name_buf_), "Template %d", GenerateNextTemplateId());
    new_template_type_index_ = 0;
    show_new_template_modal_ = true;
    pending_open_new_template_ = true;
}

bool UIEditorWindow::ConfirmNewTemplate(const std::string& name, const std::string& type) {
    if (name.empty()) {
        editor_error_message_ = "Template name cannot be empty.";
        return false;
    }
    UndoEntry pre_snapshot = CaptureUndoSnapshot();
    TemplateConfig tmpl;
    tmpl.id = GenerateNextTemplateId();
    tmpl.name = name;
    tmpl.type = type;
    if (type == "player_profile") {
        tmpl.aspect_ratio = {1.0f, 1.0f};
    } else if (type == "player_hud") {
        tmpl.aspect_ratio = {16.0f, 9.0f};
    } else {
        tmpl.aspect_ratio = {8.0f, 1.0f};
    }
    ui_config_.templates.push_back(tmpl);

    SelectTemplateForEditing(tmpl.id);
    PushUndoSnapshot(std::move(pre_snapshot));

    show_new_template_modal_ = false;
    pending_open_new_template_ = false;
    editor_error_message_.clear();
    return true;
}

void UIEditorWindow::CancelNewTemplate() {
    show_new_template_modal_ = false;
    pending_open_new_template_ = false;
    editor_error_message_.clear();
}

void UIEditorWindow::ClickNewScene() {
    if (IsEditingTemplate()) return;
    std::snprintf(
        new_scene_name_buf_,
        sizeof(new_scene_name_buf_),
        "Scene %d",
        GenerateNextSceneId());
    show_new_scene_modal_ = true;
    pending_open_new_scene_ = true;
}

bool UIEditorWindow::ConfirmNewScene(const std::string& name) {
    if (name.empty()) {
        editor_error_message_ = "Scene name cannot be empty.";
        return false;
    }
    UndoEntry pre_snapshot = CaptureUndoSnapshot();
    SceneConfig scene;
    scene.id = GenerateNextSceneId();
    scene.name = name;
    ui_config_.scenes.push_back(scene);
    SetActiveSceneId(scene.id);
    PushUndoSnapshot(std::move(pre_snapshot));

    show_new_scene_modal_ = false;
    pending_open_new_scene_ = false;
    editor_error_message_.clear();
    return true;
}

void UIEditorWindow::CancelNewScene() {
    show_new_scene_modal_ = false;
    pending_open_new_scene_ = false;
    editor_error_message_.clear();
}

void UIEditorWindow::SetActiveSceneId(int scene_id) {
    if (ui_config_.FindScene(scene_id) == nullptr) {
        return;
    }
    active_scene_id_ = scene_id;
    SetSelectedElementIndex(-1);
    if (callbacks_.on_active_scene_changed) {
        callbacks_.on_active_scene_changed(active_scene_id_);
    }
}

SceneConfig* UIEditorWindow::GetActiveScene() {
    if (SceneConfig* scene = ui_config_.FindScene(active_scene_id_)) {
        return scene;
    }
    if (WindowConfig* win = GetActiveWindow()) {
        if (SceneConfig* scene = ui_config_.FindScene(win->scene_id)) {
            return scene;
        }
    }
    return ui_config_.scenes.empty() ? nullptr : &ui_config_.scenes.front();
}

const SceneConfig* UIEditorWindow::GetActiveScene() const {
    if (const SceneConfig* scene = ui_config_.FindScene(active_scene_id_)) {
        return scene;
    }
    if (const WindowConfig* win = GetActiveWindow()) {
        if (const SceneConfig* scene = ui_config_.FindScene(win->scene_id)) {
            return scene;
        }
    }
    return ui_config_.scenes.empty() ? nullptr : &ui_config_.scenes.front();
}

bool UIEditorWindow::SetActiveWindowScene(int scene_id) {
    WindowConfig* win = GetActiveWindow();
    if (!win || ui_config_.FindScene(scene_id) == nullptr) {
        return false;
    }
    UndoEntry pre_snapshot = CaptureUndoSnapshot();
    win->scene_id = scene_id;
    win->AddEligibleScene(scene_id);
    SetActiveSceneId(scene_id);
    PushUndoSnapshot(std::move(pre_snapshot));
    return true;
}

bool UIEditorWindow::SetActiveWindowSpoutSupport(SpoutSupport support) {
    WindowConfig* win = GetActiveWindow();
    if (!win) {
        return false;
    }
    if (win->spout_support != support) {
        UndoEntry pre_snapshot = CaptureUndoSnapshot();
        win->spout_support = support;
        if (support == SpoutSupport::kNone) {
            win->spout_enabled = false;
        }
        PushUndoSnapshot(std::move(pre_snapshot));
    }
    return true;
}

bool UIEditorWindow::SetActiveWindowSpoutSourceName(const std::string& name) {
    WindowConfig* win = GetActiveWindow();
    if (!win) {
        return false;
    }
    if (win->spout_source_name != name) {
        UndoEntry pre_snapshot = CaptureUndoSnapshot();
        win->spout_source_name = name;
        PushUndoSnapshot(std::move(pre_snapshot));
    }
    return true;
}

bool UIEditorWindow::IsSceneEligibleForActiveWindow(int scene_id) const {
    const WindowConfig* win = GetActiveWindow();
    return win != nullptr && win->IsSceneEligible(scene_id);
}

bool UIEditorWindow::SetSceneEligibleForActiveWindow(
    int scene_id, bool eligible) {
    WindowConfig* win = GetActiveWindow();
    if (!win || ui_config_.FindScene(scene_id) == nullptr) {
        return false;
    }
    if (eligible) {
        if (win->IsSceneEligible(scene_id)) {
            return true;
        }
        UndoEntry pre_snapshot = CaptureUndoSnapshot();
        win->AddEligibleScene(scene_id);
        PushUndoSnapshot(std::move(pre_snapshot));
        return true;
    }

    if (!win->IsSceneEligible(scene_id)) {
        return true;
    }
    if (win->eligible_scene_ids.size() <= 1) {
        return false;
    }
    UndoEntry pre_snapshot = CaptureUndoSnapshot();
    win->RemoveEligibleScene(scene_id);
    if (win->scene_id == scene_id && !win->eligible_scene_ids.empty()) {
        win->scene_id = win->eligible_scene_ids.front();
    }
    PushUndoSnapshot(std::move(pre_snapshot));
    return true;
}

void UIEditorWindow::SelectTemplateForEditing(int template_id) {
    selected_template_id_ = template_id;
    SetSelectedElementIndex(-1);
    if (callbacks_.on_active_template_changed) {
        callbacks_.on_active_template_changed(selected_template_id_);
    }
}

TemplateConfig* UIEditorWindow::GetActiveTemplate() {
    if (selected_template_id_ < 0) {
        return nullptr;
    }
    auto it = std::find_if(
        ui_config_.templates.begin(),
        ui_config_.templates.end(),
        [this](const TemplateConfig& t) {
            return t.id == selected_template_id_;
        });
    return (it != ui_config_.templates.end()) ? &(*it) : nullptr;
}

const TemplateConfig* UIEditorWindow::GetActiveTemplate() const {
    if (selected_template_id_ < 0) {
        return nullptr;
    }
    auto it = std::find_if(
        ui_config_.templates.begin(),
        ui_config_.templates.end(),
        [this](const TemplateConfig& t) {
            return t.id == selected_template_id_;
        });
    return (it != ui_config_.templates.end()) ? &(*it) : nullptr;
}

bool UIEditorWindow::SetActiveTemplateAspectRatio(
    float width_ratio,
    float height_ratio) {
    if (width_ratio <= 0.0f || height_ratio <= 0.0f) {
        return false;
    }
    auto* tmpl = GetActiveTemplate();
    if (!tmpl) {
        return false;
    }
    UndoEntry pre_snapshot = CaptureUndoSnapshot();
    tmpl->aspect_ratio = {width_ratio, height_ratio};
    PushUndoSnapshot(std::move(pre_snapshot));
    return true;
}

std::array<float, 2> UIEditorWindow::GetActiveTemplateAspectRatio() const {
    const auto* tmpl = GetActiveTemplate();
    if (tmpl) {
        return tmpl->aspect_ratio;
    }
    return {0.0f, 0.0f};
}

void UIEditorWindow::DoneWithTemplate() {
    selected_template_id_ = -1;
    SetSelectedElementIndex(-1);
    if (callbacks_.on_active_template_changed) {
        callbacks_.on_active_template_changed(-1);
    }
}

bool UIEditorWindow::SaveAndExit() {
    if (IsEditingTemplate()) {
        DoneWithTemplate();
    }

    if (!ui_config_file_.empty()) {
        ConfigSerializer::SaveUIConfig(ui_config_file_, ui_config_);
    }

    ResetUndoHistory();

    if (callbacks_.on_save_and_back) {
        callbacks_.on_save_and_back();
    }
    return true;
}

UIEditorWindow::UndoEntry UIEditorWindow::CaptureUndoSnapshot() const {
    UndoEntry entry;
    entry.ui_config = ui_config_;
    entry.active_window_index = active_window_index_;
    entry.active_scene_id = active_scene_id_;
    entry.selected_template_id = selected_template_id_;
    entry.selected_element_index = selected_element_index_;
    entry.selected_element_indices = selected_element_indices_;
    return entry;
}

void UIEditorWindow::SyncPendingUndoBaseline() {
    pending_imgui_snapshot_ = CaptureUndoSnapshot();
    imgui_edit_active_ = false;
}

void UIEditorWindow::PushUndoSnapshot(UndoEntry entry) {
    if (entry.ui_config == ui_config_) {
        SyncPendingUndoBaseline();
        return;
    }
    if (undo_stack_.size() >= kMaxUndoHistory) {
        undo_stack_.erase(undo_stack_.begin());
    }
    undo_stack_.push_back(std::move(entry));
    SyncPendingUndoBaseline();
}

void UIEditorWindow::ResetUndoHistory() {
    undo_stack_.clear();
    interaction_edit_active_ = false;
    SyncPendingUndoBaseline();
}

bool UIEditorWindow::Undo() {
    if (undo_stack_.empty()) {
        return false;
    }

    const int prev_window_index = active_window_index_;
    const int prev_scene_id = active_scene_id_;
    const int prev_template_id = selected_template_id_;

    UndoEntry entry = std::move(undo_stack_.back());
    undo_stack_.pop_back();

    ui_config_ = std::move(entry.ui_config);
    active_window_index_ = entry.active_window_index;
    if (ui_config_.windows.empty()) {
        active_window_index_ = 0;
    } else if (active_window_index_ < 0 ||
               active_window_index_ >= static_cast<int>(ui_config_.windows.size())) {
        active_window_index_ = 0;
    }

    active_scene_id_ = entry.active_scene_id;
    if (ui_config_.FindScene(active_scene_id_) == nullptr) {
        if (const WindowConfig* win = GetActiveWindow();
            win && ui_config_.FindScene(win->scene_id) != nullptr) {
            active_scene_id_ = win->scene_id;
        } else if (!ui_config_.scenes.empty()) {
            active_scene_id_ = ui_config_.scenes.front().id;
        } else {
            active_scene_id_ = -1;
        }
    }

    selected_template_id_ = entry.selected_template_id;
    if (selected_template_id_ >= 0 && GetActiveTemplate() == nullptr) {
        selected_template_id_ = -1;
    }

    if (!entry.selected_element_indices.empty()) {
        SetSelectedElementIndices(
            entry.selected_element_indices, entry.selected_element_index);
    } else {
        SetSelectedElementIndex(entry.selected_element_index);
    }

    interaction_edit_active_ = false;
    SyncPendingUndoBaseline();

    if (active_window_index_ != prev_window_index &&
        callbacks_.on_active_window_changed) {
        callbacks_.on_active_window_changed(active_window_index_);
    }
    if (active_scene_id_ != prev_scene_id &&
        callbacks_.on_active_scene_changed) {
        callbacks_.on_active_scene_changed(active_scene_id_);
    }
    if (selected_template_id_ != prev_template_id &&
        callbacks_.on_active_template_changed) {
        callbacks_.on_active_template_changed(selected_template_id_);
    }
    return true;
}

bool UIEditorWindow::HandleSdlEvent(
    const SDL_Event& event,
    bool want_text_input) {
    if (event.type != SDL_KEYDOWN || event.key.repeat != 0) {
        return false;
    }
    if (want_text_input || IsAnyModalOpen()) {
        return false;
    }
    const SDL_Keysym& ks = event.key.keysym;
    const bool ctrl_held = (ks.mod & KMOD_CTRL) != 0;
    const bool alt_or_shift_held =
        (ks.mod & (KMOD_ALT | KMOD_SHIFT)) != 0;
    if (ctrl_held && !alt_or_shift_held && ks.sym == SDLK_z) {
        return Undo();
    }
    return false;
}

void UIEditorWindow::BeginInteractionEdit() {
    interaction_snapshot_ = CaptureUndoSnapshot();
    interaction_edit_active_ = true;
}

void UIEditorWindow::EndInteractionEdit() {
    if (!interaction_edit_active_) {
        return;
    }
    interaction_edit_active_ = false;
    if (interaction_snapshot_.ui_config != ui_config_) {
        PushUndoSnapshot(std::move(interaction_snapshot_));
    }
}

bool UIEditorWindow::ClickSaveAndExit() {
    return SaveAndExit();
}

bool UIEditorWindow::ClickSaveAndBack() {
    if (IsEditingTemplate()) {
        DoneWithTemplate();
        return true;
    }
    return SaveAndExit();
}

void UIEditorWindow::RenderImGui() {
    if (!imgui_edit_active_) {
        pending_imgui_snapshot_.active_window_index = active_window_index_;
        pending_imgui_snapshot_.active_scene_id = active_scene_id_;
        pending_imgui_snapshot_.selected_template_id = selected_template_id_;
        pending_imgui_snapshot_.selected_element_index = selected_element_index_;
        pending_imgui_snapshot_.selected_element_indices =
            selected_element_indices_;
    }

    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->WorkPos);
    ImGui::SetNextWindowSize(viewport->WorkSize);

    constexpr ImGuiWindowFlags kWindowFlags =
        ImGuiWindowFlags_NoTitleBar |
        ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoCollapse |
        ImGuiWindowFlags_NoSavedSettings;

    if (ImGui::Begin("UI Editor Control", nullptr, kWindowFlags)) {
        RenderTopControls();
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
        RenderGlobalProperties();
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
        RenderScenesListBox();
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
        RenderTemplatesListBox();
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
        RenderActiveDetails();
        RenderModals();
    }
    ImGui::End();
    {
        ElementConfig* primary = GetSelectedElement();
        const std::string before_text = primary ? primary->text : std::string();
        property_inspector_.RenderTemplateArgumentsWindow(primary);
        if (primary && primary->text != before_text) {
            for (ElementConfig* el : GetSelectedElements()) {
                if (el && el != primary) {
                    el->text = primary->text;
                }
            }
        }
    }

    if (ImGui::IsAnyItemActive()) {
        imgui_edit_active_ = true;
    } else if (ui_config_ != pending_imgui_snapshot_.ui_config) {
        PushUndoSnapshot(std::move(pending_imgui_snapshot_));
    } else {
        imgui_edit_active_ = false;
        pending_imgui_snapshot_ = CaptureUndoSnapshot();
    }
}

void UIEditorWindow::RenderGlobalProperties() {
    if (ImGui::CollapsingHeader(
            "Global Properties", ImGuiTreeNodeFlags_DefaultOpen)) {
        char font_buf[128]{};
        std::snprintf(
            font_buf, sizeof(font_buf), "%s",
            ui_config_.default_font.c_str());

        if (FontDialog::IsSupported()) {
            const float btn_w = 75.0f;
            const float spacing = ImGui::GetStyle().ItemSpacing.x;
            ImGui::SetNextItemWidth(
                ImGui::GetContentRegionAvail().x - btn_w - spacing - 85.0f);
        }
        if (ImGui::InputText(
                "##global_default_font", font_buf, sizeof(font_buf))) {
            ui_config_.default_font = font_buf;
        }

        if (FontDialog::IsSupported()) {
            ImGui::SameLine();
            if (ImGui::Button(
                    "Select...##global_font_btn", ImVec2(75.0f, 0.0f))) {
                std::string current = ui_config_.default_font;
                if (current == "default") current = "";
                std::string picked = FontDialog::ShowFontDialog(current);
                if (!picked.empty()) {
                    ui_config_.default_font = picked;
                }
            }
        }
        ImGui::SameLine();
        ImGui::TextUnformatted("Default Font");

        ImGui::SliderFloat(
            "Text Border Alpha##global_text_border_alpha",
            &ui_config_.text_border_alpha,
            0.0f,
            1.0f,
            "%.2f");

        bool border_size_auto = (ui_config_.text_border_size < 0.0f);
        if (ImGui::Checkbox(
                "Auto Text Border Size##global_text_border_auto",
                &border_size_auto)) {
            ui_config_.text_border_size = border_size_auto ? -1.0f : 1.5f;
        }
        if (!border_size_auto) {
            ImGui::SameLine();
            ImGui::SetNextItemWidth(120.0f);
            ImGui::DragFloat(
                "##global_text_border_size",
                &ui_config_.text_border_size,
                0.1f,
                0.0f,
                10.0f,
                "%.1f px");
            if (ui_config_.text_border_size < 0.0f) {
                ui_config_.text_border_size = 0.0f;
            }
        }
    }
}

void UIEditorWindow::RenderTopControls() {
    const bool template_mode = IsEditingTemplate();
    const float button_width = (ImGui::GetContentRegionAvail().x - 20.0f) / 3.0f;
    const ImVec2 btn_size(button_width, 32.0f);

    if (template_mode) {
        ImGui::BeginDisabled();
    }
    if (ImGui::Button("New window", btn_size)) {
        ClickNewWindow();
    }
    ImGui::SameLine();
    if (ImGui::Button("Previous", btn_size)) {
        ClickPreviousWindow();
    }
    ImGui::SameLine();
    if (ImGui::Button("Next", btn_size)) {
        ClickNextWindow();
    }
    if (template_mode) {
        ImGui::EndDisabled();
    }

    ImGui::Spacing();

    if (template_mode) {
        ImGui::BeginDisabled();
    }
    if (ImGui::Button("New scene", btn_size)) {
        ClickNewScene();
    }
    if (template_mode) {
        ImGui::EndDisabled();
    }
    ImGui::Spacing();

    if (ImGui::Button("Add element", btn_size)) {
        ClickAddElement();
    }
    ImGui::SameLine();

    if (template_mode) {
        ImGui::BeginDisabled();
    }
    if (ImGui::Button("New template", btn_size)) {
        ClickNewTemplate();
    }
    if (template_mode) {
        ImGui::EndDisabled();
    }
    ImGui::SameLine();

    const char* save_btn_text =
        template_mode ? "Done with template" : "Save & Exit";
    if (ImGui::Button(save_btn_text, btn_size)) {
        ClickSaveAndBack();
    }
}

void UIEditorWindow::RenderScenesListBox() {
    ImGui::TextUnformatted("Scenes:");
    ImGui::SameLine();
    if (IsEditingTemplate()) {
        ImGui::TextDisabled("(Exit template mode to switch scene)");
    } else {
        ImGui::TextDisabled("(Check eligible for window; click to edit)");
    }

    if (IsEditingTemplate()) {
        ImGui::BeginDisabled();
    }
    const WindowConfig* active_win = GetActiveWindow();
    if (ImGui::BeginListBox("##scenes_list", ImVec2(-FLT_MIN, 80.0f))) {
        for (const auto& scene : ui_config_.scenes) {
            ImGui::PushID(scene.id);
            if (active_win != nullptr) {
                bool eligible = active_win->IsSceneEligible(scene.id);
                const bool is_sole_eligible =
                    eligible && active_win->eligible_scene_ids.size() <= 1;
                if (is_sole_eligible) {
                    ImGui::BeginDisabled();
                }
                if (ImGui::Checkbox("##eligible", &eligible)) {
                    SetSceneEligibleForActiveWindow(scene.id, eligible);
                }
                if (is_sole_eligible) {
                    ImGui::EndDisabled();
                    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
                        ImGui::SetTooltip(
                            "A window must have at least one eligible scene.");
                    }
                } else if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip(
                        "Allow this scene on the active window");
                }
                ImGui::SameLine();
            }

            const bool is_selected =
                (!IsEditingTemplate() && GetActiveSceneId() == scene.id);
            char label[256];
            std::snprintf(
                label,
                sizeof(label),
                "#%d: %s [%zu elements]",
                scene.id,
                scene.name.c_str(),
                scene.elements.size());
            if (ImGui::Selectable(label, is_selected)) {
                SetActiveSceneId(scene.id);
            }
            ImGui::PopID();
        }
        ImGui::EndListBox();
    }
    if (IsEditingTemplate()) {
        ImGui::EndDisabled();
    }
}

void UIEditorWindow::RenderTemplatesListBox() {
    ImGui::TextUnformatted("Templates:");
    ImGui::SameLine();
    if (IsEditingTemplate()) {
        ImGui::TextColored(ImVec4(0.3f, 0.8f, 1.0f, 1.0f), "[Editing Template Mode]");
    } else {
        ImGui::TextDisabled("(Click template to edit its layout)");
    }

    if (ImGui::BeginListBox("##templates_list", ImVec2(-FLT_MIN, 90.0f))) {
        for (const auto& tmpl : ui_config_.templates) {
            const bool is_selected = (selected_template_id_ == tmpl.id);
            char label[256];
            std::snprintf(label, sizeof(label), "#%d: %s (%s) [%zu elements]",
                          tmpl.id, tmpl.name.c_str(), tmpl.type.c_str(), tmpl.elements.size());
            if (ImGui::Selectable(label, is_selected)) {
                SelectTemplateForEditing(tmpl.id);
            }
        }
        ImGui::EndListBox();
    }
}

void UIEditorWindow::RenderActiveDetails() {
    if (IsEditingTemplate()) {
        auto it = std::find_if(
            ui_config_.templates.begin(),
            ui_config_.templates.end(),
            [this](const TemplateConfig& t) { return t.id == selected_template_id_; });
        if (it != ui_config_.templates.end()) {
            ImGui::Text(
                "Active Template: #%d - %s", it->id, it->name.c_str());
            ImGui::Text(
                "Type: %s | Elements: %zu",
                it->type.c_str(), it->elements.size());
            ImGui::Spacing();
            ImGui::TextUnformatted("Template Aspect Ratio:");
            struct AspectPreset {
                const char* label;
                float w;
                float h;
            };
            static constexpr AspectPreset kPresets[] = {
                {"16:9", 16.0f, 9.0f},
                {"4:3", 4.0f, 3.0f},
                {"16:10", 16.0f, 10.0f},
                {"21:9", 21.0f, 9.0f},
                {"1:1", 1.0f, 1.0f},
                {"9:16", 9.0f, 16.0f},
            };
            static constexpr const char* kPresetLabels[] = {
                "16:9", "4:3", "16:10", "21:9", "1:1", "9:16", "Custom"
            };
            constexpr int kNumPresets = 6;

            int current_preset = kNumPresets;
            for (int p = 0; p < kNumPresets; ++p) {
                if (std::abs(it->aspect_ratio[0] - kPresets[p].w) < 0.001f &&
                    std::abs(it->aspect_ratio[1] - kPresets[p].h) < 0.001f) {
                    current_preset = p;
                    break;
                }
            }

            ImGui::SameLine();
            ImGui::SetNextItemWidth(90.0f);
            if (ImGui::Combo(
                    "##tmpl_ar_preset",
                    &current_preset,
                    kPresetLabels,
                    kNumPresets + 1)) {
                if (current_preset >= 0 && current_preset < kNumPresets) {
                    SetActiveTemplateAspectRatio(
                        kPresets[current_preset].w,
                        kPresets[current_preset].h);
                }
            }

            float ar_w = it->aspect_ratio[0];
            float ar_h = it->aspect_ratio[1];
            bool ar_changed = false;
            ImGui::SetNextItemWidth(80.0f);
            ar_changed |= ImGui::DragFloat(
                "##tmpl_ar_w", &ar_w, 0.1f, 0.1f, 10000.0f, "%.2f");
            ImGui::SameLine();
            ImGui::TextUnformatted(":");
            ImGui::SameLine();
            ImGui::SetNextItemWidth(80.0f);
            ar_changed |= ImGui::DragFloat(
                "##tmpl_ar_h", &ar_h, 0.1f, 0.1f, 10000.0f, "%.2f");
            ImGui::SameLine();
            ImGui::Text("(%.2f:1)", it->GetAspectRatioValue());
            if (ar_changed) {
                SetActiveTemplateAspectRatio(
                    std::max(0.1f, ar_w), std::max(0.1f, ar_h));
            }
            ImGui::Spacing();
            property_inspector_.RenderTemplateBoxControls(*it);
            if (it->type == "player_profile" || it->type == "scorecard_row") {
                ImGui::Spacing();
                ImGui::TextUnformatted(
                    "Player Effects (Template-wide):");
                if (it->type == "player_profile") {
                    ImGui::SliderFloat(
                        "Dim While Down##tmpl_dim",
                        &it->dim_while_down,
                        0.0f,
                        1.0f,
                        "%.2f");
                }
                ImGui::TextUnformatted("Shake on Down:");
                ImGui::SetNextItemWidth(120.0f);
                ImGui::DragFloat(
                    "Strength##tmpl_shake_str",
                    &it->shake_on_down.strength,
                    0.5f,
                    0.0f,
                    100.0f,
                    "%.1f px");
                ImGui::SameLine();
                ImGui::SetNextItemWidth(120.0f);
                ImGui::DragFloat(
                    "Duration##tmpl_shake_dur",
                    &it->shake_on_down.duration,
                    0.05f,
                    0.0f,
                    10.0f,
                    "%.2f s");
            }
        }
    } else {
        if (WindowConfig* win = GetActiveWindow()) {
            RenderActiveWindowProperties(*win);
        } else {
            ImGui::TextUnformatted("No windows configured.");
        }
    }

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    RenderElementsListBox();

    if (selected_element_index_ >= 0) {
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
        RenderSelectedElementInspector();
    }
}

void UIEditorWindow::RenderActiveWindowProperties(WindowConfig& win) {
    ImGui::Text(
        "Active Window (%d/%zu): #%d - %s",
        active_window_index_ + 1,
        ui_config_.windows.size(),
        win.id,
        win.title.c_str());
    const SceneConfig* win_scene = ui_config_.FindScene(win.scene_id);
    const char* win_scene_name =
        win_scene ? win_scene->name.c_str() : "(None)";
    ImGui::Text(
        "Resolution: %dx%d (at %d,%d)",
        win.rect[2],
        win.rect[3],
        win.rect[0],
        win.rect[1]);

    ImGui::SetNextItemWidth(220.0f);
    if (ImGui::BeginCombo("Window Scene##win_scene", win_scene_name)) {
        for (const auto& scene : ui_config_.scenes) {
            const bool selected = (win.scene_id == scene.id);
            char item_label[256];
            std::snprintf(
                item_label,
                sizeof(item_label),
                "#%d: %s",
                scene.id,
                scene.name.c_str());
            if (ImGui::Selectable(item_label, selected)) {
                SetActiveWindowScene(scene.id);
            }
            if (selected) {
                ImGui::SetItemDefaultFocus();
            }
        }
        ImGui::EndCombo();
    }

    if (SceneConfig* active_scene = GetActiveScene()) {
        ImGui::Spacing();
        ImGui::Text(
            "Editing Scene #%d | Elements: %zu",
            active_scene->id,
            active_scene->elements.size());
        char scene_name_buf[256]{};
        std::snprintf(
            scene_name_buf,
            sizeof(scene_name_buf),
            "%s",
            active_scene->name.c_str());
        ImGui::SetNextItemWidth(220.0f);
        if (ImGui::InputText(
                "Scene Name##active_scene_name",
                scene_name_buf,
                sizeof(scene_name_buf))) {
            active_scene->name = scene_name_buf;
        }
    }

    ImGui::Spacing();
    static constexpr const char* kSpoutSupportLabels[] = {
        "None", "Opaque", "Transparent"
    };
    int spout_idx = static_cast<int>(win.spout_support);
    if (spout_idx < 0 || spout_idx > 2) {
        spout_idx = 0;
    }
    ImGui::SetNextItemWidth(160.0f);
    if (ImGui::Combo(
            "Spout Support##win_spout_support",
            &spout_idx,
            kSpoutSupportLabels,
            3)) {
        SetActiveWindowSpoutSupport(static_cast<SpoutSupport>(spout_idx));
    }

    char spout_name_buf[256]{};
    std::snprintf(
        spout_name_buf,
        sizeof(spout_name_buf),
        "%s",
        win.spout_source_name.c_str());
    ImGui::SetNextItemWidth(220.0f);
    if (ImGui::InputText(
            "Spout Source Name##win_spout_source_name",
            spout_name_buf,
            sizeof(spout_name_buf))) {
        win.spout_source_name = spout_name_buf;
    }

    ImGui::Spacing();
    bool enforce_ar = win.HasAspectRatio();
    if (ImGui::Checkbox("Enforce Aspect Ratio##win_ar_en", &enforce_ar)) {
        if (enforce_ar) {
            SetActiveWindowAspectRatio(16.0f, 9.0f);
        } else {
            ClearActiveWindowAspectRatio();
        }
    }

    if (!win.HasAspectRatio()) {
        return;
    }

    struct AspectPreset {
        const char* label;
        float w;
        float h;
    };
    static constexpr AspectPreset kPresets[] = {
        {"16:9", 16.0f, 9.0f},
        {"4:3", 4.0f, 3.0f},
        {"16:10", 16.0f, 10.0f},
        {"21:9", 21.0f, 9.0f},
        {"1:1", 1.0f, 1.0f},
        {"9:16", 9.0f, 16.0f},
    };
    static constexpr const char* kPresetLabels[] = {
        "16:9", "4:3", "16:10", "21:9", "1:1", "9:16", "Custom"
    };
    constexpr int kNumPresets = 6;

    int current_preset = kNumPresets;
    for (int p = 0; p < kNumPresets; ++p) {
        if (std::abs(win.aspect_ratio[0] - kPresets[p].w) < 0.001f &&
            std::abs(win.aspect_ratio[1] - kPresets[p].h) < 0.001f) {
            current_preset = p;
            break;
        }
    }

    ImGui::SameLine();
    ImGui::SetNextItemWidth(90.0f);
    if (ImGui::Combo(
            "##win_ar_preset", &current_preset, kPresetLabels, kNumPresets + 1)) {
        if (current_preset >= 0 && current_preset < kNumPresets) {
            SetActiveWindowAspectRatio(
                kPresets[current_preset].w, kPresets[current_preset].h);
        }
    }

    float ar_w = win.aspect_ratio[0];
    float ar_h = win.aspect_ratio[1];
    bool changed = false;
    ImGui::SetNextItemWidth(80.0f);
    changed |= ImGui::DragFloat(
        "##win_ar_w", &ar_w, 0.1f, 0.1f, 100.0f, "%.2f");
    ImGui::SameLine();
    ImGui::TextUnformatted(":");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(80.0f);
    changed |= ImGui::DragFloat(
        "##win_ar_h", &ar_h, 0.1f, 0.1f, 100.0f, "%.2f");
    ImGui::SameLine();
    ImGui::Text("Aspect Ratio (%.2f:1)", win.GetAspectRatioValue());
    if (changed) {
        SetActiveWindowAspectRatio(
            std::max(0.1f, ar_w), std::max(0.1f, ar_h));
    }
}

void UIEditorWindow::RenderModals() {
    if (pending_open_new_window_) {
        ImGui::OpenPopup("New Window");
        pending_open_new_window_ = false;
    }
    if (ImGui::BeginPopupModal("New Window", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted("Window Title:");
        ImGui::SetNextItemWidth(300.0f);
        ImGui::InputText("##win_title", new_window_title_buf_, sizeof(new_window_title_buf_));

        ImGui::Spacing();
        ImGui::Checkbox(
            "Enforce Aspect Ratio##new_win_ar_en",
            &new_window_enforce_aspect_ratio_);
        if (new_window_enforce_aspect_ratio_) {
            ImGui::SetNextItemWidth(80.0f);
            ImGui::DragFloat(
                "##new_win_ar_w", &new_window_aspect_w_, 0.1f, 0.1f, 100.0f, "%.2f");
            if (new_window_aspect_w_ < 0.1f) new_window_aspect_w_ = 0.1f;
            ImGui::SameLine();
            ImGui::TextUnformatted(":");
            ImGui::SameLine();
            ImGui::SetNextItemWidth(80.0f);
            ImGui::DragFloat(
                "##new_win_ar_h", &new_window_aspect_h_, 0.1f, 0.1f, 100.0f, "%.2f");
            if (new_window_aspect_h_ < 0.1f) new_window_aspect_h_ = 0.1f;
        }

        if (!editor_error_message_.empty()) {
            ImGui::Spacing();
            ImGui::TextColored(ImVec4(0.95f, 0.30f, 0.25f, 1.0f), "%s", editor_error_message_.c_str());
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        if (ImGui::Button("Create", ImVec2(120.0f, 0.0f))) {
            const float ar_w =
                new_window_enforce_aspect_ratio_ ? new_window_aspect_w_ : 0.0f;
            const float ar_h =
                new_window_enforce_aspect_ratio_ ? new_window_aspect_h_ : 0.0f;
            if (ConfirmNewWindow(new_window_title_buf_, ar_w, ar_h)) {
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(120.0f, 0.0f))) {
            CancelNewWindow();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    if (pending_open_new_scene_) {
        ImGui::OpenPopup("New Scene");
        pending_open_new_scene_ = false;
    }
    if (ImGui::BeginPopupModal(
            "New Scene", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted("Scene Name:");
        ImGui::SetNextItemWidth(300.0f);
        ImGui::InputText(
            "##scene_name", new_scene_name_buf_, sizeof(new_scene_name_buf_));

        if (!editor_error_message_.empty()) {
            ImGui::Spacing();
            ImGui::TextColored(
                ImVec4(0.95f, 0.30f, 0.25f, 1.0f),
                "%s",
                editor_error_message_.c_str());
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        if (ImGui::Button("Create", ImVec2(120.0f, 0.0f))) {
            if (ConfirmNewScene(new_scene_name_buf_)) {
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(120.0f, 0.0f))) {
            CancelNewScene();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    if (pending_open_new_template_) {
        ImGui::OpenPopup("New Template");
        pending_open_new_template_ = false;
    }
    if (ImGui::BeginPopupModal("New Template", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted("Template Name:");
        ImGui::SetNextItemWidth(300.0f);
        ImGui::InputText("##tmpl_name", new_template_name_buf_, sizeof(new_template_name_buf_));

        ImGui::TextUnformatted("Template Type:");
        ImGui::SetNextItemWidth(300.0f);
        ImGui::Combo("##tmpl_type", &new_template_type_index_, kTemplateTypes, IM_ARRAYSIZE(kTemplateTypes));

        if (!editor_error_message_.empty()) {
            ImGui::Spacing();
            ImGui::TextColored(ImVec4(0.95f, 0.30f, 0.25f, 1.0f), "%s", editor_error_message_.c_str());
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        if (new_template_type_index_ < 0 ||
            new_template_type_index_ >= static_cast<int>(IM_ARRAYSIZE(kTemplateTypes))) {
            new_template_type_index_ = 0;
        }

        if (ImGui::Button("Create", ImVec2(120.0f, 0.0f))) {
            if (ConfirmNewTemplate(new_template_name_buf_, kTemplateTypes[new_template_type_index_])) {
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(120.0f, 0.0f))) {
            CancelNewTemplate();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    if (pending_open_add_element_) {
        ImGui::OpenPopup("Add Element");
        pending_open_add_element_ = false;
    }
    if (ImGui::BeginPopupModal("Add Element", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        auto avail_types = GetAvailableElementTypes();
        ImGui::TextUnformatted("Select Element Type:");
        if (avail_types.empty()) {
            ImGui::TextDisabled("No elements available for this context.");
        } else {
            std::vector<const char*> type_ptrs;
            for (const auto& t : avail_types) {
                type_ptrs.push_back(t.c_str());
            }
            if (add_element_type_index_ >= static_cast<int>(type_ptrs.size())) {
                add_element_type_index_ = 0;
            }
            ImGui::SetNextItemWidth(300.0f);
            ImGui::Combo("##el_type", &add_element_type_index_, type_ptrs.data(), static_cast<int>(type_ptrs.size()));

            const auto flat = FlattenElements(GetActiveElements());
            std::vector<int> group_flat_indices;
            std::vector<std::string> group_labels;
            group_flat_indices.push_back(-1);
            group_labels.push_back("(None - Top Level)");
            for (int i = 0; i < static_cast<int>(flat.size()); ++i) {
                if (flat[i].element->type == "group") {
                    std::string label = std::string(static_cast<size_t>(flat[i].depth * 2), ' ') +
                        "#" + std::to_string(i + 1) + ": group";
                    if (!flat[i].element->name.empty()) {
                        label += " <" + flat[i].element->name + ">";
                    }
                    group_flat_indices.push_back(i);
                    group_labels.push_back(std::move(label));
                }
            }
            if (group_flat_indices.size() > 1) {
                int selected_group_combo = 0;
                for (int gi = 0; gi < static_cast<int>(group_flat_indices.size()); ++gi) {
                    if (group_flat_indices[gi] == add_element_target_group_index_) {
                        selected_group_combo = gi;
                        break;
                    }
                }
                std::vector<const char*> group_ptrs;
                group_ptrs.reserve(group_labels.size());
                for (const auto& gl : group_labels) {
                    group_ptrs.push_back(gl.c_str());
                }
                ImGui::Spacing();
                ImGui::TextUnformatted("Parent Group:");
                ImGui::SetNextItemWidth(300.0f);
                if (ImGui::Combo("##el_parent_group", &selected_group_combo,
                                 group_ptrs.data(), static_cast<int>(group_ptrs.size()))) {
                    add_element_target_group_index_ =
                        group_flat_indices[selected_group_combo];
                }
            } else {
                add_element_target_group_index_ = -1;
            }
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        if (!avail_types.empty()) {
            if (ImGui::Button("Add", ImVec2(120.0f, 0.0f))) {
                if (ConfirmAddElement(
                        avail_types[add_element_type_index_],
                        add_element_target_group_index_)) {
                    ImGui::CloseCurrentPopup();
                }
            }
            ImGui::SameLine();
        }
        if (ImGui::Button("Cancel", ImVec2(120.0f, 0.0f))) {
            CancelAddElement();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

}  // namespace live_renderer
