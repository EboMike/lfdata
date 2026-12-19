/**
 * @file feed_manager_window.cpp
 * @brief Implementation of FeedManagerWindow.
 */

#include "live_renderer/windows/feed_manager_window.hpp"

#include "live_renderer/widgets/file_dialog.hpp"
#include "live_renderer/windows/main_control_window.hpp"

#include <SDL_opengl.h>
#include <filesystem>
#include <imgui.h>
#include <imgui_impl_opengl3.h>
#include <imgui_impl_sdl2.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace live_renderer {

namespace {

constexpr int kDefaultWindowWidth = 720;
constexpr int kDefaultWindowHeight = 520;
constexpr float kCellAspectHeight = 9.0f / 16.0f;
constexpr float kCellNameHeight = 24.0f;
constexpr float kCellDropdownPadding = 8.0f;

template <typename Callback>
void ForEachFeedNamedElement(UIConfig& ui_config, Callback&& cb) {
    for (auto& scene : ui_config.scenes) {
        for (auto& el : scene.elements) {
            if (el.type == "feed" || el.type == "player_hud") {
                cb(el);
            }
        }
    }
    for (auto& tpl : ui_config.templates) {
        for (auto& el : tpl.elements) {
            if (el.type == "feed" || el.type == "player_hud") {
                cb(el);
            }
        }
    }
}

template <typename Callback>
void ForEachFeedElement(UIConfig& ui_config, Callback&& cb) {
    for (auto& scene : ui_config.scenes) {
        for (auto& el : scene.elements) {
            if (el.type == "feed") {
                cb(el);
            }
        }
    }
    for (auto& tpl : ui_config.templates) {
        for (auto& el : tpl.elements) {
            if (el.type == "feed") {
                cb(el);
            }
        }
    }
}

template <typename Callback>
void ForEachFeedElement(const UIConfig& ui_config, Callback&& cb) {
    for (const auto& scene : ui_config.scenes) {
        for (const auto& el : scene.elements) {
            if (el.type == "feed") {
                cb(el);
            }
        }
    }
    for (const auto& tpl : ui_config.templates) {
        for (const auto& el : tpl.elements) {
            if (el.type == "feed") {
                cb(el);
            }
        }
    }
}

std::string TrimCopy(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && (s[start] == ' ' || s[start] == '\t')) {
        ++start;
    }
    size_t end = s.size();
    while (end > start && (s[end - 1] == ' ' || s[end - 1] == '\t')) {
        --end;
    }
    return s.substr(start, end - start);
}

}  // namespace

FeedManagerWindow::FeedManagerWindow(
    std::vector<FeedConfig>& feeds,
    FeedReaderFactory reader_factory,
    UIConfig* ui_config)
    : feeds_(feeds),
      reader_factory_(std::move(reader_factory)),
      ui_config_(ui_config) {
    EnsureLatencyMeter();
    SyncFeedsFromConfig();
}

FeedManagerWindow::~FeedManagerWindow() {
    Close();
}

void FeedManagerWindow::SetCallbacks(Callbacks callbacks) {
    callbacks_ = std::move(callbacks);
}

void FeedManagerWindow::SetReaderFactory(FeedReaderFactory factory) {
    reader_factory_ = std::move(factory);
    if (feed_latency_meter_) {
        feed_latency_meter_->SetFeedReaderFactory(reader_factory_);
    }
}

void FeedManagerWindow::SetLatencyBeepCallback(
    LatencyMeterWindow::BeepCallback callback) {
    latency_beep_callback_ = std::move(callback);
    if (feed_latency_meter_) {
        feed_latency_meter_->SetBeepCallback(latency_beep_callback_);
    }
}

void FeedManagerWindow::EnsureLatencyMeter() {
    if (feed_latency_meter_) {
        return;
    }
    feed_latency_meter_ = std::make_unique<LatencyMeterWindow>(
        latency_beep_callback_, reader_factory_);
    feed_latency_meter_->SetCallbacks({
        .on_latency_changed = [this](int64_t new_latency_ms) {
            if (show_feed_dialog_) {
                SetDialogLatencyMs(new_latency_ms);
            }
        }
    });
}

void FeedManagerWindow::SetUIConfig(UIConfig* ui_config) {
    ui_config_ = ui_config;
}

void FeedManagerWindow::SetFeedStreamManager(FeedStreamManager* stream_manager) {
    stream_manager_ = stream_manager;
}

void FeedManagerWindow::SetSearchDirectories(std::vector<std::string> dirs) {
    search_dirs_ = std::move(dirs);
}

void FeedManagerWindow::SetSoundMixes(std::vector<SoundMixConfig>* sound_mixes) {
    sound_mixes_ = sound_mixes;
}

void FeedManagerWindow::SetAudioMixer(AudioMixer* audio_mixer) {
    audio_mixer_ = audio_mixer;
}

std::shared_ptr<IFeedReader> FeedManagerWindow::GetReaderForIndex(
    size_t index) const {
    if (stream_manager_ && index < feeds_.size()) {
        return stream_manager_->GetReader(feeds_[index].name);
    }
    if (index < runtimes_.size()) {
        return runtimes_[index].reader;
    }
    return nullptr;
}

std::unique_ptr<IFeedReader> FeedManagerWindow::CreateReader() const {
    if (reader_factory_) {
        return reader_factory_();
    }
    return std::make_unique<RtspFeedReader>();
}

int FeedManagerWindow::ComputeGridColumns(float available_width) {
    if (available_width <= 0.0f) {
        return 1;
    }
    return std::max(1, static_cast<int>(std::floor(available_width / kMinColumnWidth)));
}

void FeedManagerWindow::SyncFeedsFromConfig() {
    StopAllFeeds();
    runtimes_.clear();
    runtimes_.resize(feeds_.size());
    if (is_open_) {
        StartAllFeeds();
    }
}

void FeedManagerWindow::StartAllFeeds() {
    if (runtimes_.size() != feeds_.size()) {
        runtimes_.resize(feeds_.size());
    }
    if (stream_manager_) {
        return;
    }
    for (size_t i = 0; i < feeds_.size(); ++i) {
        if (!runtimes_[i].reader) {
            runtimes_[i].reader = CreateReader();
        }
        if (runtimes_[i].reader && !feeds_[i].url.empty()) {
            runtimes_[i].reader->Open(
                RtspFeedReader::ResolveFeedSource(feeds_[i].url, search_dirs_));
        }
    }
}

void FeedManagerWindow::StopAllFeeds() {
    if (dialog_preview_reader_) {
        if (!dialog_preview_is_shared_) {
            dialog_preview_reader_->Close();
        }
        dialog_preview_reader_.reset();
        dialog_preview_is_shared_ = false;
    }
    for (auto& rt : runtimes_) {
        if (!stream_manager_ && rt.reader) {
            rt.reader->Close();
        }
        ReleaseRuntimeTexture(rt);
    }
}

void FeedManagerWindow::ReleaseRuntimeTexture(FeedRuntime& rt) {
    if (rt.gl_texture_id != 0 && gl_context_ && sdl_window_) {
        SDL_GL_MakeCurrent(sdl_window_, gl_context_);
        GLuint tex = static_cast<GLuint>(rt.gl_texture_id);
        glDeleteTextures(1, &tex);
    }
    rt.gl_texture_id = 0;
    rt.tex_width = 0;
    rt.tex_height = 0;
    rt.uploaded_seq = 0;
}

void FeedManagerWindow::UploadLatestTextureIfNeeded(size_t index) {
    if (index >= runtimes_.size()) return;
    FeedRuntime& rt = runtimes_[index];
    std::shared_ptr<IFeedReader> reader = GetReaderForIndex(index);
    if (!reader) return;

    int w = 0;
    int h = 0;
    uint64_t seq = rt.uploaded_seq;
    if (!reader->CopyLatestFrameRgba(rt.scratch_rgba, w, h, seq)) {
        return;
    }
    if (w <= 0 || h <= 0 || rt.scratch_rgba.empty()) {
        return;
    }
    const int cpid = feeds_[index].color_profile_id;
    if (cpid >= 0) {
        auto lut_it = color_profile_luts_.find(cpid);
        if (lut_it != color_profile_luts_.end()) {
            lut_it->second.ApplyRgba(rt.scratch_rgba);
        }
    }

    if (rt.gl_texture_id == 0) {
        GLuint tex = 0;
        glGenTextures(1, &tex);
        rt.gl_texture_id = static_cast<unsigned int>(tex);
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    } else {
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(rt.gl_texture_id));
    }

    if (rt.tex_width != w || rt.tex_height != h) {
        glTexImage2D(
            GL_TEXTURE_2D,
            0,
            GL_RGBA,
            w,
            h,
            0,
            GL_RGBA,
            GL_UNSIGNED_BYTE,
            rt.scratch_rgba.data());
        rt.tex_width = w;
        rt.tex_height = h;
    } else {
        glTexSubImage2D(
            GL_TEXTURE_2D,
            0,
            0,
            0,
            w,
            h,
            GL_RGBA,
            GL_UNSIGNED_BYTE,
            rt.scratch_rgba.data());
    }
    glBindTexture(GL_TEXTURE_2D, 0);
    rt.uploaded_seq = seq;
}

bool FeedManagerWindow::Open() {
    if (is_open_) {
        if (sdl_window_) {
            SDL_RaiseWindow(sdl_window_);
        }
        return true;
    }

    SDL_WindowFlags flags = static_cast<SDL_WindowFlags>(
        SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
    sdl_window_ = SDL_CreateWindow(
        "LF Live Renderer - Feed Manager",
        SDL_WINDOWPOS_CENTERED,
        SDL_WINDOWPOS_CENTERED,
        kDefaultWindowWidth,
        kDefaultWindowHeight,
        flags);
    if (!sdl_window_) {
        return false;
    }

    sdl_window_id_ = SDL_GetWindowID(sdl_window_);
    gl_context_ = SDL_GL_CreateContext(sdl_window_);
    if (!gl_context_) {
        SDL_DestroyWindow(sdl_window_);
        sdl_window_ = nullptr;
        sdl_window_id_ = 0;
        return false;
    }

    SDL_GL_MakeCurrent(sdl_window_, gl_context_);
    SDL_GL_SetSwapInterval(1);

    ImGuiContext* prev_ctx = ImGui::GetCurrentContext();
    imgui_context_ = ImGui::CreateContext();
    ImGui::SetCurrentContext(imgui_context_);
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.IniFilename = nullptr;
    ImGui::StyleColorsDark();
    ImGui_ImplSDL2_InitForOpenGL(sdl_window_, gl_context_);
    ImGui_ImplOpenGL3_Init("#version 330");
    ImGui::SetCurrentContext(prev_ctx);

    is_open_ = true;
    StartAllFeeds();
    return true;
}

void FeedManagerWindow::Close() {
    CloseFeedDialogInternal();
    StopAllFeeds();
    is_open_ = false;

    if (imgui_context_) {
        ImGuiContext* prev_ctx = ImGui::GetCurrentContext();
        ImGui::SetCurrentContext(imgui_context_);
        if (gl_context_ && sdl_window_) {
            SDL_GL_MakeCurrent(sdl_window_, gl_context_);
        }
        ImGui_ImplOpenGL3_Shutdown();
        ImGui_ImplSDL2_Shutdown();
        ImGui::DestroyContext(imgui_context_);
        imgui_context_ = nullptr;
        if (prev_ctx != imgui_context_) {
            ImGui::SetCurrentContext(prev_ctx);
        }
    }

    if (gl_context_) {
        SDL_GL_DeleteContext(gl_context_);
        gl_context_ = nullptr;
    }
    if (sdl_window_) {
        SDL_DestroyWindow(sdl_window_);
        sdl_window_ = nullptr;
    }
    sdl_window_id_ = 0;
}

bool FeedManagerWindow::HandleEvent(const SDL_Event& event) {
    if (feed_latency_meter_ && feed_latency_meter_->HandleEvent(event)) {
        return true;
    }
    if (!is_open_ || !sdl_window_) {
        return false;
    }

    if (event.type == SDL_WINDOWEVENT &&
        event.window.windowID == sdl_window_id_ &&
        event.window.event == SDL_WINDOWEVENT_CLOSE) {
        Close();
        return true;
    }

    bool belongs_to_window = false;
    if (event.type == SDL_WINDOWEVENT && event.window.windowID == sdl_window_id_) {
        belongs_to_window = true;
    } else if (event.type == SDL_MOUSEMOTION && event.motion.windowID == sdl_window_id_) {
        belongs_to_window = true;
    } else if ((event.type == SDL_MOUSEBUTTONDOWN || event.type == SDL_MOUSEBUTTONUP) &&
               event.button.windowID == sdl_window_id_) {
        belongs_to_window = true;
    } else if (event.type == SDL_MOUSEWHEEL && event.wheel.windowID == sdl_window_id_) {
        belongs_to_window = true;
    } else if ((event.type == SDL_KEYDOWN || event.type == SDL_KEYUP) &&
               event.key.windowID == sdl_window_id_) {
        belongs_to_window = true;
    } else if (event.type == SDL_TEXTINPUT && event.text.windowID == sdl_window_id_) {
        belongs_to_window = true;
    }

    if (belongs_to_window && imgui_context_) {
        ImGuiContext* prev_ctx = ImGui::GetCurrentContext();
        ImGui::SetCurrentContext(imgui_context_);
        ImGui_ImplSDL2_ProcessEvent(&event);
        ImGui::SetCurrentContext(prev_ctx);
        return true;
    }

    return false;
}

void FeedManagerWindow::Render() {
    if (!is_open_ || !sdl_window_ || !gl_context_ || !imgui_context_) {
        return;
    }

    SDL_GL_MakeCurrent(sdl_window_, gl_context_);
    ImGuiContext* prev_ctx = ImGui::GetCurrentContext();
    ImGui::SetCurrentContext(imgui_context_);

    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplSDL2_NewFrame();
    ImGui::NewFrame();

    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->WorkPos);
    ImGui::SetNextWindowSize(viewport->WorkSize);

    constexpr ImGuiWindowFlags kWindowFlags =
        ImGuiWindowFlags_NoDecoration |
        ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoSavedSettings;

    if (ImGui::Begin("Feed Manager", nullptr, kWindowFlags)) {
        RenderGridContents();
        RenderFeedDialog();
        RenderSoundMixDialog();
    }
    ImGui::End();

    ImGui::Render();
    int display_w = 0;
    int display_h = 0;
    SDL_GL_GetDrawableSize(sdl_window_, &display_w, &display_h);
    glViewport(0, 0, display_w, display_h);
    glClearColor(0.08f, 0.09f, 0.11f, 1.00f);
    glClear(GL_COLOR_BUFFER_BIT);
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    SDL_GL_SwapWindow(sdl_window_);

    ImGui::SetCurrentContext(prev_ctx);

    if (feed_latency_meter_) {
        feed_latency_meter_->Render();
    }
}

void FeedManagerWindow::RenderGridContents() {
    const float button_height = 36.0f;
    const float footer_reserve = button_height + ImGui::GetStyle().ItemSpacing.y * 2.0f;
    const float grid_height = std::max(100.0f, ImGui::GetContentRegionAvail().y - footer_reserve);

    ImGui::BeginChild("##FeedGridScroll", ImVec2(0.0f, grid_height), false);

    const float avail_w = ImGui::GetContentRegionAvail().x;
    const int columns = ComputeGridColumns(avail_w);
    const float spacing_x = ImGui::GetStyle().ItemSpacing.x;
    const float col_w = std::max(
        kMinColumnWidth,
        (avail_w - spacing_x * static_cast<float>(columns - 1)) /
            static_cast<float>(columns));
    const float video_h = col_w * kCellAspectHeight;
    const float dropdown_row_h = ImGui::GetFrameHeight() + kCellDropdownPadding;
    const float slider_row_h = ImGui::GetFrameHeight() + kCellDropdownPadding;
    const float cell_h =
        video_h + kCellNameHeight + dropdown_row_h + slider_row_h;
    const std::vector<std::string> container_names = GetFeedContainerNames();

    if (feeds_.empty()) {
        const char* empty_msg = "No feeds configured. Click 'Add new feed' below.";
        const ImVec2 text_sz = ImGui::CalcTextSize(empty_msg);
        ImGui::SetCursorPosX(std::max(0.0f, (avail_w - text_sz.x) * 0.5f));
        ImGui::SetCursorPosY(std::max(0.0f, (grid_height - text_sz.y) * 0.5f));
        ImGui::TextDisabled("%s", empty_msg);
    } else if (ImGui::BeginTable("##FeedGridTable", columns, ImGuiTableFlags_None)) {
        for (size_t i = 0; i < feeds_.size(); ++i) {
            ImGui::TableNextColumn();
            ImGui::PushID(static_cast<int>(i));

            if (i < runtimes_.size()) {
                UploadLatestTextureIfNeeded(i);
            }

            const ImVec2 cell_pos = ImGui::GetCursorScreenPos();
            if (ImGui::InvisibleButton(
                    "##FeedCellBtn", ImVec2(col_w, video_h + kCellNameHeight))) {
                OpenEditFeedDialog(i);
            }

            ImDrawList* draw_list = ImGui::GetWindowDrawList();
            const bool hovered = ImGui::IsItemHovered();
            const ImU32 bg_col = hovered
                ? IM_COL32(42, 46, 56, 255)
                : IM_COL32(28, 31, 38, 255);
            const ImU32 border_col = hovered
                ? IM_COL32(110, 155, 230, 255)
                : IM_COL32(65, 70, 82, 255);
            const ImVec2 cell_max(cell_pos.x + col_w, cell_pos.y + cell_h);
            draw_list->AddRectFilled(cell_pos, cell_max, bg_col, 4.0f);
            draw_list->AddRect(cell_pos, cell_max, border_col, 4.0f, 0, 1.5f);

            const float pad = 4.0f;
            const ImVec2 vid_min(cell_pos.x + pad, cell_pos.y + pad);
            const ImVec2 vid_max(cell_pos.x + col_w - pad, cell_pos.y + video_h);
            const float box_w = vid_max.x - vid_min.x;
            const float box_h = vid_max.y - vid_min.y;

            if (i < runtimes_.size() && runtimes_[i].gl_texture_id != 0 &&
                runtimes_[i].tex_width > 0 && runtimes_[i].tex_height > 0) {
                const float src_aspect =
                    static_cast<float>(runtimes_[i].tex_width) /
                    static_cast<float>(runtimes_[i].tex_height);
                const float dst_aspect = box_w / box_h;
                float draw_w = box_w;
                float draw_h = box_h;
                if (src_aspect > dst_aspect) {
                    draw_h = box_w / src_aspect;
                } else {
                    draw_w = box_h * src_aspect;
                }
                const float ox = vid_min.x + (box_w - draw_w) * 0.5f;
                const float oy = vid_min.y + (box_h - draw_h) * 0.5f;
                draw_list->AddImage(
                    static_cast<ImTextureID>(static_cast<intptr_t>(runtimes_[i].gl_texture_id)),
                    ImVec2(ox, oy),
                    ImVec2(ox + draw_w, oy + draw_h));
            } else {
                draw_list->AddRectFilled(vid_min, vid_max, IM_COL32(15, 17, 21, 255));
                std::string status_str = "Disconnected";
                ImU32 status_col = IM_COL32(160, 165, 175, 255);
                std::shared_ptr<IFeedReader> reader = GetReaderForIndex(i);
                if (reader) {
                    const FeedConnectionState st = reader->GetState();
                    if (st == FeedConnectionState::kConnecting) {
                        status_str = "Connecting...";
                        status_col = IM_COL32(220, 195, 90, 255);
                    } else if (st == FeedConnectionState::kError) {
                        status_str = "Connection Error";
                        status_col = IM_COL32(235, 90, 80, 255);
                    }
                }
                const ImVec2 st_sz = ImGui::CalcTextSize(status_str.c_str());
                draw_list->AddText(
                    ImVec2(
                        vid_min.x + (box_w - st_sz.x) * 0.5f,
                        vid_min.y + (box_h - st_sz.y) * 0.5f),
                    status_col,
                    status_str.c_str());
            }

            const std::string& label = feeds_[i].name.empty() ? feeds_[i].url : feeds_[i].name;
            const ImVec2 lbl_sz = ImGui::CalcTextSize(label.c_str());
            const float lbl_x = cell_pos.x + std::max(4.0f, (col_w - lbl_sz.x) * 0.5f);
            const float lbl_y = cell_pos.y + video_h +
                (kCellNameHeight - lbl_sz.y) * 0.5f;
            draw_list->AddText(
                ImVec2(lbl_x, lbl_y),
                IM_COL32(235, 238, 245, 255),
                label.c_str());

            const std::string assigned_container = GetAssignedContainerForFeed(i);
            const std::string preview = assigned_container.empty()
                ? "(None)"
                : assigned_container;
            const float combo_pad = 8.0f;
            ImGui::SetCursorScreenPos(ImVec2(
                cell_pos.x + combo_pad,
                cell_pos.y + video_h + kCellNameHeight + 2.0f));
            ImGui::SetNextItemWidth(std::max(40.0f, col_w - combo_pad * 2.0f));
            if (ImGui::BeginCombo("##FeedContainer", preview.c_str())) {
                const bool none_selected = assigned_container.empty();
                if (ImGui::Selectable("(None)", none_selected)) {
                    AssignFeedToContainer(i, "");
                }
                if (none_selected) {
                    ImGui::SetItemDefaultFocus();
                }

                for (size_t c = 0; c < container_names.size(); ++c) {
                    const bool is_selected = (assigned_container == container_names[c]);
                    if (ImGui::Selectable(container_names[c].c_str(), is_selected)) {
                        AssignFeedToContainer(i, container_names[c]);
                    }
                    if (is_selected) {
                        ImGui::SetItemDefaultFocus();
                    }
                }
                ImGui::EndCombo();
            }

            float feed_vol = GetFeedVolume(i);
            ImGui::SetCursorScreenPos(ImVec2(
                cell_pos.x + combo_pad,
                cell_pos.y + video_h + kCellNameHeight + dropdown_row_h +
                    2.0f));
            ImGui::SetNextItemWidth(std::max(40.0f, col_w - combo_pad * 2.0f));
            if (ImGui::SliderFloat(
                    "##FeedVolume", &feed_vol, 0.0f, 1.0f, "Volume: %.2f")) {
                SetFeedVolume(i, feed_vol);
            }
            if (ImGui::IsItemDeactivatedAfterEdit() &&
                callbacks_.on_feeds_changed) {
                callbacks_.on_feeds_changed(feeds_);
            }

            ImGui::SetCursorScreenPos(ImVec2(cell_pos.x, cell_pos.y + cell_h));
            ImGui::Dummy(ImVec2(col_w, 0.0f));

            ImGui::PopID();
        }
        ImGui::EndTable();
    }

    ImGui::EndChild();

    ImGui::Spacing();
    const float footer_avail = ImGui::GetContentRegionAvail().x;
    const float half_w = std::max(
        80.0f, (footer_avail - ImGui::GetStyle().ItemSpacing.x) * 0.5f);
    if (ImGui::Button("Add new feed", ImVec2(half_w, button_height))) {
        OpenAddFeedDialog();
    }
    ImGui::SameLine();
    if (ImGui::Button(
            "Save/Update Sound Mix", ImVec2(half_w, button_height))) {
        OpenSaveSoundMixDialog();
    }
}

void FeedManagerWindow::RenderFeedDialog() {
    if (pending_open_feed_dialog_) {
        ImGui::OpenPopup("Feed Settings");
        pending_open_feed_dialog_ = false;
    }

    if (!ImGui::BeginPopupModal("Feed Settings", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        return;
    }

    ImGui::TextUnformatted("Name:");
    ImGui::SetNextItemWidth(380.0f);
    ImGui::InputText("##FeedName", dialog_name_buf_, sizeof(dialog_name_buf_));

    ImGui::Spacing();
    ImGui::TextUnformatted("RTSP/RTMP URL or Video File:");
    ImGui::SetNextItemWidth(FileDialog::IsSupported() ? 292.0f : 380.0f);
    const bool submitted = ImGui::InputText(
        "##FeedUrl",
        dialog_url_buf_,
        sizeof(dialog_url_buf_),
        ImGuiInputTextFlags_EnterReturnsTrue);
    if (submitted || ImGui::IsItemDeactivatedAfterEdit()) {
        ValidateAndConnectDialogUrl();
    }
    if (FileDialog::IsSupported()) {
        ImGui::SameLine();
        if (ImGui::Button("Browse...##FeedVideoFile", ImVec2(80.0f, 0.0f))) {
            const std::string picked = FileDialog::ShowOpenMovieDialog(dialog_url_buf_);
            if (!picked.empty()) {
                std::snprintf(
                    dialog_url_buf_, sizeof(dialog_url_buf_), "%s", picked.c_str());
                ValidateAndConnectDialogUrl();
            }
        }
    }

    // Status or error text underneath the URL field
    if (!dialog_error_message_.empty()) {
        ImGui::TextColored(
            ImVec4(0.95f, 0.30f, 0.25f, 1.0f),
            "%s",
            dialog_error_message_.c_str());
    } else if (dialog_preview_reader_) {
        const FeedConnectionState st = dialog_preview_reader_->GetState();
        if (st == FeedConnectionState::kConnecting) {
            ImGui::TextColored(ImVec4(0.90f, 0.80f, 0.35f, 1.0f), "Connecting...");
        } else if (st == FeedConnectionState::kConnected) {
            ImGui::TextColored(
                ImVec4(0.35f, 0.85f, 0.45f, 1.0f),
                "Connected (%dx%d)",
                dialog_preview_reader_->GetWidth(),
                dialog_preview_reader_->GetHeight());
        } else if (st == FeedConnectionState::kError) {
            const std::string err = dialog_preview_reader_->GetErrorMessage();
            ImGui::TextColored(
                ImVec4(0.95f, 0.30f, 0.25f, 1.0f),
                "%s",
                err.empty() ? "Unable to connect to stream." : err.c_str());
        }
    }

    ImGui::Spacing();
    ImGui::TextUnformatted("Latency (ms):");
    ImGui::SetNextItemWidth(380.0f);
    if (ImGui::InputText(
            "##FeedLatencyMs",
            dialog_latency_buf_,
            sizeof(dialog_latency_buf_))) {
        SetDialogLatencyFromText(dialog_latency_buf_);
    }
    if (!dialog_latency_valid_) {
        ImGui::TextColored(
            ImVec4(0.95f, 0.30f, 0.25f, 1.0f),
            "Enter a valid integer in milliseconds.");
    }

    const float latency_btn_w =
        (380.0f - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
    if (ImGui::Button("Automatic latency", ImVec2(latency_btn_w, 0.0f))) {
        StartDialogAutomaticLatency(true);
    }
    ImGui::SameLine();
    if (ImGui::Button("Manual latency", ImVec2(latency_btn_w, 0.0f))) {
        StartDialogManualLatency(true);
    }

    ImGui::Spacing();
    ImGui::TextUnformatted("Focus Player:");
    ImGui::SetNextItemWidth(380.0f);
    const std::string focus_preview = GetDialogFocusPlayerDropdownText();
    if (ImGui::BeginCombo("##FeedFocusPlayer", focus_preview.c_str())) {
        const auto options = GetFocusPlayerDropdownOptions();
        for (const auto& [opt_idx, opt_label] : options) {
            const bool is_selected = (dialog_focus_player_index_ == opt_idx);
            ImGui::PushID(opt_idx);
            if (ImGui::Selectable(opt_label.c_str(), is_selected)) {
                SetDialogFocusPlayerIndex(opt_idx);
            }
            if (is_selected) {
                ImGui::SetItemDefaultFocus();
            }
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }

    ImGui::Spacing();
    ImGui::TextUnformatted("Color Profile:");
    ImGui::SetNextItemWidth(380.0f);
    const std::string color_preview = GetDialogColorProfileDropdownText();
    if (ImGui::BeginCombo("##FeedColorProfile", color_preview.c_str())) {
        const auto options = GetColorProfileDropdownOptions();
        for (const auto& [opt_id, opt_label] : options) {
            const bool is_selected = (dialog_color_profile_id_ == opt_id);
            ImGui::PushID(opt_id);
            if (ImGui::Selectable(opt_label.c_str(), is_selected)) {
                SetDialogColorProfileId(opt_id);
            }
            if (is_selected) {
                ImGui::SetItemDefaultFocus();
            }
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    if (ImGui::Button("OK", ImVec2(110.0f, 0.0f))) {
        if (ConfirmFeedDialog()) {
            ImGui::CloseCurrentPopup();
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancel", ImVec2(110.0f, 0.0f))) {
        CancelFeedDialog();
        ImGui::CloseCurrentPopup();
    }
    if (IsEditingExistingFeed()) {
        ImGui::SameLine();
        if (ImGui::Button("Remove", ImVec2(110.0f, 0.0f))) {
            if (RemoveEditingFeed()) {
                ImGui::CloseCurrentPopup();
            }
        }
    }

    ImGui::EndPopup();
}

bool FeedManagerWindow::IsAnyFeedOpen() const {
    for (size_t i = 0; i < feeds_.size(); ++i) {
        std::shared_ptr<IFeedReader> reader = GetReaderForIndex(i);
        if (reader && reader->IsOpen()) {
            return true;
        }
    }
    return false;
}

FeedConnectionState FeedManagerWindow::GetFeedState(size_t index) const {
    std::shared_ptr<IFeedReader> reader = GetReaderForIndex(index);
    if (!reader) {
        return FeedConnectionState::kDisconnected;
    }
    return reader->GetState();
}

std::vector<std::string> FeedManagerWindow::GetFeedContainerNames() const {
    std::vector<std::string> names;
    if (!ui_config_) {
        return names;
    }
    ForEachFeedElement(*ui_config_, [&](const ElementConfig& el) {
        if (el.feed_container_name.empty()) {
            return;
        }
        if (std::find(names.begin(), names.end(), el.feed_container_name) ==
            names.end()) {
            names.push_back(el.feed_container_name);
        }
    });
    return names;
}

std::string FeedManagerWindow::GetAssignedContainerForFeed(size_t index) const {
    if (!ui_config_ || index >= feeds_.size() || feeds_[index].name.empty()) {
        return {};
    }
    const std::string& feed_name = feeds_[index].name;
    std::string assigned;
    ForEachFeedElement(*ui_config_, [&](const ElementConfig& el) {
        if (assigned.empty() && !el.feed_container_name.empty() &&
            el.feed_name == feed_name) {
            assigned = el.feed_container_name;
        }
    });
    return assigned;
}

bool FeedManagerWindow::AssignFeedToContainer(
    size_t index,
    const std::string& container_name) {
    if (!ui_config_ || index >= feeds_.size() || feeds_[index].name.empty()) {
        return false;
    }
    const std::string& feed_name = feeds_[index].name;
    bool changed = false;
    ForEachFeedElement(*ui_config_, [&](ElementConfig& el) {
        if (el.feed_container_name.empty()) {
            return;
        }
        if (el.feed_container_name == container_name) {
            if (el.feed_name != feed_name) {
                el.feed_name = feed_name;
                changed = true;
            }
        } else if (el.feed_name == feed_name) {
            el.feed_name.clear();
            changed = true;
        }
    });
    if (changed && callbacks_.on_ui_config_changed) {
        callbacks_.on_ui_config_changed(*ui_config_);
    }
    return changed;
}

std::vector<std::pair<int, std::string>>
FeedManagerWindow::GetFocusPlayerDropdownOptions() {
    std::vector<std::pair<int, std::string>> options;
    const auto stream_slots = MainControlWindow::GetFocusPlayerSlotOptions();
    options.reserve(1 + stream_slots.size());
    options.emplace_back(-1, "No focus player");
    for (const auto& [slot_idx, slot_label] : stream_slots) {
        options.emplace_back(static_cast<int>(slot_idx), slot_label);
    }
    return options;
}

int FeedManagerWindow::GetFeedFocusPlayerIndex(size_t index) const {
    if (index >= feeds_.size()) {
        return -1;
    }
    return feeds_[index].focus_player_index;
}

bool FeedManagerWindow::AssignFeedFocusPlayer(
    size_t index,
    int focus_player_index) {
    if (index >= feeds_.size()) {
        return false;
    }
    const int normalized = (focus_player_index < 0) ? -1 : focus_player_index;
    const auto options = GetFocusPlayerDropdownOptions();
    const bool valid = std::any_of(
        options.begin(),
        options.end(),
        [normalized](const auto& opt) { return opt.first == normalized; });
    if (!valid) {
        return false;
    }
    if (feeds_[index].focus_player_index == normalized) {
        return true;
    }
    feeds_[index].focus_player_index = normalized;
    if (callbacks_.on_feeds_changed) {
        callbacks_.on_feeds_changed(feeds_);
    }
    return true;
}

void FeedManagerWindow::SetColorProfiles(
    const std::vector<ColorProfileConfig>& profiles,
    const std::string& base_dir) {
    color_profiles_ = profiles;
    color_profiles_base_dir_ = base_dir;
    color_profile_luts_.clear();
    for (const auto& cp : color_profiles_) {
        std::filesystem::path cube_path = cp.GetCubeRelativePath();
        if (!color_profiles_base_dir_.empty()) {
            cube_path =
                std::filesystem::path(color_profiles_base_dir_) / cube_path;
        }
        Lut3D lut;
        if (std::filesystem::exists(cube_path) &&
            lut.LoadCubeFile(cube_path.string())) {
            color_profile_luts_.emplace(cp.id, std::move(lut));
        }
    }
}

int FeedManagerWindow::GetFeedColorProfileId(size_t index) const {
    if (index >= feeds_.size()) {
        return -1;
    }
    return feeds_[index].color_profile_id;
}

bool FeedManagerWindow::AssignFeedColorProfile(
    size_t index,
    int color_profile_id) {
    if (index >= feeds_.size()) {
        return false;
    }
    const int normalized = (color_profile_id > 0) ? color_profile_id : -1;
    if (normalized >= 0) {
        const bool exists = std::any_of(
            color_profiles_.begin(),
            color_profiles_.end(),
            [normalized](const ColorProfileConfig& cp) {
                return cp.id == normalized;
            });
        if (!exists) {
            return false;
        }
    }
    if (feeds_[index].color_profile_id == normalized) {
        return true;
    }
    feeds_[index].color_profile_id = normalized;
    if (callbacks_.on_feeds_changed) {
        callbacks_.on_feeds_changed(feeds_);
    }
    return true;
}

std::vector<std::pair<int, std::string>>
FeedManagerWindow::GetColorProfileDropdownOptions() const {
    std::vector<std::pair<int, std::string>> opts;
    opts.emplace_back(-1, "None");
    for (const auto& cp : color_profiles_) {
        const std::string label = "#" + std::to_string(cp.id) + " - " +
            (cp.name.empty() ? "(Unnamed)" : cp.name);
        opts.emplace_back(cp.id, label);
    }
    return opts;
}

bool FeedManagerWindow::SetDialogColorProfileId(int color_profile_id) {
    const int normalized = (color_profile_id > 0) ? color_profile_id : -1;
    if (normalized >= 0) {
        const bool exists = std::any_of(
            color_profiles_.begin(),
            color_profiles_.end(),
            [normalized](const ColorProfileConfig& cp) {
                return cp.id == normalized;
            });
        if (!exists) {
            return false;
        }
    }
    dialog_color_profile_id_ = normalized;
    return true;
}

std::string FeedManagerWindow::GetDialogColorProfileDropdownText() const {
    const auto options = GetColorProfileDropdownOptions();
    for (const auto& [opt_id, opt_label] : options) {
        if (opt_id == dialog_color_profile_id_) {
            return opt_label;
        }
    }
    return "None";
}

void FeedManagerWindow::OpenAddFeedDialog() {
    CloseFeedDialogInternal();
    editing_feed_index_ = -1;
    dialog_name_buf_[0] = '\0';
    dialog_url_buf_[0] = '\0';
    SetDialogLatencyMs(0);
    dialog_focus_player_index_ = -1;
    dialog_color_profile_id_ = -1;
    last_validated_url_.clear();
    dialog_error_message_.clear();
    show_feed_dialog_ = true;
    pending_open_feed_dialog_ = true;
}

void FeedManagerWindow::OpenEditFeedDialog(size_t index) {
    if (index >= feeds_.size()) return;
    CloseFeedDialogInternal();
    editing_feed_index_ = static_cast<int>(index);
    std::snprintf(dialog_name_buf_, sizeof(dialog_name_buf_), "%s", feeds_[index].name.c_str());
    std::snprintf(dialog_url_buf_, sizeof(dialog_url_buf_), "%s", feeds_[index].url.c_str());
    SetDialogLatencyMs(feeds_[index].latency_ms);
    if (!SetDialogFocusPlayerIndex(feeds_[index].focus_player_index)) {
        dialog_focus_player_index_ = -1;
    }
    if (!SetDialogColorProfileId(feeds_[index].color_profile_id)) {
        dialog_color_profile_id_ = -1;
    }
    last_validated_url_.clear();
    dialog_error_message_.clear();
    show_feed_dialog_ = true;
    pending_open_feed_dialog_ = true;
    ValidateAndConnectDialogUrl();
}

void FeedManagerWindow::SetDialogFields(const std::string& name, const std::string& url) {
    std::snprintf(dialog_name_buf_, sizeof(dialog_name_buf_), "%s", name.c_str());
    std::snprintf(dialog_url_buf_, sizeof(dialog_url_buf_), "%s", url.c_str());
}

void FeedManagerWindow::SetDialogLatencyMs(int64_t latency_ms) {
    dialog_latency_ms_ = latency_ms;
    std::snprintf(
        dialog_latency_buf_,
        sizeof(dialog_latency_buf_),
        "%lld",
        static_cast<long long>(dialog_latency_ms_));
    dialog_latency_valid_ = true;
}

bool FeedManagerWindow::SetDialogLatencyFromText(const std::string& text) {
    if (std::string(dialog_latency_buf_) != text) {
        std::snprintf(
            dialog_latency_buf_,
            sizeof(dialog_latency_buf_),
            "%s",
            text.c_str());
    }
    int64_t parsed = 0;
    if (!LatencyMeterWindow::TryParseLatencyMs(text, parsed)) {
        dialog_latency_valid_ = false;
        return false;
    }
    dialog_latency_valid_ = true;
    dialog_latency_ms_ = parsed;
    if (dialog_error_message_ ==
        "Latency must be a valid integer in milliseconds.") {
        dialog_error_message_.clear();
    }
    return true;
}

bool FeedManagerWindow::SetDialogFocusPlayerIndex(int focus_player_index) {
    const int normalized = (focus_player_index < 0) ? -1 : focus_player_index;
    const auto options = GetFocusPlayerDropdownOptions();
    const bool valid = std::any_of(
        options.begin(),
        options.end(),
        [normalized](const auto& opt) { return opt.first == normalized; });
    if (!valid) {
        return false;
    }
    dialog_focus_player_index_ = normalized;
    return true;
}

std::string FeedManagerWindow::GetDialogFocusPlayerDropdownText() const {
    const auto options = GetFocusPlayerDropdownOptions();
    for (const auto& [opt_idx, opt_label] : options) {
        if (opt_idx == dialog_focus_player_index_) {
            return opt_label;
        }
    }
    return "No focus player";
}

bool FeedManagerWindow::StartDialogAutomaticLatency(
    bool open_window,
    int64_t now_ms) {
    const std::string raw_url = TrimCopy(dialog_url_buf_);
    const std::string url =
        RtspFeedReader::ResolveFeedSource(raw_url, search_dirs_);
    std::string err;
    if (!RtspFeedReader::ValidateFeedSource(url, err, search_dirs_)) {
        dialog_error_message_ = err;
        return false;
    }

    dialog_error_message_.clear();
    EnsureLatencyMeter();
    if (open_window && !feed_latency_meter_->Open()) {
        dialog_error_message_ = "Failed to open latency measurement window.";
        return false;
    }
    feed_latency_meter_->SetLatencyMs(dialog_latency_ms_);

    std::shared_ptr<IFeedReader> existing_reader;
    if (editing_feed_index_ >= 0 &&
        editing_feed_index_ < static_cast<int>(feeds_.size()) &&
        url == feeds_[editing_feed_index_].url) {
        existing_reader =
            GetReaderForIndex(static_cast<size_t>(editing_feed_index_));
    }
    if (!existing_reader && dialog_preview_reader_ &&
        dialog_preview_reader_->IsOpen() && last_validated_url_ == url) {
        existing_reader = dialog_preview_reader_;
    }

    const bool started = existing_reader
        ? feed_latency_meter_->StartAutomaticWithReader(
              existing_reader, now_ms)
        : feed_latency_meter_->StartAutomaticFeed(url, now_ms);
    if (!started) {
        dialog_error_message_ = feed_latency_meter_->GetRtmpError();
        return false;
    }
    return true;
}

bool FeedManagerWindow::StartDialogManualLatency(
    bool open_window,
    int64_t now_ms) {
    EnsureLatencyMeter();
    if (open_window && !feed_latency_meter_->Open()) {
        dialog_error_message_ = "Failed to open latency measurement window.";
        return false;
    }
    feed_latency_meter_->SetLatencyMs(dialog_latency_ms_);
    feed_latency_meter_->Reset(now_ms);
    return true;
}

FeedConnectionState FeedManagerWindow::GetDialogConnectionState() const {
    if (!dialog_preview_reader_) {
        return FeedConnectionState::kDisconnected;
    }
    return dialog_preview_reader_->GetState();
}

bool FeedManagerWindow::ValidateAndConnectDialogUrl() {
    const std::string raw_url = TrimCopy(dialog_url_buf_);
    const std::string url =
        RtspFeedReader::ResolveFeedSource(raw_url, search_dirs_);
    std::string err;
    if (!RtspFeedReader::ValidateFeedSource(url, err, search_dirs_)) {
        dialog_error_message_ = err;
        if (dialog_preview_reader_) {
            if (!dialog_preview_is_shared_) {
                dialog_preview_reader_->Close();
            }
            dialog_preview_reader_.reset();
            dialog_preview_is_shared_ = false;
        }
        last_validated_url_.clear();
        return false;
    }

    dialog_error_message_.clear();
    if (editing_feed_index_ >= 0 &&
        editing_feed_index_ < static_cast<int>(feeds_.size()) &&
        url == feeds_[editing_feed_index_].url) {
        auto shared =
            GetReaderForIndex(static_cast<size_t>(editing_feed_index_));
        if (shared) {
            if (dialog_preview_reader_ && !dialog_preview_is_shared_) {
                dialog_preview_reader_->Close();
            }
            dialog_preview_reader_ = std::move(shared);
            dialog_preview_is_shared_ = true;
            last_validated_url_ = url;
            return true;
        }
    }

    if (url == last_validated_url_ && dialog_preview_reader_ &&
        dialog_preview_reader_->IsOpen()) {
        return true;
    }

    last_validated_url_ = url;
    if (dialog_preview_reader_ && dialog_preview_is_shared_) {
        dialog_preview_reader_.reset();
        dialog_preview_is_shared_ = false;
    }
    if (!dialog_preview_reader_) {
        dialog_preview_reader_ = CreateReader();
        dialog_preview_is_shared_ = false;
    } else {
        dialog_preview_reader_->Close();
    }

    if (dialog_preview_reader_ && !dialog_preview_reader_->Open(url)) {
        dialog_error_message_ = dialog_preview_reader_->GetErrorMessage();
        return false;
    }
    return true;
}

bool FeedManagerWindow::ConfirmFeedDialog() {
    const std::string name = TrimCopy(dialog_name_buf_);
    const std::string raw_url = TrimCopy(dialog_url_buf_);
    const std::string url =
        RtspFeedReader::ResolveFeedSource(raw_url, search_dirs_);

    if (name.empty()) {
        dialog_error_message_ = "Feed name cannot be empty.";
        return false;
    }

    std::string url_err;
    if (!RtspFeedReader::ValidateFeedSource(url, url_err, search_dirs_)) {
        dialog_error_message_ = url_err;
        return false;
    }

    int64_t parsed_latency_ms = 0;
    if (!dialog_latency_valid_ ||
        !LatencyMeterWindow::TryParseLatencyMs(
            dialog_latency_buf_, parsed_latency_ms)) {
        dialog_error_message_ =
            "Latency must be a valid integer in milliseconds.";
        return false;
    }
    dialog_latency_ms_ = parsed_latency_ms;

    const float existing_volume =
        (editing_feed_index_ >= 0 &&
         editing_feed_index_ < static_cast<int>(feeds_.size()))
            ? feeds_[static_cast<size_t>(editing_feed_index_)].volume
            : 1.0f;
    FeedConfig cfg{
        name, url, dialog_latency_ms_, dialog_focus_player_index_,
        existing_volume, dialog_color_profile_id_};
    bool ui_changed = false;
    bool mixes_changed = false;
    if (editing_feed_index_ >= 0 &&
        editing_feed_index_ < static_cast<int>(feeds_.size())) {
        const size_t idx = static_cast<size_t>(editing_feed_index_);
        const std::string old_name = feeds_[idx].name;
        feeds_[idx] = cfg;
        if (!old_name.empty() && old_name != cfg.name) {
            if (sound_mixes_) {
                for (auto& mix : *sound_mixes_) {
                    auto it = mix.feed_volumes.find(old_name);
                    if (it != mix.feed_volumes.end()) {
                        const float saved_v = it->second;
                        mix.feed_volumes.erase(it);
                        mix.feed_volumes[cfg.name] = saved_v;
                        mixes_changed = true;
                    }
                }
            }
            if (audio_mixer_ && audio_mixer_->HasStream(old_name)) {
                audio_mixer_->SetStreamVolume(cfg.name, cfg.volume);
            }
        }
        if (ui_config_ && !old_name.empty() && old_name != cfg.name) {
            ForEachFeedNamedElement(*ui_config_, [&](ElementConfig& el) {
                if (el.feed_name == old_name) {
                    el.feed_name = cfg.name;
                    ui_changed = true;
                }
            });
        }
        if (idx < runtimes_.size()) {
            if (runtimes_[idx].reader) {
                runtimes_[idx].reader->Close();
            }
            ReleaseRuntimeTexture(runtimes_[idx]);
            if (!stream_manager_ && is_open_) {
                if (!runtimes_[idx].reader) {
                    runtimes_[idx].reader = CreateReader();
                }
                if (runtimes_[idx].reader) {
                    runtimes_[idx].reader->Open(cfg.url);
                }
            }
        }
    } else {
        feeds_.push_back(cfg);
        FeedRuntime rt;
        if (!stream_manager_ && is_open_) {
            rt.reader = CreateReader();
            if (rt.reader) {
                rt.reader->Open(cfg.url);
            }
        }
        runtimes_.push_back(std::move(rt));
    }

    CloseFeedDialogInternal();
    if (callbacks_.on_feeds_changed) {
        callbacks_.on_feeds_changed(feeds_);
    }
    if (mixes_changed && sound_mixes_ && callbacks_.on_sound_mixes_changed) {
        callbacks_.on_sound_mixes_changed(*sound_mixes_);
    }
    if (ui_changed && ui_config_ && callbacks_.on_ui_config_changed) {
        callbacks_.on_ui_config_changed(*ui_config_);
    }
    return true;
}

void FeedManagerWindow::CancelFeedDialog() {
    CloseFeedDialogInternal();
}

bool FeedManagerWindow::RemoveEditingFeed() {
    if (editing_feed_index_ < 0 ||
        editing_feed_index_ >= static_cast<int>(feeds_.size())) {
        return false;
    }

    const size_t idx = static_cast<size_t>(editing_feed_index_);
    const std::string removed_name = feeds_[idx].name;
    bool ui_changed = false;
    if (ui_config_ && !removed_name.empty()) {
        ForEachFeedNamedElement(*ui_config_, [&](ElementConfig& el) {
            if (el.feed_name == removed_name) {
                el.feed_name.clear();
                ui_changed = true;
            }
        });
    }
    if (idx < runtimes_.size()) {
        if (runtimes_[idx].reader) {
            runtimes_[idx].reader->Close();
        }
        ReleaseRuntimeTexture(runtimes_[idx]);
        runtimes_.erase(runtimes_.begin() + static_cast<ptrdiff_t>(idx));
    }
    feeds_.erase(feeds_.begin() + static_cast<ptrdiff_t>(idx));

    CloseFeedDialogInternal();
    if (callbacks_.on_feeds_changed) {
        callbacks_.on_feeds_changed(feeds_);
    }
    if (ui_changed && ui_config_ && callbacks_.on_ui_config_changed) {
        callbacks_.on_ui_config_changed(*ui_config_);
    }
    return true;
}

void FeedManagerWindow::CloseFeedDialogInternal() {
    if (feed_latency_meter_) {
        feed_latency_meter_->Close();
    }
    if (dialog_preview_reader_) {
        if (!dialog_preview_is_shared_) {
            dialog_preview_reader_->Close();
        }
        dialog_preview_reader_.reset();
        dialog_preview_is_shared_ = false;
    }
    show_feed_dialog_ = false;
    pending_open_feed_dialog_ = false;
    dialog_focus_player_index_ = -1;
    dialog_color_profile_id_ = -1;
    editing_feed_index_ = -1;
    SetDialogLatencyMs(0);
    last_validated_url_.clear();
    dialog_error_message_.clear();
}

float FeedManagerWindow::GetFeedVolume(size_t index) const {
    if (index >= feeds_.size()) {
        return 1.0f;
    }
    if (audio_mixer_ && !feeds_[index].name.empty() &&
        audio_mixer_->HasStream(feeds_[index].name)) {
        return audio_mixer_->GetStreamVolume(feeds_[index].name);
    }
    return feeds_[index].volume;
}

bool FeedManagerWindow::SetFeedVolume(size_t index, float volume) {
    if (index >= feeds_.size()) {
        return false;
    }
    const float clamped = std::max(0.0f, volume);
    feeds_[index].volume = clamped;
    if (audio_mixer_ && !feeds_[index].name.empty()) {
        audio_mixer_->SetStreamVolume(feeds_[index].name, clamped);
    }
    return true;
}

void FeedManagerWindow::OpenSaveSoundMixDialog() {
    sound_mix_error_message_.clear();
    dialog_sound_mix_target_index_ = -1;
    dialog_sound_mix_name_buf_[0] = '\0';
    show_sound_mix_dialog_ = true;
    pending_open_sound_mix_dialog_ = true;
}

void FeedManagerWindow::CloseSaveSoundMixDialog() {
    show_sound_mix_dialog_ = false;
    pending_open_sound_mix_dialog_ = false;
    sound_mix_error_message_.clear();
}

bool FeedManagerWindow::SetSoundMixDialogTargetIndex(int index) {
    if (index < -1) {
        return false;
    }
    if (index >= 0 &&
        (!sound_mixes_ || index >= static_cast<int>(sound_mixes_->size()))) {
        return false;
    }
    dialog_sound_mix_target_index_ = index;
    if (index >= 0) {
        std::snprintf(
            dialog_sound_mix_name_buf_,
            sizeof(dialog_sound_mix_name_buf_),
            "%s",
            (*sound_mixes_)[static_cast<size_t>(index)].name.c_str());
    } else {
        dialog_sound_mix_name_buf_[0] = '\0';
    }
    sound_mix_error_message_.clear();
    return true;
}

void FeedManagerWindow::SetSoundMixDialogName(const std::string& name) {
    std::snprintf(
        dialog_sound_mix_name_buf_,
        sizeof(dialog_sound_mix_name_buf_),
        "%s",
        name.c_str());
}

bool FeedManagerWindow::ConfirmSaveSoundMixDialog() {
    const std::string mix_name = TrimCopy(dialog_sound_mix_name_buf_);
    if (mix_name.empty()) {
        sound_mix_error_message_ = "Sound mix name cannot be empty.";
        return false;
    }
    if (!sound_mixes_) {
        sound_mix_error_message_ = "Sound mix storage is unavailable.";
        return false;
    }

    for (size_t i = 0; i < sound_mixes_->size(); ++i) {
        if (static_cast<int>(i) == dialog_sound_mix_target_index_) {
            continue;
        }
        if ((*sound_mixes_)[i].name == mix_name) {
            sound_mix_error_message_ =
                "A sound mix with that name already exists.";
            return false;
        }
    }

    SoundMixConfig mix;
    mix.name = mix_name;
    for (size_t i = 0; i < feeds_.size(); ++i) {
        if (!feeds_[i].name.empty()) {
            mix.feed_volumes[feeds_[i].name] = GetFeedVolume(i);
        }
    }

    if (dialog_sound_mix_target_index_ >= 0 &&
        dialog_sound_mix_target_index_ <
            static_cast<int>(sound_mixes_->size())) {
        (*sound_mixes_)[static_cast<size_t>(dialog_sound_mix_target_index_)] =
            std::move(mix);
    } else {
        sound_mixes_->push_back(std::move(mix));
    }

    if (callbacks_.on_sound_mixes_changed) {
        callbacks_.on_sound_mixes_changed(*sound_mixes_);
    }
    CloseSaveSoundMixDialog();
    return true;
}

void FeedManagerWindow::RenderSoundMixDialog() {
    if (pending_open_sound_mix_dialog_) {
        ImGui::OpenPopup("Save/Update Sound Mix");
        pending_open_sound_mix_dialog_ = false;
    }

    bool modal_open = show_sound_mix_dialog_;
    if (ImGui::BeginPopupModal(
            "Save/Update Sound Mix",
            &modal_open,
            ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted("Save Target:");
        const std::string target_preview =
            (dialog_sound_mix_target_index_ >= 0 && sound_mixes_ &&
             dialog_sound_mix_target_index_ <
                 static_cast<int>(sound_mixes_->size()))
                ? (*sound_mixes_)[static_cast<size_t>(
                                      dialog_sound_mix_target_index_)]
                      .name
                : "(New Sound Mix)";
        ImGui::SetNextItemWidth(320.0f);
        if (ImGui::BeginCombo("##SoundMixTarget", target_preview.c_str())) {
            const bool is_new = (dialog_sound_mix_target_index_ < 0);
            if (ImGui::Selectable("(New Sound Mix)", is_new)) {
                SetSoundMixDialogTargetIndex(-1);
            }
            if (is_new) {
                ImGui::SetItemDefaultFocus();
            }
            if (sound_mixes_) {
                for (size_t i = 0; i < sound_mixes_->size(); ++i) {
                    const bool selected =
                        (dialog_sound_mix_target_index_ ==
                         static_cast<int>(i));
                    ImGui::PushID(static_cast<int>(i));
                    if (ImGui::Selectable(
                            (*sound_mixes_)[i].name.c_str(), selected)) {
                        SetSoundMixDialogTargetIndex(static_cast<int>(i));
                    }
                    if (selected) {
                        ImGui::SetItemDefaultFocus();
                    }
                    ImGui::PopID();
                }
            }
            ImGui::EndCombo();
        }

        ImGui::Spacing();
        ImGui::TextUnformatted("Sound Mix Name:");
        ImGui::SetNextItemWidth(320.0f);
        ImGui::InputText(
            "##SoundMixName",
            dialog_sound_mix_name_buf_,
            sizeof(dialog_sound_mix_name_buf_));

        if (!feeds_.empty()) {
            ImGui::Spacing();
            ImGui::TextDisabled("Current Feed Volumes:");
            for (size_t i = 0; i < feeds_.size(); ++i) {
                if (!feeds_[i].name.empty()) {
                    ImGui::BulletText(
                        "%s: %.2f", feeds_[i].name.c_str(), GetFeedVolume(i));
                }
            }
        }

        if (!sound_mix_error_message_.empty()) {
            ImGui::Spacing();
            ImGui::TextColored(
                ImVec4(0.95f, 0.30f, 0.25f, 1.0f),
                "%s",
                sound_mix_error_message_.c_str());
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        const char* save_label =
            (dialog_sound_mix_target_index_ >= 0) ? "Update" : "Save";
        if (ImGui::Button(save_label, ImVec2(120.0f, 0.0f))) {
            if (ConfirmSaveSoundMixDialog()) {
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(120.0f, 0.0f))) {
            CloseSaveSoundMixDialog();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    if (!modal_open && show_sound_mix_dialog_) {
        CloseSaveSoundMixDialog();
    }
}

}  // namespace live_renderer
