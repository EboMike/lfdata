#include "live_renderer/windows/ui_editor_window.hpp"
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>
#include <imgui.h>

namespace live_renderer {

std::vector<ElementConfig>& UIEditorWindow::GetActiveElements() {
    static std::vector<ElementConfig> empty_elements;
    if (selected_template_id_ >= 0) {
        auto it = std::find_if(
            ui_config_.templates.begin(),
            ui_config_.templates.end(),
            [this](const TemplateConfig& t) { return t.id == selected_template_id_; });
        if (it != ui_config_.templates.end()) {
            return it->elements;
        }
        return empty_elements;
    }
    if (SceneConfig* scene = GetActiveScene()) {
        return scene->elements;
    }
    return empty_elements;
}

const std::vector<ElementConfig>& UIEditorWindow::GetActiveElements() const {
    static const std::vector<ElementConfig> empty_elements;
    if (selected_template_id_ >= 0) {
        auto it = std::find_if(
            ui_config_.templates.begin(),
            ui_config_.templates.end(),
            [this](const TemplateConfig& t) { return t.id == selected_template_id_; });
        if (it != ui_config_.templates.end()) {
            return it->elements;
        }
        return empty_elements;
    }
    if (const SceneConfig* scene = GetActiveScene()) {
        return scene->elements;
    }
    return empty_elements;
}

void UIEditorWindow::SetSelectedElementIndex(int index) {
    const auto& elements = GetActiveElements();
    if (index >= 0 && index < static_cast<int>(elements.size())) {
        selected_element_index_ = index;
        selected_element_indices_ = {index};
    } else {
        selected_element_index_ = -1;
        selected_element_indices_.clear();
    }
}

void UIEditorWindow::SetSelectedElementIndices(
    const std::vector<int>& indices,
    int primary_index) {
    const auto& elements = GetActiveElements();
    const int count = static_cast<int>(elements.size());
    std::vector<int> valid;
    valid.reserve(indices.size());
    for (int idx : indices) {
        if (idx >= 0 && idx < count) {
            valid.push_back(idx);
        }
    }
    std::sort(valid.begin(), valid.end());
    valid.erase(std::unique(valid.begin(), valid.end()), valid.end());
    selected_element_indices_ = std::move(valid);

    if (selected_element_indices_.empty()) {
        selected_element_index_ = -1;
        return;
    }
    if (primary_index >= 0 &&
        std::binary_search(
            selected_element_indices_.begin(),
            selected_element_indices_.end(),
            primary_index)) {
        selected_element_index_ = primary_index;
    } else {
        selected_element_index_ = selected_element_indices_.back();
    }
}

void UIEditorWindow::ToggleElementSelection(int index) {
    const auto& elements = GetActiveElements();
    if (index < 0 || index >= static_cast<int>(elements.size())) {
        return;
    }
    auto it = std::lower_bound(
        selected_element_indices_.begin(),
        selected_element_indices_.end(),
        index);
    if (it != selected_element_indices_.end() && *it == index) {
        selected_element_indices_.erase(it);
        if (selected_element_index_ == index) {
            selected_element_index_ = selected_element_indices_.empty()
                ? -1
                : selected_element_indices_.back();
        }
    } else {
        selected_element_indices_.insert(it, index);
        selected_element_index_ = index;
    }
}

bool UIEditorWindow::IsElementSelected(int index) const {
    return std::binary_search(
        selected_element_indices_.begin(),
        selected_element_indices_.end(),
        index);
}

ElementConfig* UIEditorWindow::GetSelectedElement() {
    auto& elements = GetActiveElements();
    if (selected_element_index_ >= 0 && selected_element_index_ < static_cast<int>(elements.size())) {
        return &elements[selected_element_index_];
    }
    return nullptr;
}

const ElementConfig* UIEditorWindow::GetSelectedElement() const {
    const auto& elements = GetActiveElements();
    if (selected_element_index_ >= 0 && selected_element_index_ < static_cast<int>(elements.size())) {
        return &elements[selected_element_index_];
    }
    return nullptr;
}

std::vector<ElementConfig*> UIEditorWindow::GetSelectedElements() {
    std::vector<ElementConfig*> result;
    auto& elements = GetActiveElements();
    const int count = static_cast<int>(elements.size());
    result.reserve(selected_element_indices_.size());
    for (int idx : selected_element_indices_) {
        if (idx >= 0 && idx < count) {
            result.push_back(&elements[idx]);
        }
    }
    return result;
}

std::vector<const ElementConfig*> UIEditorWindow::GetSelectedElements() const {
    std::vector<const ElementConfig*> result;
    const auto& elements = GetActiveElements();
    const int count = static_cast<int>(elements.size());
    result.reserve(selected_element_indices_.size());
    for (int idx : selected_element_indices_) {
        if (idx >= 0 && idx < count) {
            result.push_back(&elements[idx]);
        }
    }
    return result;
}

void UIEditorWindow::DeleteSelectedElement() {
    auto& elements = GetActiveElements();
    if (selected_element_indices_.empty()) {
        return;
    }
    UndoEntry pre_snapshot = CaptureUndoSnapshot();
    const int first_deleted = selected_element_indices_.front();
    for (auto it = selected_element_indices_.rbegin();
         it != selected_element_indices_.rend();
         ++it) {
        if (*it >= 0 && *it < static_cast<int>(elements.size())) {
            elements.erase(elements.begin() + *it);
        }
    }
    if (elements.empty()) {
        SetSelectedElementIndex(-1);
    } else {
        const int next_idx = std::min(
            first_deleted, static_cast<int>(elements.size()) - 1);
        SetSelectedElementIndex(next_idx);
    }
    PushUndoSnapshot(std::move(pre_snapshot));
}

void UIEditorWindow::MoveSelectedElementUp() {
    auto& elements = GetActiveElements();
    if (selected_element_indices_.empty() ||
        selected_element_indices_.front() <= 0 ||
        selected_element_indices_.back() >= static_cast<int>(elements.size())) {
        return;
    }
    UndoEntry pre_snapshot = CaptureUndoSnapshot();
    for (int& idx : selected_element_indices_) {
        std::swap(elements[idx], elements[idx - 1]);
        --idx;
    }
    if (selected_element_index_ > 0) {
        --selected_element_index_;
    }
    PushUndoSnapshot(std::move(pre_snapshot));
}

void UIEditorWindow::MoveSelectedElementDown() {
    auto& elements = GetActiveElements();
    if (selected_element_indices_.empty() ||
        selected_element_indices_.front() < 0 ||
        selected_element_indices_.back() + 1 >= static_cast<int>(elements.size())) {
        return;
    }
    UndoEntry pre_snapshot = CaptureUndoSnapshot();
    for (auto it = selected_element_indices_.rbegin();
         it != selected_element_indices_.rend();
         ++it) {
        std::swap(elements[*it], elements[*it + 1]);
        ++(*it);
    }
    if (selected_element_index_ >= 0) {
        ++selected_element_index_;
    }
    PushUndoSnapshot(std::move(pre_snapshot));
}

void UIEditorWindow::RenderElementsListBox() {
    const auto& elements = GetActiveElements();
    if (IsEditingTemplate()) {
        ImGui::TextUnformatted("Elements in Current Template:");
    } else {
        ImGui::TextUnformatted("Elements in Current Window:");
    }
    ImGui::SameLine();
    ImGui::TextDisabled("(Click to select, Ctrl+Click for multi-select)");

    if (elements.empty()) {
        ImGui::TextDisabled("No elements configured. Click 'Add element' above to add one.");
        return;
    }

    if (ImGui::BeginListBox("##elements_list", ImVec2(-FLT_MIN, 110.0f))) {
        for (int i = 0; i < static_cast<int>(elements.size()); ++i) {
            const auto& el = elements[i];
            const bool is_selected = IsElementSelected(i);
            char label[256];
            std::string extra_info;
            if (!el.name.empty()) {
                extra_info += " <" + el.name + ">";
            }
            if (!el.text.empty()) {
                extra_info += " \"" + el.text.substr(0, 18) + (el.text.size() > 18 ? "..." : "") + "\"";
            } else if (!el.image_file.empty()) {
                extra_info += " [" + el.image_file + "]";
            } else if (!el.movie_file.empty()) {
                extra_info += " [" + el.movie_file + "]";
            } else if (!el.map_definition_file.empty()) {
                extra_info += " [" + el.map_definition_file + "]";
            }
            std::snprintf(label, sizeof(label), "#%d: %s (%.2f, %.2f, %.2f, %.2f)%s",
                          i + 1, el.type.c_str(), el.rect[0], el.rect[1], el.rect[2], el.rect[3], extra_info.c_str());
            if (ImGui::Selectable(label, is_selected)) {
                if (ImGui::GetIO().KeyCtrl) {
                    ToggleElementSelection(i);
                } else {
                    SetSelectedElementIndex(i);
                }
            }
        }
        ImGui::EndListBox();
    }
}

void UIEditorWindow::RenderSelectedElementInspector() {
    auto selected = GetSelectedElements();
    auto* primary = GetSelectedElement();
    if (selected.empty() || !primary) return;

    if (!ui_config_file_.empty()) {
        std::filesystem::path p(ui_config_file_);
        property_inspector_.SetConfigDirectory(
            p.has_parent_path() ? p.parent_path().string() : ".");
    }

    property_inspector_.RenderMulti(
        selected,
        primary,
        ui_config_,
        ElementPropertyInspector::Callbacks{
            [this]() { DeleteSelectedElement(); },
            [this]() { MoveSelectedElementUp(); },
            [this]() { MoveSelectedElementDown(); }
        },
        available_feeds_,
        IsEditingTemplate() ? -1 : active_window_index_);
}

}  // namespace live_renderer

