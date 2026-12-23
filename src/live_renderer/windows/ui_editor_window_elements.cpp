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
    const auto flat = FlattenElements(GetActiveElements());
    if (index >= 0 && index < static_cast<int>(flat.size())) {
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
    const auto flat = FlattenElements(GetActiveElements());
    const int count = static_cast<int>(flat.size());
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
    const auto flat = FlattenElements(GetActiveElements());
    if (index < 0 || index >= static_cast<int>(flat.size())) {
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
    auto flat = FlattenElements(GetActiveElements());
    if (selected_element_index_ >= 0 &&
        selected_element_index_ < static_cast<int>(flat.size())) {
        return flat[selected_element_index_].element;
    }
    return nullptr;
}

const ElementConfig* UIEditorWindow::GetSelectedElement() const {
    const auto flat = FlattenElements(GetActiveElements());
    if (selected_element_index_ >= 0 &&
        selected_element_index_ < static_cast<int>(flat.size())) {
        return flat[selected_element_index_].element;
    }
    return nullptr;
}

std::vector<ElementConfig*> UIEditorWindow::GetSelectedElements() {
    std::vector<ElementConfig*> result;
    auto flat = FlattenElements(GetActiveElements());
    const int count = static_cast<int>(flat.size());
    result.reserve(selected_element_indices_.size());
    for (int idx : selected_element_indices_) {
        if (idx >= 0 && idx < count) {
            result.push_back(flat[idx].element);
        }
    }
    return result;
}

std::vector<const ElementConfig*> UIEditorWindow::GetSelectedElements() const {
    std::vector<const ElementConfig*> result;
    const auto flat = FlattenElements(GetActiveElements());
    const int count = static_cast<int>(flat.size());
    result.reserve(selected_element_indices_.size());
    for (int idx : selected_element_indices_) {
        if (idx >= 0 && idx < count) {
            result.push_back(flat[idx].element);
        }
    }
    return result;
}

void UIEditorWindow::DeleteSelectedElement() {
    auto& elements = GetActiveElements();
    auto flat = FlattenElements(elements);
    if (selected_element_indices_.empty() || flat.empty()) {
        return;
    }
    UndoEntry pre_snapshot = CaptureUndoSnapshot();
    const int first_deleted = selected_element_indices_.front();
    auto has_selected_ancestor = [&](int idx) -> bool {
        int p = flat[idx].parent_flat_index;
        while (p >= 0) {
            if (IsElementSelected(p)) {
                return true;
            }
            p = flat[p].parent_flat_index;
        }
        return false;
    };
    for (auto it = selected_element_indices_.rbegin();
         it != selected_element_indices_.rend();
         ++it) {
        const int idx = *it;
        if (idx >= 0 && idx < static_cast<int>(flat.size()) &&
            !has_selected_ancestor(idx)) {
            auto* parent_list = flat[idx].parent_list;
            const int in_parent = flat[idx].index_in_parent;
            if (parent_list && in_parent >= 0 &&
                in_parent < static_cast<int>(parent_list->size())) {
                parent_list->erase(parent_list->begin() + in_parent);
            }
        }
    }
    const auto remaining = FlattenElements(elements);
    if (remaining.empty()) {
        SetSelectedElementIndex(-1);
    } else {
        const int next_idx = std::min(
            first_deleted, static_cast<int>(remaining.size()) - 1);
        SetSelectedElementIndex(next_idx);
    }
    PushUndoSnapshot(std::move(pre_snapshot));
}

void UIEditorWindow::MoveSelectedElementUp() {
    auto& elements = GetActiveElements();
    auto flat = FlattenElements(elements);
    const int count = static_cast<int>(flat.size());
    if (selected_element_indices_.empty() || flat.empty()) {
        return;
    }
    for (int idx : selected_element_indices_) {
        if (idx < 0 || idx >= count || flat[idx].index_in_parent <= 0) {
            return;
        }
    }

    UndoEntry pre_snapshot = CaptureUndoSnapshot();
    std::vector<const ElementConfig*> moved_ptrs;
    const ElementConfig* primary_ptr =
        (selected_element_index_ >= 0 && selected_element_index_ < count)
            ? flat[selected_element_index_].element
            : nullptr;
    for (int idx : selected_element_indices_) {
        auto* parent_list = flat[idx].parent_list;
        const int in_parent = flat[idx].index_in_parent;
        std::swap((*parent_list)[in_parent], (*parent_list)[in_parent - 1]);
        moved_ptrs.push_back(&(*parent_list)[in_parent - 1]);
        if (flat[idx].element == primary_ptr) {
            primary_ptr = &(*parent_list)[in_parent - 1];
        }
    }

    const auto new_flat = FlattenElements(elements);
    std::vector<int> new_indices;
    int new_primary = -1;
    for (int i = 0; i < static_cast<int>(new_flat.size()); ++i) {
        if (std::find(moved_ptrs.begin(), moved_ptrs.end(),
                      new_flat[i].element) != moved_ptrs.end()) {
            new_indices.push_back(i);
        }
        if (new_flat[i].element == primary_ptr) {
            new_primary = i;
        }
    }
    SetSelectedElementIndices(new_indices, new_primary);
    PushUndoSnapshot(std::move(pre_snapshot));
}

void UIEditorWindow::MoveSelectedElementDown() {
    auto& elements = GetActiveElements();
    auto flat = FlattenElements(elements);
    const int count = static_cast<int>(flat.size());
    if (selected_element_indices_.empty() || flat.empty()) {
        return;
    }
    for (int idx : selected_element_indices_) {
        if (idx < 0 || idx >= count) {
            return;
        }
        const auto* parent_list = flat[idx].parent_list;
        if (!parent_list ||
            flat[idx].index_in_parent + 1 >= static_cast<int>(parent_list->size())) {
            return;
        }
    }

    UndoEntry pre_snapshot = CaptureUndoSnapshot();
    std::vector<const ElementConfig*> moved_ptrs;
    const ElementConfig* primary_ptr =
        (selected_element_index_ >= 0 && selected_element_index_ < count)
            ? flat[selected_element_index_].element
            : nullptr;
    for (auto it = selected_element_indices_.rbegin();
         it != selected_element_indices_.rend();
         ++it) {
        const int idx = *it;
        auto* parent_list = flat[idx].parent_list;
        const int in_parent = flat[idx].index_in_parent;
        std::swap((*parent_list)[in_parent], (*parent_list)[in_parent + 1]);
        moved_ptrs.push_back(&(*parent_list)[in_parent + 1]);
        if (flat[idx].element == primary_ptr) {
            primary_ptr = &(*parent_list)[in_parent + 1];
        }
    }

    const auto new_flat = FlattenElements(elements);
    std::vector<int> new_indices;
    int new_primary = -1;
    for (int i = 0; i < static_cast<int>(new_flat.size()); ++i) {
        if (std::find(moved_ptrs.begin(), moved_ptrs.end(),
                      new_flat[i].element) != moved_ptrs.end()) {
            new_indices.push_back(i);
        }
        if (new_flat[i].element == primary_ptr) {
            new_primary = i;
        }
    }
    SetSelectedElementIndices(new_indices, new_primary);
    PushUndoSnapshot(std::move(pre_snapshot));
}

bool UIEditorWindow::MoveElementToGroup(
    int element_flat_index,
    int target_group_flat_index) {
    auto& elements = GetActiveElements();
    auto flat = FlattenElements(elements);
    const int count = static_cast<int>(flat.size());
    if (element_flat_index < 0 || element_flat_index >= count) {
        return false;
    }
    if (target_group_flat_index == element_flat_index) {
        return false;
    }
    if (flat[element_flat_index].parent_flat_index == target_group_flat_index) {
        return false;
    }
    if (target_group_flat_index >= 0) {
        if (target_group_flat_index >= count ||
            flat[target_group_flat_index].element->type != "group") {
            return false;
        }
        // Prevent moving a group into itself or any of its descendants.
        int ancestor = flat[target_group_flat_index].parent_flat_index;
        while (ancestor >= 0) {
            if (ancestor == element_flat_index) {
                return false;
            }
            ancestor = flat[ancestor].parent_flat_index;
        }
    }

    // Count subtree size of element_flat_index to adjust target_group_flat_index
    // after erasing from the old parent list.
    int subtree_size = 1;
    const int el_depth = flat[element_flat_index].depth;
    for (int i = element_flat_index + 1;
         i < count && flat[i].depth > el_depth;
         ++i) {
        ++subtree_size;
    }

    UndoEntry pre_snapshot = CaptureUndoSnapshot();
    const float old_abs_x =
        flat[element_flat_index].parent_x + flat[element_flat_index].element->rect[0];
    const float old_abs_y =
        flat[element_flat_index].parent_y + flat[element_flat_index].element->rect[1];
    float new_parent_x = 0.0f;
    float new_parent_y = 0.0f;
    if (target_group_flat_index >= 0) {
        new_parent_x = flat[target_group_flat_index].parent_x +
            flat[target_group_flat_index].element->rect[0];
        new_parent_y = flat[target_group_flat_index].parent_y +
            flat[target_group_flat_index].element->rect[1];
    }

    ElementConfig moved = std::move(
        (*flat[element_flat_index].parent_list)
            [flat[element_flat_index].index_in_parent]);
    moved.rect[0] = old_abs_x - new_parent_x;
    moved.rect[1] = old_abs_y - new_parent_y;

    flat[element_flat_index].parent_list->erase(
        flat[element_flat_index].parent_list->begin() +
        flat[element_flat_index].index_in_parent);

    const ElementConfig* moved_ptr = nullptr;
    if (target_group_flat_index < 0) {
        elements.push_back(std::move(moved));
        moved_ptr = &elements.back();
    } else {
        auto mid_flat = FlattenElements(elements);
        const int adjusted_target =
            (element_flat_index < target_group_flat_index)
                ? (target_group_flat_index - subtree_size)
                : target_group_flat_index;
        auto& dest = mid_flat[adjusted_target].element->elements;
        dest.push_back(std::move(moved));
        moved_ptr = &dest.back();
    }

    const auto new_flat = FlattenElements(elements);

    int new_idx = -1;
    for (int i = 0; i < static_cast<int>(new_flat.size()); ++i) {
        if (new_flat[i].element == moved_ptr) {
            new_idx = i;
            break;
        }
    }
    SetSelectedElementIndex(new_idx);
    PushUndoSnapshot(std::move(pre_snapshot));
    return true;
}

void UIEditorWindow::RenderElementsListBox() {
    const auto flat = FlattenElements(GetActiveElements());
    if (IsEditingTemplate()) {
        ImGui::TextUnformatted("Elements in Current Template:");
    } else {
        ImGui::TextUnformatted("Elements in Current Window:");
    }
    ImGui::SameLine();
    ImGui::TextDisabled("(Click to select, Ctrl+Click for multi-select)");

    if (flat.empty()) {
        ImGui::TextDisabled("No elements configured. Click 'Add element' above to add one.");
        return;
    }

    if (ImGui::BeginListBox("##elements_list", ImVec2(-FLT_MIN, 110.0f))) {
        int focused_this_frame = -1;
        for (int i = 0; i < static_cast<int>(flat.size()); ++i) {
            const auto& entry = flat[i];
            const auto& el = *entry.element;
            const bool is_selected = IsElementSelected(i);
            const std::string indent(static_cast<size_t>(entry.depth * 2), ' ');
            char label[320];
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
            std::snprintf(label, sizeof(label), "%s#%d: %s (%.2f, %.2f, %.2f, %.2f)%s",
                          indent.c_str(), i + 1, el.type.c_str(), el.rect[0], el.rect[1], el.rect[2], el.rect[3], extra_info.c_str());
            if (ImGui::Selectable(label, is_selected)) {
                if (ImGui::GetIO().KeyCtrl) {
                    ToggleElementSelection(i);
                } else {
                    SetSelectedElementIndex(i);
                }
            }
            if (ImGui::IsItemFocused()) {
                focused_this_frame = i;
                if (i != last_focused_element_list_index_ &&
                    !ImGui::GetIO().KeyCtrl) {
                    SetSelectedElementIndex(i);
                }
            }
        }
        last_focused_element_list_index_ = focused_this_frame;
        ImGui::EndListBox();
    } else {
        last_focused_element_list_index_ = -1;
    }
}

void UIEditorWindow::RenderSelectedElementInspector() {
    auto selected = GetSelectedElements();
    auto* primary = GetSelectedElement();
    if (selected.empty() || !primary) return;

    if (selected.size() == 1 && selected_element_index_ >= 0) {
        const auto flat = FlattenElements(GetActiveElements());
        if (selected_element_index_ < static_cast<int>(flat.size())) {
            const int sel_idx = selected_element_index_;
            const int current_parent = flat[sel_idx].parent_flat_index;
            auto is_self_or_descendant = [&](int candidate_idx) -> bool {
                int p = candidate_idx;
                while (p >= 0) {
                    if (p == sel_idx) {
                        return true;
                    }
                    p = flat[p].parent_flat_index;
                }
                return false;
            };

            std::vector<int> group_flat_indices;
            std::vector<std::string> group_labels;
            group_flat_indices.push_back(-1);
            group_labels.push_back("(None - Top Level)");
            for (int i = 0; i < static_cast<int>(flat.size()); ++i) {
                if (flat[i].element->type == "group" && !is_self_or_descendant(i)) {
                    std::string label = std::string(static_cast<size_t>(flat[i].depth * 2), ' ') +
                        "#" + std::to_string(i + 1) + ": group";
                    if (!flat[i].element->name.empty()) {
                        label += " <" + flat[i].element->name + ">";
                    }
                    group_flat_indices.push_back(i);
                    group_labels.push_back(std::move(label));
                }
            }
            if (group_flat_indices.size() > 1 || current_parent >= 0) {
                int combo_idx = 0;
                for (int gi = 0; gi < static_cast<int>(group_flat_indices.size()); ++gi) {
                    if (group_flat_indices[gi] == current_parent) {
                        combo_idx = gi;
                        break;
                    }
                }
                std::vector<const char*> group_ptrs;
                group_ptrs.reserve(group_labels.size());
                for (const auto& gl : group_labels) {
                    group_ptrs.push_back(gl.c_str());
                }
                if (ImGui::Combo("Parent Group##elem_parent_group",
                                 &combo_idx,
                                 group_ptrs.data(),
                                 static_cast<int>(group_ptrs.size()))) {
                    MoveElementToGroup(sel_idx, group_flat_indices[combo_idx]);
                    selected = GetSelectedElements();
                    primary = GetSelectedElement();
                    if (selected.empty() || !primary) return;
                }
                ImGui::Spacing();
            }
        }
    }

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
        IsEditingTemplate() ? -1 : active_window_index_,
        IsEditingTemplate() ? -1 : active_scene_id_);
}

}  // namespace live_renderer

