/**
 * @file ui_editor_interaction.cpp
 * @brief Implementation of UIEditorInteraction.
 */

#include "live_renderer/windows/ui_editor_interaction.hpp"
#include <algorithm>
#include "live_renderer/windows/visualization_window.hpp"

namespace live_renderer {

bool UIEditorInteraction::IsPointInRect(
    float px,
    float py,
    const std::array<float, 4>& rect_px) {
    return (px >= rect_px[0] &&
            px <= rect_px[0] + rect_px[2] &&
            py >= rect_px[1] &&
            py <= rect_px[1] + rect_px[3]);
}

bool UIEditorInteraction::IsPointInResizeHandle(
    float px,
    float py,
    const std::array<float, 4>& rect_px,
    float handle_size) {
    const float right = rect_px[0] + rect_px[2];
    const float bottom = rect_px[1] + rect_px[3];
    constexpr float kOuterMargin = 4.0f;

    return (px >= right - handle_size &&
            px <= right + kOuterMargin &&
            py >= bottom - handle_size &&
            py <= bottom + kOuterMargin);
}

int UIEditorInteraction::FindHitElementIndex(
    float px,
    float py,
    const std::vector<ElementConfig>& elements,
    int win_w,
    int win_h,
    float ref_w,
    float ref_h) {
    const auto flat = FlattenElements(elements);
    if (win_w <= 0 || win_h <= 0 || flat.empty()) {
        return -1;
    }

    // Sort element indices by z_position ascending (render order)
    std::vector<size_t> ordered_indices;
    ordered_indices.reserve(flat.size());
    for (size_t i = 0; i < flat.size(); ++i) {
        ordered_indices.push_back(i);
    }
    std::stable_sort(
        ordered_indices.begin(),
        ordered_indices.end(),
        [&flat](size_t a, size_t b) {
            return flat[a].element->z_position < flat[b].element->z_position;
        });

    // Check from top to bottom (highest Z on top)
    const float unit_w = (ref_w > 0.0f)
        ? ref_w
        : (static_cast<float>(win_h) * 16.0f / 9.0f);
    const float unit_h = (ref_h > 0.0f)
        ? ref_h
        : static_cast<float>(win_h);
    for (auto it = ordered_indices.rbegin();
         it != ordered_indices.rend(); ++it) {
        const size_t idx = *it;
        const auto& entry = flat[idx];
        const auto& el = *entry.element;
        const std::array<float, 4> content_px{
            (entry.parent_x + el.rect[0]) * unit_w,
            (entry.parent_y + el.rect[1]) * unit_h,
            el.rect[2] * unit_w,
            el.rect[3] * unit_h
        };
        const auto ext_px = VisualizationWindow::ComputeExtentsRect(
            content_px, el.padding, el.margin, unit_w, unit_h);

        if (IsPointInRect(px, py, ext_px)) {
            return static_cast<int>(idx);
        }
    }

    return -1;
}

bool UIEditorInteraction::HandleMouseDown(
    int mouse_x,
    int mouse_y,
    int win_w,
    int win_h,
    std::vector<ElementConfig>& elements,
    int& in_out_selected_index,
    float ref_w,
    float ref_h) {
    std::vector<int> indices;
    if (in_out_selected_index >= 0) {
        indices.push_back(in_out_selected_index);
    }
    const bool handled = HandleMouseDown(
        mouse_x,
        mouse_y,
        win_w,
        win_h,
        elements,
        indices,
        in_out_selected_index,
        ref_w,
        ref_h);
    return handled;
}

bool UIEditorInteraction::HandleMouseDown(
    int mouse_x,
    int mouse_y,
    int win_w,
    int win_h,
    std::vector<ElementConfig>& elements,
    std::vector<int>& in_out_selected_indices,
    int& in_out_primary_index,
    float ref_w,
    float ref_h) {
    const auto flat = FlattenElements(elements);
    if (win_w <= 0 || win_h <= 0 || flat.empty()) {
        drag_mode_ = DragMode::None;
        drag_anchor_index_ = -1;
        return false;
    }

    const float mx = static_cast<float>(mouse_x);
    const float my = static_cast<float>(mouse_y);
    const float unit_w = (ref_w > 0.0f)
        ? ref_w
        : (static_cast<float>(win_h) * 16.0f / 9.0f);
    const float unit_h = (ref_h > 0.0f)
        ? ref_h
        : static_cast<float>(win_h);

    auto get_ext_px = [&](const FlattenedElementEntry& entry) {
        const auto& el = *entry.element;
        const std::array<float, 4> content_px{
            (entry.parent_x + el.rect[0]) * unit_w,
            (entry.parent_y + el.rect[1]) * unit_h,
            el.rect[2] * unit_w,
            el.rect[3] * unit_h
        };
        return VisualizationWindow::ComputeExtentsRect(
            content_px, el.padding, el.margin, unit_w, unit_h);
    };

    const int elem_count = static_cast<int>(flat.size());

    // 1. Resize handle is active when a single element is selected.
    if (in_out_selected_indices.size() == 1) {
        const int idx = in_out_selected_indices.front();
        if (idx >= 0 && idx < elem_count) {
            const auto sel_ext_px = get_ext_px(flat[idx]);
            if (IsPointInResizeHandle(mx, my, sel_ext_px)) {
                drag_mode_ = DragMode::Resize;
                drag_anchor_index_ = idx;
                return true;
            }
        }
    }

    // 2. If clicking inside any currently selected element, keep selection and
    //    begin moving all selected elements together.
    auto try_begin_move_selected = [&](int idx) -> bool {
        if (idx < 0 || idx >= elem_count) {
            return false;
        }
        const auto ext_px = get_ext_px(flat[idx]);
        if (!IsPointInRect(mx, my, ext_px)) {
            return false;
        }
        drag_mode_ = DragMode::Move;
        drag_anchor_index_ = idx;
        drag_offset_x_ = mx - (flat[idx].parent_x + flat[idx].element->rect[0]) * unit_w;
        drag_offset_y_ = my - (flat[idx].parent_y + flat[idx].element->rect[1]) * unit_h;
        return true;
    };

    if (in_out_primary_index >= 0 &&
        std::find(
            in_out_selected_indices.begin(),
            in_out_selected_indices.end(),
            in_out_primary_index) != in_out_selected_indices.end()) {
        if (try_begin_move_selected(in_out_primary_index)) {
            return true;
        }
    }
    for (auto it = in_out_selected_indices.rbegin();
         it != in_out_selected_indices.rend();
         ++it) {
        if (try_begin_move_selected(*it)) {
            return true;
        }
    }

    // 3. Otherwise, clicking on an unselected element selects only that element.
    int hit = FindHitElementIndex(
        mx, my, elements, win_w, win_h, ref_w, ref_h);
    if (hit >= 0 && hit < elem_count) {
        in_out_selected_indices = {hit};
        in_out_primary_index = hit;
        const auto& hit_entry = flat[hit];
        const float el_x = (hit_entry.parent_x + hit_entry.element->rect[0]) * unit_w;
        const float el_y = (hit_entry.parent_y + hit_entry.element->rect[1]) * unit_h;

        drag_mode_ = DragMode::Move;
        drag_anchor_index_ = hit;
        drag_offset_x_ = mx - el_x;
        drag_offset_y_ = my - el_y;
        return true;
    }

    drag_mode_ = DragMode::None;
    drag_anchor_index_ = -1;
    return false;
}

bool UIEditorInteraction::HandleMouseMove(
    int mouse_x,
    int mouse_y,
    int win_w,
    int win_h,
    std::vector<ElementConfig>& elements,
    int selected_index,
    float ref_w,
    float ref_h) {
    std::vector<int> indices;
    if (selected_index >= 0) {
        indices.push_back(selected_index);
    }
    return HandleMouseMove(
        mouse_x,
        mouse_y,
        win_w,
        win_h,
        elements,
        indices,
        selected_index,
        ref_w,
        ref_h);
}

bool UIEditorInteraction::HandleMouseMove(
    int mouse_x,
    int mouse_y,
    int win_w,
    int win_h,
    std::vector<ElementConfig>& elements,
    const std::vector<int>& selected_indices,
    int primary_index,
    float ref_w,
    float ref_h) {
    if (drag_mode_ == DragMode::None || win_w <= 0 || win_h <= 0) {
        return false;
    }
    auto flat = FlattenElements(elements);
    const int elem_count = static_cast<int>(flat.size());
    int anchor_idx = drag_anchor_index_;
    if (anchor_idx < 0 || anchor_idx >= elem_count) {
        anchor_idx = primary_index;
    }
    if (anchor_idx < 0 || anchor_idx >= elem_count) {
        drag_mode_ = DragMode::None;
        drag_anchor_index_ = -1;
        return false;
    }

    const float mx = static_cast<float>(mouse_x);
    const float my = static_cast<float>(mouse_y);
    const float unit_w = (ref_w > 0.0f)
        ? ref_w
        : (static_cast<float>(win_h) * 16.0f / 9.0f);
    const float unit_h = (ref_h > 0.0f)
        ? ref_h
        : static_cast<float>(win_h);

    if (drag_mode_ == DragMode::Move) {
        const auto& anchor_entry = flat[anchor_idx];
        const float new_px_x = mx - drag_offset_x_;
        const float new_px_y = my - drag_offset_y_;

        const float new_abs_rel_x = new_px_x / unit_w;
        const float new_abs_rel_y = new_px_y / unit_h;

        const float dx = new_abs_rel_x -
            (anchor_entry.parent_x + anchor_entry.element->rect[0]);
        const float dy = new_abs_rel_y -
            (anchor_entry.parent_y + anchor_entry.element->rect[1]);

        auto has_selected_ancestor = [&](int idx) -> bool {
            int p = flat[idx].parent_flat_index;
            while (p >= 0) {
                if (std::find(
                        selected_indices.begin(),
                        selected_indices.end(),
                        p) != selected_indices.end()) {
                    return true;
                }
                p = flat[p].parent_flat_index;
            }
            return false;
        };

        bool moved_any = false;
        for (int idx : selected_indices) {
            if (idx >= 0 && idx < elem_count && !has_selected_ancestor(idx)) {
                flat[idx].element->rect[0] += dx;
                flat[idx].element->rect[1] += dy;
                moved_any = true;
            }
        }
        return moved_any;
    }

    if (drag_mode_ == DragMode::Resize) {
        const auto& entry = flat[anchor_idx];
        auto& el = *entry.element;
        float el_px_x = (entry.parent_x + el.rect[0]) * unit_w;
        float el_px_y = (entry.parent_y + el.rect[1]) * unit_h;

        const float extra_w =
            (el.padding.right + el.margin.right) * unit_w;
        const float extra_h =
            (el.padding.down + el.margin.down) * unit_h;

        float new_px_w = (mx - el_px_x) - extra_w;
        float new_px_h = (my - el_px_y) - extra_h;

        constexpr float kMinPx = 10.0f;
        new_px_w = std::max(kMinPx, new_px_w);
        new_px_h = std::max(kMinPx, new_px_h);

        float rel_w = new_px_w / unit_w;
        float rel_h = new_px_h / unit_h;

        rel_w = std::max(0.005f, rel_w);
        rel_h = std::max(0.01f, rel_h);

        el.rect[2] = rel_w;
        el.rect[3] = rel_h;
        return true;
    }

    return false;
}

bool UIEditorInteraction::HandleMouseUp(int, int) {
    if (drag_mode_ != DragMode::None) {
        drag_mode_ = DragMode::None;
        drag_anchor_index_ = -1;
        return true;
    }
    return false;
}

bool UIEditorInteraction::HandleSdlEvent(
    const SDL_Event& event,
    int win_w,
    int win_h,
    std::vector<ElementConfig>& elements,
    int& in_out_selected_index,
    float ref_w,
    float ref_h) {
    std::vector<int> indices;
    if (in_out_selected_index >= 0) {
        indices.push_back(in_out_selected_index);
    }
    return HandleSdlEvent(
        event,
        win_w,
        win_h,
        elements,
        indices,
        in_out_selected_index,
        ref_w,
        ref_h);
}

bool UIEditorInteraction::HandleSdlEvent(
    const SDL_Event& event,
    int win_w,
    int win_h,
    std::vector<ElementConfig>& elements,
    std::vector<int>& in_out_selected_indices,
    int& in_out_primary_index,
    float ref_w,
    float ref_h) {
    switch (event.type) {
        case SDL_MOUSEBUTTONDOWN:
            if (event.button.button == SDL_BUTTON_LEFT) {
                return HandleMouseDown(
                    event.button.x, event.button.y,
                    win_w, win_h,
                    elements, in_out_selected_indices, in_out_primary_index,
                    ref_w, ref_h);
            }
            break;

        case SDL_MOUSEMOTION:
            if (event.motion.state & SDL_BUTTON_LMASK) {
                return HandleMouseMove(
                    event.motion.x, event.motion.y,
                    win_w, win_h,
                    elements, in_out_selected_indices, in_out_primary_index,
                    ref_w, ref_h);
            }
            break;

        case SDL_MOUSEBUTTONUP:
            if (event.button.button == SDL_BUTTON_LEFT) {
                return HandleMouseUp(event.button.x, event.button.y);
            }
            break;

        default:
            break;
    }
    return false;
}

}  // namespace live_renderer

