/**
 * @file window_manager.cpp
 * @brief Implementation of WindowManager for visualization window instances.
 */

#include "live_renderer/windows/window_manager.hpp"
#include <SDL_opengl.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <mutex>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <SDL_syswm.h>
#endif
#include "live_renderer/render/render_geometry.hpp"
#include "live_renderer/render/texture_fit.hpp"
#include "live_renderer/windows/ui_editor_window.hpp"

namespace live_renderer {

#ifdef _WIN32
namespace {

std::mutex g_hook_mutex;
std::vector<WindowManager*> g_hook_managers;

void* ExtractNativeHwnd(SDL_Window* sdl_win) {
    if (!sdl_win) return nullptr;
    SDL_SysWMinfo wm_info;
    SDL_VERSION(&wm_info.version);
    if (SDL_GetWindowWMInfo(sdl_win, &wm_info) == SDL_TRUE &&
        wm_info.subsystem == SDL_SYSWM_WINDOWS) {
        return static_cast<void*>(wm_info.info.win.window);
    }
    return nullptr;
}

}  // namespace
#endif

WindowManager::WindowManager(
    const UIConfig& ui_config,
    SDL_GLContext shared_gl_context,
    PreferencesManager* preferences_manager)
    : ui_config_(ui_config),
      shared_gl_context_(shared_gl_context),
      preferences_manager_(preferences_manager),
      font_renderer_(std::make_unique<FontRenderer>()),
      texture_manager_(std::make_unique<TextureManager>()),
      movie_manager_(std::make_unique<MovieManager>()) {
#ifdef _WIN32
    {
        std::lock_guard<std::mutex> lock(g_hook_mutex);
        g_hook_managers.push_back(this);
        SDL_SetWindowsMessageHook(WindowManager::WindowsMessageHook, nullptr);
    }
#endif
    SyncWithConfig(ui_config_);
}

WindowManager::~WindowManager() {
#ifdef _WIN32
    {
        std::lock_guard<std::mutex> lock(g_hook_mutex);
        g_hook_managers.erase(
            std::remove(g_hook_managers.begin(), g_hook_managers.end(), this),
            g_hook_managers.end());
        if (g_hook_managers.empty()) {
            SDL_SetWindowsMessageHook(nullptr, nullptr);
        }
    }
#endif
    DestroyAllWindows();
}

void WindowManager::DestroyAllWindows() {
    if (template_instance_) {
        DestroyWindowInstance(*template_instance_);
        template_instance_.reset();
    }
    for (auto& [name, slot] : feed_slots_) {
        if (slot.reader) {
            slot.reader->Close();
        }
        if (slot.texture_id != 0) {
            GLuint tex = static_cast<GLuint>(slot.texture_id);
            glDeleteTextures(1, &tex);
        }
    }
    feed_slots_.clear();
    for (auto& instance : instances_) {
        DestroyWindowInstance(instance);
    }
    instances_.clear();
    windows_.clear();
}

void WindowManager::SetCallerDirectory(const std::string& dir) {
    if (texture_manager_) {
        texture_manager_->SetCallerDirectory(dir);
    }
    if (movie_manager_) {
        movie_manager_->SetCallerDirectory(dir);
    }
}

void WindowManager::SetFeeds(const std::vector<FeedConfig>& feeds) {
    feeds_ = feeds;
    for (auto& inst : instances_) {
        if (inst.vis_window) {
            inst.vis_window->SetFeeds(feeds_);
        }
    }
    for (auto& w : windows_) {
        if (w) {
            w->SetFeeds(feeds_);
        }
    }
    if (template_instance_ && template_instance_->vis_window) {
        template_instance_->vis_window->SetFeeds(feeds_);
    }
    for (auto it = feed_slots_.begin(); it != feed_slots_.end(); ) {
        auto cfg_it = std::find_if(
            feeds_.begin(),
            feeds_.end(),
            [&](const FeedConfig& f) { return f.name == it->first; });
        if (cfg_it == feeds_.end() || cfg_it->url != it->second.url) {
            if (it->second.reader) {
                it->second.reader->Close();
            }
            if (it->second.texture_id != 0) {
                GLuint tex = static_cast<GLuint>(it->second.texture_id);
                glDeleteTextures(1, &tex);
            }
            it = feed_slots_.erase(it);
        } else {
            ++it;
        }
    }
}

void WindowManager::SetFeedStreamManager(FeedStreamManager* stream_manager) {
    stream_manager_ = stream_manager;
    for (auto& inst : instances_) {
        if (inst.vis_window) {
            inst.vis_window->SetFeedStreamManager(stream_manager_);
        }
    }
    for (auto& w : windows_) {
        if (w) {
            w->SetFeedStreamManager(stream_manager_);
        }
    }
    if (template_instance_ && template_instance_->vis_window) {
        template_instance_->vis_window->SetFeedStreamManager(stream_manager_);
    }
}

void WindowManager::RenderFeedQuad(const RenderCommand& cmd) {
    auto draw_black_fallback = [&]() {
        RenderGeometry::DrawSolidQuad(
            cmd.pixel_rect,
            {0.0f, 0.0f, 0.0f, cmd.opacity},
            cmd.corner_radius);
    };

    if (cmd.texture_asset.empty()) {
        draw_black_fallback();
        return;
    }

    const auto cfg_it = std::find_if(
        feeds_.begin(),
        feeds_.end(),
        [&](const FeedConfig& f) { return f.name == cmd.texture_asset; });
    if (cfg_it == feeds_.end() || cfg_it->url.empty()) {
        draw_black_fallback();
        return;
    }

    auto& slot = feed_slots_[cmd.texture_asset];
    std::shared_ptr<IFeedReader> shared_reader;
    IFeedReader* reader = nullptr;
    if (stream_manager_) {
        shared_reader = stream_manager_->GetReader(cmd.texture_asset);
        reader = shared_reader.get();
        slot.url = cfg_it->url;
    } else {
        if (!slot.reader) {
            slot.url = cfg_it->url;
            slot.reader = std::make_unique<RtspFeedReader>();
            slot.reader->Open(slot.url);
        }
        reader = slot.reader.get();
    }

    if (!reader) {
        draw_black_fallback();
        return;
    }

    int fw = 0;
    int fh = 0;
    const bool got_frame = stream_manager_
        ? stream_manager_->CopyFeedFrameRgba(
              cmd.texture_asset, slot.rgba_buf, fw, fh, slot.frame_seq)
        : reader->CopyLatestFrameRgba(
              slot.rgba_buf, fw, fh, slot.frame_seq);
    if (got_frame &&
        fw > 0 && fh > 0 && !slot.rgba_buf.empty()) {
        if (cfg_it->color_profile_id >= 0) {
            auto lut_it = color_profile_luts_.find(cfg_it->color_profile_id);
            if (lut_it != color_profile_luts_.end()) {
                lut_it->second.ApplyRgba(slot.rgba_buf);
            }
        }
        if (slot.texture_id == 0) {
            GLuint tex = 0;
            glGenTextures(1, &tex);
            slot.texture_id = static_cast<unsigned int>(tex);
            glBindTexture(GL_TEXTURE_2D, tex);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        } else {
            glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(slot.texture_id));
        }

        if (slot.width != fw || slot.height != fh) {
            slot.width = fw;
            slot.height = fh;
            glTexImage2D(
                GL_TEXTURE_2D,
                0,
                GL_RGBA,
                fw,
                fh,
                0,
                GL_RGBA,
                GL_UNSIGNED_BYTE,
                slot.rgba_buf.data());
        } else {
            glTexSubImage2D(
                GL_TEXTURE_2D,
                0,
                0,
                0,
                fw,
                fh,
                GL_RGBA,
                GL_UNSIGNED_BYTE,
                slot.rgba_buf.data());
        }
        glBindTexture(GL_TEXTURE_2D, 0);
    }

    if (reader->GetState() != FeedConnectionState::kConnected ||
        slot.texture_id == 0 || slot.width <= 0 || slot.height <= 0) {
        draw_black_fallback();
        return;
    }

    const TextureFitResult fit_res = TextureFit::Compute(
        cmd.pixel_rect, slot.width, slot.height, cmd.fit,
        cmd.zoom, cmd.zoom_anchor_x, cmd.zoom_anchor_y);
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(slot.texture_id));
    glColor4f(1.0f, 1.0f, 1.0f, cmd.opacity);
    RenderGeometry::DrawTexturedQuad(
        fit_res.pixel_rect, fit_res.uv_rect, cmd.corner_radius);
    glBindTexture(GL_TEXTURE_2D, 0);
    glDisable(GL_TEXTURE_2D);
}

void WindowManager::CreateWindowInstance(
    const WindowConfig& config,
    const UIConfig& ui_config) {
    int x = config.rect[0];
    int y = config.rect[1];
    int w = std::max(100, config.rect[2]);
    int h = std::max(100, config.rect[3]);

    const WindowPreference* pref = nullptr;
    if (preferences_manager_) {
        pref = preferences_manager_->GetWindowPreference(config.id);
    }

    if (pref) {
        x = pref->x;
        y = pref->y;
        w = std::max(100, pref->width);
        h = std::max(100, pref->height);

        int target_display = preferences_manager_->ResolveDisplayIndex(
            pref->display_index, pref->display_name);
        if (target_display >= 0) {
            SDL_Rect display_bounds;
            if (SDL_GetDisplayBounds(target_display, &display_bounds) == 0) {
                if (x < display_bounds.x || x >= display_bounds.x + display_bounds.w ||
                    y < display_bounds.y || y >= display_bounds.y + display_bounds.h) {
                    x = display_bounds.x + 50;
                    y = display_bounds.y + 50;
                }
            }
        }
    } else {
        // Fallback to WindowConfig monitor_id if specified
        if (config.monitor_id >= 0 && config.monitor_id < SDL_GetNumVideoDisplays()) {
            SDL_Rect display_bounds;
            if (SDL_GetDisplayBounds(config.monitor_id, &display_bounds) == 0) {
                x = display_bounds.x + config.rect[0];
                y = display_bounds.y + config.rect[1];
            }
        }
    }

    if (config.HasAspectRatio()) {
        const auto enforced = WindowConfig::ComputeAspectRatioSize(
            w, h, config.aspect_ratio);
        w = enforced[0];
        h = enforced[1];
    }

    SDL_WindowFlags flags = static_cast<SDL_WindowFlags>(
        SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_SHOWN | SDL_WINDOW_ALLOW_HIGHDPI);

    SDL_Window* sdl_win = SDL_CreateWindow(
        config.title.c_str(),
        x,
        y,
        w,
        h,
        flags);

    if (!sdl_win) {
        std::cerr << "[WindowManager] Failed to create SDL_Window: " << SDL_GetError() << "\n";
        return;
    }

    if (preferences_manager_ &&
        (!pref || pref->width != w || pref->height != h)) {
        preferences_manager_->CaptureWindow(config.id, sdl_win);
    }

    SDL_GLContext gl_ctx = nullptr;
    if (shared_gl_context_) {
        SDL_GL_SetAttribute(SDL_GL_SHARE_WITH_CURRENT_CONTEXT, 1);
        gl_ctx = SDL_GL_CreateContext(sdl_win);
        if (gl_ctx) {
            SDL_GL_MakeCurrent(sdl_win, gl_ctx);
            SDL_GL_SetSwapInterval(vsync_enabled_ ? 1 : 0);
        }
    }

    WindowConfig effective_config = config;
    effective_config.rect = {x, y, w, h};

    WindowInstance instance;
    instance.id = config.id;
    instance.sdl_window = sdl_win;
    instance.gl_context = gl_ctx;
    instance.vis_window =
        std::make_unique<VisualizationWindow>(effective_config, ui_config);
    instance.vis_window->SetFeeds(feeds_);
    instance.vis_window->SetFeedStreamManager(stream_manager_);
    instance.is_minimized = false;
    instance.spout_output = std::make_unique<SpoutOutput>();
#ifdef _WIN32
    instance.native_hwnd = ExtractNativeHwnd(sdl_win);
#endif

    auto vis_copy =
        std::make_unique<VisualizationWindow>(effective_config, ui_config);
    vis_copy->SetFeeds(feeds_);
    vis_copy->SetFeedStreamManager(stream_manager_);
    windows_.push_back(std::move(vis_copy));
    instances_.push_back(std::move(instance));
}

void WindowManager::ApplyWindowDimensions(
    WindowInstance& instance,
    size_t index,
    int width,
    int height,
    bool resize_sdl) {
    if (instance.vis_window) {
        instance.vis_window->SetDimensions(width, height);
    }
    if (index < windows_.size() && windows_[index]) {
        windows_[index]->SetDimensions(width, height);
    }
    if (resize_sdl && instance.sdl_window && !instance.is_minimized) {
        const Uint32 flags = SDL_GetWindowFlags(instance.sdl_window);
        if ((flags & SDL_WINDOW_MINIMIZED) == 0) {
            if ((flags & SDL_WINDOW_MAXIMIZED) != 0) {
                SDL_RestoreWindow(instance.sdl_window);
            }
            SDL_SetWindowSize(instance.sdl_window, width, height);
        }
    }
}

void WindowManager::EnforceInstanceAspectRatio(
    WindowInstance& instance,
    size_t index) {
    if (!instance.vis_window) return;
    const auto& cfg = instance.vis_window->GetConfig();
    if (!cfg.HasAspectRatio()) return;

    int cur_w = instance.vis_window->GetWidth();
    int cur_h = instance.vis_window->GetHeight();
    if (instance.sdl_window && !instance.is_minimized) {
        const Uint32 flags = SDL_GetWindowFlags(instance.sdl_window);
        if ((flags & SDL_WINDOW_MINIMIZED) == 0) {
            int sdl_w = 0;
            int sdl_h = 0;
            SDL_GetWindowSize(instance.sdl_window, &sdl_w, &sdl_h);
            if (sdl_w > 0 && sdl_h > 0) {
                cur_w = sdl_w;
                cur_h = sdl_h;
            }
        }
    }

    const auto enforced = WindowConfig::ComputeAspectRatioSize(
        cur_w, cur_h, cfg.aspect_ratio, cur_w, cur_h);
    const bool needs_resize =
        (enforced[0] != cur_w || enforced[1] != cur_h);
    ApplyWindowDimensions(
        instance, index, enforced[0], enforced[1], needs_resize);
    if (needs_resize && !instance.is_minimized && preferences_manager_ &&
        instance.sdl_window) {
        int actual_w = 0;
        int actual_h = 0;
        SDL_GetWindowSize(instance.sdl_window, &actual_w, &actual_h);
        if (actual_w == enforced[0] && actual_h == enforced[1]) {
            preferences_manager_->CaptureWindow(
                instance.id, instance.sdl_window);
        }
    }
}

void WindowManager::DestroyWindowInstance(WindowInstance& instance) {
    if (instance.spout_output) {
        if (instance.spout_output->IsActive() && instance.sdl_window) {
            SDL_GLContext ctx =
                instance.gl_context ? instance.gl_context : shared_gl_context_;
            if (ctx) {
                SDL_GL_MakeCurrent(instance.sdl_window, ctx);
            }
        }
        instance.spout_output->Release();
        instance.spout_output.reset();
    }
    if (instance.gl_context) {
        SDL_GL_DeleteContext(instance.gl_context);
        instance.gl_context = nullptr;
    }
    if (instance.sdl_window) {
        SDL_DestroyWindow(instance.sdl_window);
        instance.sdl_window = nullptr;
    }
}

VisualizationWindow* WindowManager::GetWindow(size_t index) const {
    if (index >= windows_.size()) return nullptr;
    return windows_[index].get();
}

SDL_Window* WindowManager::GetSdlWindow(size_t index) const {
    if (index >= instances_.size()) return nullptr;
    return instances_[index].sdl_window;
}

bool WindowManager::IsWindowMinimized(size_t index) const {
    if (index >= instances_.size()) return false;
    const auto& inst = instances_[index];
    if (!inst.sdl_window) return inst.is_minimized;
    Uint32 flags = SDL_GetWindowFlags(inst.sdl_window);
    return inst.is_minimized || ((flags & SDL_WINDOW_MINIMIZED) != 0);
}

void WindowManager::MinimizeWindow(size_t index) {
    if (index >= instances_.size()) return;
    auto& inst = instances_[index];
    if (inst.sdl_window) {
        SDL_MinimizeWindow(inst.sdl_window);
    }
    inst.is_minimized = true;
}

void WindowManager::RestoreWindow(size_t index) {
    if (index >= instances_.size()) return;
    auto& inst = instances_[index];
    if (inst.sdl_window) {
        SDL_RestoreWindow(inst.sdl_window);
    }
    inst.is_minimized = false;
}

void WindowManager::SyncWithConfig(const UIConfig& ui_config) {
    std::unordered_map<int, WindowConfig> target_configs;
    for (const auto& w : ui_config.windows) {
        target_configs[w.id] = w;
    }

    // Remove windows that are no longer configured
    auto it = instances_.begin();
    while (it != instances_.end()) {
        if (!target_configs.contains(it->id)) {
            DestroyWindowInstance(*it);
            it = instances_.erase(it);
        } else {
            ++it;
        }
    }

    // Update existing or create new ones
    for (const auto& w : ui_config.windows) {
        auto existing = std::find_if(
            instances_.begin(),
            instances_.end(),
            [&w](const WindowInstance& inst) { return inst.id == w.id; });

        if (existing != instances_.end()) {
            const size_t idx = static_cast<size_t>(
                std::distance(instances_.begin(), existing));
            int cur_w = existing->vis_window->GetWidth();
            int cur_h = existing->vis_window->GetHeight();
            if (existing->sdl_window && !existing->is_minimized &&
                (SDL_GetWindowFlags(existing->sdl_window) &
                 SDL_WINDOW_MINIMIZED) == 0) {
                int sdl_w = 0;
                int sdl_h = 0;
                SDL_GetWindowSize(existing->sdl_window, &sdl_w, &sdl_h);
                if (sdl_w > 0 && sdl_h > 0) {
                    cur_w = sdl_w;
                    cur_h = sdl_h;
                }
            }
            existing->vis_window->SetConfig(w);
            const bool spout_allowed =
                (w.spout_support != SpoutSupport::kNone) && w.spout_enabled;
            if (!spout_allowed && existing->spout_output &&
                existing->spout_output->IsActive()) {
                SDL_GLContext ctx = existing->gl_context
                                        ? existing->gl_context
                                        : shared_gl_context_;
                if (existing->sdl_window && ctx) {
                    SDL_GL_MakeCurrent(existing->sdl_window, ctx);
                }
                existing->spout_output->Release();
            }
            if (cur_w > 0 && cur_h > 0) {
                existing->vis_window->SetDimensions(cur_w, cur_h);
            }
            SDL_SetWindowTitle(existing->sdl_window, w.title.c_str());
            EnforceInstanceAspectRatio(*existing, idx);
        } else {
            CreateWindowInstance(w, ui_config);
        }
    }

    windows_.clear();
    for (const auto& inst : instances_) {
        auto vis_copy = std::make_unique<VisualizationWindow>(
            inst.vis_window->GetConfig(), ui_config);
        vis_copy->SetFeeds(feeds_);
        vis_copy->SetFeedStreamManager(stream_manager_);
        windows_.push_back(std::move(vis_copy));
    }
}

void WindowManager::SetColorProfiles(
    const std::vector<ColorProfileConfig>& profiles,
    const std::string& base_dir) {
    color_profile_luts_.clear();
    for (const auto& cp : profiles) {
        std::filesystem::path cube_path = cp.GetCubeRelativePath();
        if (!base_dir.empty()) {
            cube_path = std::filesystem::path(base_dir) / cube_path;
        }
        Lut3D lut;
        if (std::filesystem::exists(cube_path) &&
            lut.LoadCubeFile(cube_path.string())) {
            color_profile_luts_.emplace(cp.id, std::move(lut));
        }
    }
}

bool WindowManager::SwitchWindowScene(size_t index, int scene_id) {
    if (index >= instances_.size() || !instances_[index].vis_window) {
        return false;
    }
    const bool ok = instances_[index].vis_window->SwitchScene(scene_id);
    if (ok && index < windows_.size() && windows_[index]) {
        windows_[index]->SwitchScene(scene_id);
    }
    return ok;
}

bool WindowManager::TransitionWindowScene(
    size_t index,
    int scene_id,
    float duration_s,
    int64_t start_time_ms) {
    if (index >= instances_.size() || !instances_[index].vis_window) {
        return false;
    }
    const bool ok = instances_[index].vis_window->TransitionToScene(
        scene_id, duration_s, start_time_ms);
    if (ok && index < windows_.size() && windows_[index]) {
        windows_[index]->TransitionToScene(
            scene_id, duration_s, start_time_ms);
    }
    return ok;
}

void WindowManager::SyncTemplateWindow(
    int active_template_id, const TemplateConfig* tmpl) {
    if (active_template_id < 0 || tmpl == nullptr) {
        if (template_instance_ && template_instance_->sdl_window) {
            SDL_HideWindow(template_instance_->sdl_window);
        }
        return;
    }

    if (!template_instance_ || !template_instance_->sdl_window) {
        int w = (tmpl->type == "player_profile"
            ? 400
            : (tmpl->type == "player_hud" ? 800 : 700));
        int h = (tmpl->type == "player_hud" ? 450 : 400);
        int x = SDL_WINDOWPOS_CENTERED;
        int y = SDL_WINDOWPOS_CENTERED;

        if (main_control_window_) {
            int mx = 0, my = 0, mw = 0, mh = 0;
            SDL_GetWindowPosition(main_control_window_, &mx, &my);
            SDL_GetWindowSize(main_control_window_, &mw, &mh);
            x = mx + mw + 20;
            y = my;
        }

        if (preferences_manager_) {
            const auto* pref =
                preferences_manager_->GetWindowPreference(-1000);
            if (pref) {
                x = pref->x;
                y = pref->y;
                w = std::max(100, pref->width);
                h = std::max(50, pref->height);
            }
        }

        if (tmpl->HasAspectRatio()) {
            const auto enforced = WindowConfig::ComputeAspectRatioSize(
                w, h, tmpl->aspect_ratio, w, h);
            w = enforced[0];
            h = enforced[1];
        }

        Uint32 flags = SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE |
                       SDL_WINDOW_ALLOW_HIGHDPI;
        std::string title = "LF Live Renderer - Template: " + tmpl->name;

        SDL_Window* sdl_win = SDL_CreateWindow(
            title.c_str(), x, y, w, h, flags);
        if (!sdl_win) {
            std::cerr << "[WindowManager] Failed to create template window: "
                      << SDL_GetError() << "\n";
            return;
        }

        SDL_GLContext gl_ctx = nullptr;
        if (shared_gl_context_) {
            SDL_GL_SetAttribute(SDL_GL_SHARE_WITH_CURRENT_CONTEXT, 1);
            gl_ctx = SDL_GL_CreateContext(sdl_win);
            if (gl_ctx) {
                SDL_GL_MakeCurrent(sdl_win, gl_ctx);
                SDL_GL_SetSwapInterval(vsync_enabled_ ? 1 : 0);
            }
        }

        WindowConfig cfg;
        cfg.id = -1000;
        cfg.title = tmpl->name;
        cfg.rect = {x, y, w, h};
        cfg.aspect_ratio = tmpl->aspect_ratio;

        template_instance_ = std::make_unique<WindowInstance>();
        template_instance_->id = -1000;
        template_instance_->sdl_window = sdl_win;
        template_instance_->gl_context = gl_ctx;
        template_instance_->vis_window =
            std::make_unique<VisualizationWindow>(cfg, ui_config_);
        template_instance_->vis_window->SetFeeds(feeds_);
        template_instance_->vis_window->SetFeedStreamManager(stream_manager_);
        template_instance_->vis_window->SetPreviewTemplate(*tmpl);
        template_instance_->is_minimized = false;
    } else {
        std::string title = "LF Live Renderer - Template: " + tmpl->name;
        SDL_SetWindowTitle(template_instance_->sdl_window, title.c_str());

        int cur_w = 0, cur_h = 0;
        SDL_GetWindowSize(template_instance_->sdl_window, &cur_w, &cur_h);
        WindowConfig cfg = template_instance_->vis_window->GetConfig();
        cfg.title = tmpl->name;
        if (cur_w > 0 && cur_h > 0) {
            cfg.rect[2] = cur_w;
            cfg.rect[3] = cur_h;
        }
        cfg.aspect_ratio = tmpl->aspect_ratio;
        template_instance_->vis_window->SetConfig(cfg);
        template_instance_->vis_window->SetPreviewTemplate(*tmpl);
        EnforceInstanceAspectRatio(
            *template_instance_, static_cast<size_t>(-1));
        SDL_ShowWindow(template_instance_->sdl_window);
    }
}

namespace {

bool DispatchEditorInteraction(
    UIEditorInteraction& interaction,
    UIEditorWindow& editor_window,
    const SDL_Event& event,
    int win_w,
    int win_h,
    std::vector<ElementConfig>& elements,
    std::vector<int>& selected_indices,
    int& primary_index,
    float ref_w,
    float ref_h) {
    const bool was_dragging = (interaction.GetDragMode() != DragMode::None);
    if (!was_dragging && event.type == SDL_MOUSEBUTTONDOWN) {
        editor_window.BeginInteractionEdit();
    }
    const bool handled = interaction.HandleSdlEvent(
        event,
        win_w,
        win_h,
        elements,
        selected_indices,
        primary_index,
        ref_w,
        ref_h);
    const bool is_dragging = (interaction.GetDragMode() != DragMode::None);
    if (!is_dragging && editor_window.IsInteractionEditActive()) {
        editor_window.EndInteractionEdit();
    }
    return handled;
}

}  // namespace

bool WindowManager::HandleEvent(
    const SDL_Event& event,
    bool is_editor_mode,
    UIEditorWindow* editor_window) {
    // 1. In UI Editor Mode, handle mouse interactions for active window or template
    if (is_editor_mode && editor_window) {
        if (editor_window->IsEditingTemplate() &&
            template_instance_ && template_instance_->sdl_window) {
            Uint32 tmpl_win_id =
                SDL_GetWindowID(template_instance_->sdl_window);
            Uint32 event_win_id = 0;
            if (event.type == SDL_MOUSEBUTTONDOWN ||
                event.type == SDL_MOUSEBUTTONUP) {
                event_win_id = event.button.windowID;
            } else if (event.type == SDL_MOUSEMOTION) {
                event_win_id = event.motion.windowID;
            }

            if (event_win_id == tmpl_win_id) {
                std::vector<int> sel_indices =
                    editor_window->GetSelectedElementIndices();
                int sel_idx = editor_window->GetSelectedElementIndex();
                int win_w = 0, win_h = 0;
                SDL_GetWindowSize(
                    template_instance_->sdl_window, &win_w, &win_h);
                if (win_w <= 0 || win_h <= 0) {
                    win_w = template_instance_->vis_window->GetWidth();
                    win_h = template_instance_->vis_window->GetHeight();
                }
                auto& elements = editor_window->GetActiveElements();
                const float ref_w = static_cast<float>(win_w);
                const float ref_h = static_cast<float>(win_h);

                bool handled = DispatchEditorInteraction(
                    editor_interaction_,
                    *editor_window,
                    event,
                    win_w,
                    win_h,
                    elements,
                    sel_indices,
                    sel_idx,
                    ref_w,
                    ref_h);
                if (handled) {
                    editor_window->SetSelectedElementIndices(
                        sel_indices, sel_idx);
                    if (TemplateConfig* tmpl =
                            editor_window->GetActiveTemplate()) {
                        template_instance_->vis_window->SetPreviewTemplate(
                            *tmpl);
                    }
                    return true;
                }
            }
        } else if (!editor_window->IsEditingTemplate()) {
            int active_idx = editor_window->GetActiveWindowIndex();
            if (active_idx >= 0 &&
                active_idx < static_cast<int>(instances_.size())) {
                auto& active_inst = instances_[active_idx];
                if (active_inst.sdl_window) {
                    Uint32 active_win_id =
                        SDL_GetWindowID(active_inst.sdl_window);
                    Uint32 event_win_id = 0;
                    if (event.type == SDL_MOUSEBUTTONDOWN ||
                        event.type == SDL_MOUSEBUTTONUP) {
                        event_win_id = event.button.windowID;
                    } else if (event.type == SDL_MOUSEMOTION) {
                        event_win_id = event.motion.windowID;
                    }

                    if (event_win_id == active_win_id) {
                        std::vector<int> sel_indices =
                            editor_window->GetSelectedElementIndices();
                        int sel_idx = editor_window->GetSelectedElementIndex();
                        int win_w = 0, win_h = 0;
                        SDL_GetWindowSize(
                            active_inst.sdl_window, &win_w, &win_h);
                        if (win_w <= 0 || win_h <= 0) {
                            win_w = active_inst.vis_window->GetWidth();
                            win_h = active_inst.vis_window->GetHeight();
                        }
                        auto& elements = editor_window->GetActiveElements();

                        bool handled = DispatchEditorInteraction(
                            editor_interaction_,
                            *editor_window,
                            event,
                            win_w,
                            win_h,
                            elements,
                            sel_indices,
                            sel_idx,
                            0.0f,
                            0.0f);
                        if (handled) {
                            editor_window->SetSelectedElementIndices(
                                sel_indices, sel_idx);
                            active_inst.vis_window->SetConfig(
                                ui_config_.windows[active_idx]);
                            return true;
                        }
                    }
                }
            }
        }
    }

    if (event.type != SDL_WINDOWEVENT) {
        return false;
    }

    // Handle template window events
    if (template_instance_ && template_instance_->sdl_window &&
        SDL_GetWindowID(template_instance_->sdl_window) ==
            event.window.windowID) {
        if (event.window.event == SDL_WINDOWEVENT_CLOSE) {
            if (editor_window) {
                editor_window->DoneWithTemplate();
            }
            SDL_HideWindow(template_instance_->sdl_window);
            return true;
        } else if (event.window.event == SDL_WINDOWEVENT_MOVED) {
            if (preferences_manager_) {
                preferences_manager_->CaptureWindow(
                    -1000, template_instance_->sdl_window);
            }
            return true;
        } else if (event.window.event == SDL_WINDOWEVENT_RESIZED ||
                   event.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) {
            const int prev_w = template_instance_->vis_window->GetWidth();
            const int prev_h = template_instance_->vis_window->GetHeight();
            const int new_w = event.window.data1;
            const int new_h = event.window.data2;
            const auto& cfg = template_instance_->vis_window->GetConfig();

            int target_w = new_w;
            int target_h = new_h;
            if (cfg.HasAspectRatio()) {
                const auto enforced = WindowConfig::ComputeAspectRatioSize(
                    new_w, new_h, cfg.aspect_ratio, prev_w, prev_h);
                target_w = enforced[0];
                target_h = enforced[1];
            }

            const bool needs_sdl_resize =
                cfg.HasAspectRatio() &&
                (target_w != new_w || target_h != new_h);
            ApplyWindowDimensions(
                *template_instance_,
                static_cast<size_t>(-1),
                target_w,
                target_h,
                needs_sdl_resize);

            if (preferences_manager_) {
                preferences_manager_->CaptureWindow(
                    -1000, template_instance_->sdl_window);
            }
            return true;
        }
    }

    for (size_t idx = 0; idx < instances_.size(); ++idx) {
        auto& inst = instances_[idx];
        if (!inst.sdl_window || SDL_GetWindowID(inst.sdl_window) != event.window.windowID) {
            continue;
        }

        switch (event.window.event) {
            case SDL_WINDOWEVENT_CLOSE:
                // Intercept close request and minimize window instead
                SDL_MinimizeWindow(inst.sdl_window);
                inst.is_minimized = true;
                return true;

            case SDL_WINDOWEVENT_MINIMIZED:
                inst.is_minimized = true;
                return true;

            case SDL_WINDOWEVENT_RESTORED:
                inst.is_minimized = false;
                EnforceInstanceAspectRatio(inst, idx);
                return true;

            case SDL_WINDOWEVENT_MOVED:
                if (!inst.is_minimized && preferences_manager_) {
                    preferences_manager_->CaptureWindow(inst.id, inst.sdl_window);
                }
                return true;

            case SDL_WINDOWEVENT_RESIZED:
            case SDL_WINDOWEVENT_SIZE_CHANGED: {
                const int prev_w = inst.vis_window->GetWidth();
                const int prev_h = inst.vis_window->GetHeight();
                const int new_w = event.window.data1;
                const int new_h = event.window.data2;
                const auto& cfg = inst.vis_window->GetConfig();

                int target_w = new_w;
                int target_h = new_h;
                if (cfg.HasAspectRatio()) {
                    const auto enforced = WindowConfig::ComputeAspectRatioSize(
                        new_w, new_h, cfg.aspect_ratio, prev_w, prev_h);
                    target_w = enforced[0];
                    target_h = enforced[1];
                }

                const bool needs_sdl_resize =
                    cfg.HasAspectRatio() &&
                    (target_w != new_w || target_h != new_h);
                ApplyWindowDimensions(
                    inst, idx, target_w, target_h, needs_sdl_resize);

                if (is_editor_mode && editor_window &&
                    !editor_window->IsEditingTemplate()) {
                    editor_window->UpdateWindowDimensions(
                        inst.id, target_w, target_h);
                }

                if (!inst.is_minimized && preferences_manager_) {
                    if (!needs_sdl_resize) {
                        preferences_manager_->CaptureWindow(
                            inst.id, inst.sdl_window);
                    } else {
                        int actual_w = 0;
                        int actual_h = 0;
                        SDL_GetWindowSize(
                            inst.sdl_window, &actual_w, &actual_h);
                        if (actual_w == target_w && actual_h == target_h) {
                            preferences_manager_->CaptureWindow(
                                inst.id, inst.sdl_window);
                        }
                    }
                }
                return true;
            }

            default:
                break;
        }
    }
    return false;
}

void WindowManager::SetVsyncEnabled(bool enabled) {
    vsync_enabled_ = enabled;
    const int interval = vsync_enabled_ ? 1 : 0;
    for (const auto& inst : instances_) {
        if (inst.sdl_window && inst.gl_context) {
            SDL_GL_MakeCurrent(inst.sdl_window, inst.gl_context);
            SDL_GL_SetSwapInterval(interval);
        }
    }
    if (template_instance_ && template_instance_->sdl_window &&
        template_instance_->gl_context) {
        SDL_GL_MakeCurrent(
            template_instance_->sdl_window, template_instance_->gl_context);
        SDL_GL_SetSwapInterval(interval);
    }
}

void WindowManager::RenderWindowBatch(
    WindowInstance& instance,
    const RenderBatch& batch,
    int64_t current_time_ms) {
    int w = 0;
    int h = 0;
    SDL_GL_GetDrawableSize(instance.sdl_window, &w, &h);
    glViewport(0, 0, w, h);

    const bool transparent_surface =
        instance.vis_window &&
        instance.vis_window->GetConfig().spout_support ==
            SpoutSupport::kTransparent;
    if (transparent_surface) {
        glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    } else {
        glClearColor(
            batch.background_color[0],
            batch.background_color[1],
            batch.background_color[2],
            batch.background_color[3]);
    }
    glClear(GL_COLOR_BUFFER_BIT);

    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    const double ortho_w = (batch.window_width > 0)
                               ? static_cast<double>(batch.window_width)
                               : static_cast<double>(w);
    const double ortho_h = (batch.window_height > 0)
                               ? static_cast<double>(batch.window_height)
                               : static_cast<double>(h);
    glOrtho(0.0, ortho_w, ortho_h, 0.0, -1.0, 1.0);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();

    glEnable(GL_BLEND);
    if (transparent_surface) {
        using PFNGLBLENDFUNCSEPARATEPROC = void (APIENTRY*)(
            GLenum sfactorRGB,
            GLenum dfactorRGB,
            GLenum sfactorAlpha,
            GLenum dfactorAlpha);
        static auto gl_blend_func_separate =
            reinterpret_cast<PFNGLBLENDFUNCSEPARATEPROC>(
                SDL_GL_GetProcAddress("glBlendFuncSeparate"));
        if (gl_blend_func_separate) {
            gl_blend_func_separate(
                GL_SRC_ALPHA,
                GL_ONE_MINUS_SRC_ALPHA,
                GL_ONE,
                GL_ONE_MINUS_SRC_ALPHA);
        } else {
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        }
    } else {
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    }

    if (font_renderer_) {
        font_renderer_->SetDefaultFont(ui_config_.default_font);
    }

    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_TEXTURE_2D);

    for (const auto& cmd : batch.commands) {
        bool scissor_active = false;
        if (cmd.clip_to_container &&
            cmd.container_rect[2] > 0.0f &&
            cmd.container_rect[3] > 0.0f) {
            const double scale_x = static_cast<double>(w) / ortho_w;
            const double scale_y = static_cast<double>(h) / ortho_h;
            const int sx = static_cast<int>(cmd.container_rect[0] * scale_x);
            const int sy = static_cast<int>(
                (ortho_h - (cmd.container_rect[1] + cmd.container_rect[3])) * scale_y);
            const int sw = static_cast<int>(cmd.container_rect[2] * scale_x);
            const int sh = static_cast<int>(cmd.container_rect[3] * scale_y);

            if (sw > 0 && sh > 0) {
                glEnable(GL_SCISSOR_TEST);
                glScissor(sx, sy, sw, sh);
                scissor_active = true;
            }
        }

        if (cmd.type == RenderCommand::Type::SolidQuad) {
            RenderGeometry::DrawSolidQuad(
                cmd.pixel_rect, cmd.color_rgba, cmd.corner_radius);
        } else if (cmd.type == RenderCommand::Type::Text) {
            if (font_renderer_) {
                font_renderer_->RenderText(cmd, current_time_ms);
            }
        } else if (cmd.type == RenderCommand::Type::Border) {
            RenderGeometry::DrawBorder(
                cmd.pixel_rect,
                cmd.color_rgba,
                cmd.border_thickness_px,
                cmd.border_hardness,
                cmd.corner_radius);
        } else if (cmd.type == RenderCommand::Type::Arc) {
            RenderGeometry::DrawArc(
                cmd.pixel_rect,
                cmd.color_rgba,
                cmd.arc_start_deg,
                cmd.arc_end_deg,
                cmd.arc_thickness_px);
        } else if (cmd.type == RenderCommand::Type::TexturedQuad) {
            if (cmd.is_feed) {
                RenderFeedQuad(cmd);
            } else if (cmd.is_movie && movie_manager_) {
                movie_manager_->RenderMovieQuad(cmd, current_time_ms);
            } else if (texture_manager_) {
                texture_manager_->RenderTexturedQuad(cmd);
            }
        }

        if (scissor_active) {
            glDisable(GL_SCISSOR_TEST);
        }
    }

    if (instance.spout_output && instance.vis_window) {
        const auto& cfg = instance.vis_window->GetConfig();
        if (cfg.spout_support != SpoutSupport::kNone && cfg.spout_enabled) {
            instance.spout_output->SendFrame(
                true,
                SpoutOutput::ResolveSenderName(cfg),
                w,
                h);
        } else if (instance.spout_output->IsActive()) {
            instance.spout_output->Release();
        }
    }

    SDL_GL_SwapWindow(instance.sdl_window);
}

void WindowManager::RenderAllWindows(
    const GameStateSnapshot& state,
    bool is_editor_mode,
    int active_editor_window_index,
    int active_editor_template_id,
    int selected_element_index,
    int active_editor_scene_id,
    const std::vector<int>& selected_element_indices) {
    std::vector<int> highlight_indices = selected_element_indices;
    if (highlight_indices.empty() && selected_element_index >= 0) {
        highlight_indices.push_back(selected_element_index);
    }
    const auto now_steady =
        std::chrono::steady_clock::now().time_since_epoch();
    const int64_t now_ms =
        std::chrono::duration_cast<std::chrono::milliseconds>(
            now_steady).count();

    if (is_editor_mode && active_editor_template_id >= 0) {
        const TemplateConfig* tmpl = nullptr;
        for (const auto& t : ui_config_.templates) {
            if (t.id == active_editor_template_id) {
                tmpl = &t;
                break;
            }
        }

        if (tmpl) {
            SyncTemplateWindow(active_editor_template_id, tmpl);
            if (template_instance_ && template_instance_->sdl_window) {
                WindowConfig cfg =
                    template_instance_->vis_window->GetConfig();
                cfg.aspect_ratio = tmpl->aspect_ratio;
                template_instance_->vis_window->SetConfig(cfg);
                template_instance_->vis_window->SetPreviewTemplate(*tmpl);
                EnforceInstanceAspectRatio(
                    *template_instance_, static_cast<size_t>(-1));

                SDL_GLContext ctx = template_instance_->gl_context
                                        ? template_instance_->gl_context
                                        : shared_gl_context_;
                if (ctx) {
                    SDL_GL_MakeCurrent(template_instance_->sdl_window, ctx);
                    RenderBatch batch =
                        template_instance_->vis_window->GenerateBatch(
                            state, now_ms, highlight_indices);
                    RenderWindowBatch(*template_instance_, batch, now_ms);
                }
            }
        }
    } else if (template_instance_ && template_instance_->sdl_window) {
        SDL_HideWindow(template_instance_->sdl_window);
    }

    for (size_t i = 0; i < instances_.size(); ++i) {
        auto& inst = instances_[i];
        if (!inst.sdl_window) continue;

        Uint32 flags = SDL_GetWindowFlags(inst.sdl_window);
        bool minimized =
            inst.is_minimized || ((flags & SDL_WINDOW_MINIMIZED) != 0);

        // In UI Editor Mode, only one window is shown at a time
        if (is_editor_mode) {
            if (static_cast<int>(i) != active_editor_window_index) {
                SDL_HideWindow(inst.sdl_window);
                continue;
            }
            if (!minimized) {
                SDL_ShowWindow(inst.sdl_window);
            }

            // Sync config in editor mode to reflect live property edits
            if (i < ui_config_.windows.size()) {
                const int prev_w = inst.vis_window->GetWidth();
                const int prev_h = inst.vis_window->GetHeight();
                WindowConfig cfg = ui_config_.windows[i];
                if (active_editor_scene_id >= 0) {
                    cfg.scene_id = active_editor_scene_id;
                }
                inst.vis_window->SetConfig(cfg);
                if (prev_w > 0 && prev_h > 0) {
                    inst.vis_window->SetDimensions(prev_w, prev_h);
                }
                EnforceInstanceAspectRatio(inst, i);
            }
        } else {
            // Normal mode: show window if it was hidden, but don't unminimize
            if (!minimized && (flags & SDL_WINDOW_HIDDEN)) {
                SDL_ShowWindow(inst.sdl_window);
            }
        }

        if (minimized) {
            continue;
        }

        SDL_GLContext ctx =
            inst.gl_context ? inst.gl_context : shared_gl_context_;
        if (ctx) {
            SDL_GL_MakeCurrent(inst.sdl_window, ctx);
            const std::vector<int> empty_highlights;
            const std::vector<int>& highlight_elems =
                (is_editor_mode &&
                 active_editor_template_id < 0 &&
                 static_cast<int>(i) == active_editor_window_index)
                    ? highlight_indices
                    : empty_highlights;
            RenderBatch batch =
                inst.vis_window->GenerateBatch(state, now_ms, highlight_elems);
            RenderWindowBatch(inst, batch, now_ms);
        }
    }
}

#ifdef _WIN32
void SDLCALL WindowManager::WindowsMessageHook(
    void* /*userdata*/,
    void* hWnd,
    unsigned int message,
    Uint64 wParam,
    Sint64 lParam) {
    if (message != WM_SIZING) return;
    std::lock_guard<std::mutex> lock(g_hook_mutex);
    for (WindowManager* mgr : g_hook_managers) {
        if (mgr) {
            mgr->HandleWindowsSizing(hWnd, message, wParam, lParam);
        }
    }
}

void WindowManager::HandleWindowsSizing(
    void* hwnd,
    unsigned int message,
    Uint64 wParam,
    Sint64 lParam) {
    if (message != WM_SIZING || !hwnd || !lParam) return;

    WindowInstance* match = nullptr;
    for (auto& inst : instances_) {
        if (inst.native_hwnd == hwnd) {
            match = &inst;
            break;
        }
    }
    if (!match || !match->vis_window) return;

    const auto& cfg = match->vis_window->GetConfig();
    if (!cfg.HasAspectRatio()) return;

    HWND native_hwnd = static_cast<HWND>(hwnd);
    RECT wr{};
    RECT cr{};
    if (!GetWindowRect(native_hwnd, &wr) || !GetClientRect(native_hwnd, &cr)) {
        return;
    }

    const int nc_w = (wr.right - wr.left) - (cr.right - cr.left);
    const int nc_h = (wr.bottom - wr.top) - (cr.bottom - cr.top);

    RECT* rect = reinterpret_cast<RECT*>(lParam);
    constexpr int kMinWindowDim = 100;
    int cw = std::max(kMinWindowDim, static_cast<int>((rect->right - rect->left) - nc_w));
    int ch = std::max(kMinWindowDim, static_cast<int>((rect->bottom - rect->top) - nc_h));

    const double ratio =
        static_cast<double>(cfg.aspect_ratio[0]) /
        static_cast<double>(cfg.aspect_ratio[1]);

    if (wParam == WMSZ_LEFT || wParam == WMSZ_RIGHT) {
        ch = static_cast<int>(std::lround(cw / ratio));
        if (ch < kMinWindowDim) {
            ch = kMinWindowDim;
            cw = std::max(
                kMinWindowDim, static_cast<int>(std::lround(ch * ratio)));
        }
        if (wParam == WMSZ_LEFT) {
            rect->left = rect->right - (cw + nc_w);
        } else {
            rect->right = rect->left + (cw + nc_w);
        }
        rect->bottom = rect->top + (ch + nc_h);
        return;
    }

    if (wParam == WMSZ_TOP || wParam == WMSZ_BOTTOM) {
        cw = static_cast<int>(std::lround(ch * ratio));
        if (cw < kMinWindowDim) {
            cw = kMinWindowDim;
            ch = std::max(
                kMinWindowDim, static_cast<int>(std::lround(cw / ratio)));
        }
        if (wParam == WMSZ_TOP) {
            rect->top = rect->bottom - (ch + nc_h);
        } else {
            rect->bottom = rect->top + (ch + nc_h);
        }
        rect->right = rect->left + (cw + nc_w);
        return;
    }

    // Corner sizing: drive from width and anchor opposite corner.
    ch = static_cast<int>(std::lround(cw / ratio));
    if (ch < kMinWindowDim) {
        ch = kMinWindowDim;
        cw = std::max(
            kMinWindowDim, static_cast<int>(std::lround(ch * ratio)));
    }
    if (wParam == WMSZ_TOPLEFT || wParam == WMSZ_BOTTOMLEFT) {
        rect->left = rect->right - (cw + nc_w);
    } else {
        rect->right = rect->left + (cw + nc_w);
    }
    if (wParam == WMSZ_TOPLEFT || wParam == WMSZ_TOPRIGHT) {
        rect->top = rect->bottom - (ch + nc_h);
    } else {
        rect->bottom = rect->top + (ch + nc_h);
    }
}
#endif

}  // namespace live_renderer
