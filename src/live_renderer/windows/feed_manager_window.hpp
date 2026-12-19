/**
 * @file feed_manager_window.hpp
 * @brief Separate window managing live RTSP video feeds in a responsive grid.
 *
 * Displays configured RTSP feeds in a grid whose column count adapts to the
 * window width (minimum 320px per column), allows adding, editing, and removing
 * feeds via a modal dialog with live URL validation and connection preview, and
 * closes all active feed connections when the window is closed.
 */

#ifndef LIVE_RENDERER_WINDOWS_FEED_MANAGER_WINDOW_HPP_
#define LIVE_RENDERER_WINDOWS_FEED_MANAGER_WINDOW_HPP_

#include <SDL.h>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "live_renderer/audio/audio_mixer.hpp"
#include "live_renderer/color/lut_3d.hpp"
#include "live_renderer/config/global_config.hpp"
#include "live_renderer/config/ui_config.hpp"
#include "live_renderer/feeds/feed_stream_manager.hpp"
#include "live_renderer/feeds/rtsp_feed_reader.hpp"
#include "live_renderer/windows/latency_meter_window.hpp"

struct ImGuiContext;

namespace live_renderer {

/**
 * @brief Window for viewing, adding, editing, and removing live RTSP feeds.
 */
class FeedManagerWindow {
public:
    static constexpr float kMinColumnWidth = 320.0f;

    struct Callbacks {
        std::function<void(const std::vector<FeedConfig>& feeds)> on_feeds_changed;
        std::function<void(const UIConfig& ui_config)> on_ui_config_changed;
        std::function<void(const std::vector<SoundMixConfig>& sound_mixes)>
            on_sound_mixes_changed;
    };

    explicit FeedManagerWindow(
        std::vector<FeedConfig>& feeds,
        FeedReaderFactory reader_factory = nullptr,
        UIConfig* ui_config = nullptr);
    ~FeedManagerWindow();

    FeedManagerWindow(const FeedManagerWindow&) = delete;
    FeedManagerWindow& operator=(const FeedManagerWindow&) = delete;

    void SetCallbacks(Callbacks callbacks);
    void SetReaderFactory(FeedReaderFactory factory);
    void SetLatencyBeepCallback(LatencyMeterWindow::BeepCallback callback);
    void SetUIConfig(UIConfig* ui_config);
    void SetFeedStreamManager(FeedStreamManager* stream_manager);
    void SetSearchDirectories(std::vector<std::string> dirs);
    void SetSoundMixes(std::vector<SoundMixConfig>* sound_mixes);
    void SetAudioMixer(AudioMixer* audio_mixer);

    /**
     * @brief Synchronizes active feed entries with the underlying feeds vector.
     */
    void SyncFeedsFromConfig();

    /**
     * @brief Opens the Feed Manager OS window and starts all configured feeds.
     *
     * @return True if opened (or already open), false if window creation failed.
     */
    bool Open();

    /**
     * @brief Closes the Feed Manager window and closes all active feed streams.
     */
    void Close();

    /**
     * @brief Returns true if the Feed Manager window is currently open.
     */
    bool IsOpen() const { return is_open_; }

    /**
     * @brief Processes an SDL event if it targets the Feed Manager window.
     *
     * @param event SDL event to inspect.
     * @return True if handled by the Feed Manager window.
     */
    bool HandleEvent(const SDL_Event& event);

    /**
     * @brief Renders one frame of the Feed Manager window if open.
     */
    void Render();

    /**
     * @brief Computes grid column count for a given available width in pixels.
     *
     * Ensures each column is at least 320 pixels wide (with a minimum of 1).
     */
    static int ComputeGridColumns(float available_width);

    // Programmatic / testable dialog & feed management API
    size_t GetFeedCount() const { return feeds_.size(); }
    bool IsAnyFeedOpen() const;
    FeedConnectionState GetFeedState(size_t index) const;
    std::vector<std::string> GetFeedContainerNames() const;
    std::string GetAssignedContainerForFeed(size_t index) const;
    bool AssignFeedToContainer(size_t index, const std::string& container_name);
    int GetFeedFocusPlayerIndex(size_t index) const;
    bool AssignFeedFocusPlayer(size_t index, int focus_player_index);
    void SetColorProfiles(
        const std::vector<ColorProfileConfig>& profiles,
        const std::string& base_dir = "");
    int GetFeedColorProfileId(size_t index) const;
    bool AssignFeedColorProfile(size_t index, int color_profile_id);
    float GetFeedVolume(size_t index) const;
    bool SetFeedVolume(size_t index, float volume);

    void OpenSaveSoundMixDialog();
    void CloseSaveSoundMixDialog();
    bool IsSaveSoundMixDialogOpen() const { return show_sound_mix_dialog_; }
    bool SetSoundMixDialogTargetIndex(int index);
    int GetSoundMixDialogTargetIndex() const {
        return dialog_sound_mix_target_index_;
    }
    void SetSoundMixDialogName(const std::string& name);
    std::string GetSoundMixDialogName() const {
        return dialog_sound_mix_name_buf_;
    }
    const std::string& GetSoundMixDialogError() const {
        return sound_mix_error_message_;
    }
    bool ConfirmSaveSoundMixDialog();

    /**
     * @brief Returns all focus player dropdown options for Feed Settings.
     *
     * Index -1 maps to "No focus player", followed by every focus player slot
     * exposed by Stream Control (e.g. 0 -> "Focus Player 1", etc.).
     */
    static std::vector<std::pair<int, std::string>>
    GetFocusPlayerDropdownOptions();
    std::vector<std::pair<int, std::string>>
    GetColorProfileDropdownOptions() const;

    void OpenAddFeedDialog();
    void OpenEditFeedDialog(size_t index);
    bool IsFeedDialogOpen() const { return show_feed_dialog_; }
    bool IsEditingExistingFeed() const { return editing_feed_index_ >= 0; }
    int GetEditingFeedIndex() const { return editing_feed_index_; }

    void SetDialogFields(const std::string& name, const std::string& url);
    void SetDialogLatencyMs(int64_t latency_ms);
    bool SetDialogLatencyFromText(const std::string& text);
    bool SetDialogFocusPlayerIndex(int focus_player_index);
    bool SetDialogColorProfileId(int color_profile_id);
    std::string GetDialogName() const { return dialog_name_buf_; }
    std::string GetDialogUrl() const { return dialog_url_buf_; }
    int64_t GetDialogLatencyMs() const { return dialog_latency_ms_; }
    std::string GetDialogLatencyText() const { return dialog_latency_buf_; }
    bool IsDialogLatencyValid() const { return dialog_latency_valid_; }
    int GetDialogFocusPlayerIndex() const {
        return dialog_focus_player_index_;
    }
    std::string GetDialogFocusPlayerDropdownText() const;
    int GetDialogColorProfileId() const { return dialog_color_profile_id_; }
    std::string GetDialogColorProfileDropdownText() const;
    std::string GetDialogError() const { return dialog_error_message_; }
    FeedConnectionState GetDialogConnectionState() const;

    /**
     * @brief Starts automatic latency measurement for the current dialog feed.
     *
     * @param open_window Whether to open the LatencyMeterWindow OS window.
     * @param now_ms Optional timestamp in milliseconds for deterministic tests.
     * @return True if automatic measurement started, false on invalid URL/error.
     */
    bool StartDialogAutomaticLatency(
        bool open_window = true,
        int64_t now_ms = -1);

    /**
     * @brief Starts manual latency measurement for the current dialog feed.
     *
     * @param open_window Whether to open the LatencyMeterWindow OS window.
     * @param now_ms Optional timestamp in milliseconds for deterministic tests.
     * @return True if manual measurement started, false on failure.
     */
    bool StartDialogManualLatency(
        bool open_window = true,
        int64_t now_ms = -1);

    LatencyMeterWindow* GetFeedLatencyMeter() const {
        return feed_latency_meter_.get();
    }

    /**
     * @brief Validates the current dialog URL and initiates connection preview.
     */
    bool ValidateAndConnectDialogUrl();

    /**
     * @brief Confirms the Add/Edit dialog, saving the feed on success.
     */
    bool ConfirmFeedDialog();

    /**
     * @brief Cancels the Add/Edit dialog without modifying feeds.
     */
    void CancelFeedDialog();

    /**
     * @brief Removes the currently edited feed and closes the dialog.
     */
    bool RemoveEditingFeed();

private:
    struct FeedRuntime {
        std::shared_ptr<IFeedReader> reader;
        unsigned int gl_texture_id = 0;
        int tex_width = 0;
        int tex_height = 0;
        uint64_t uploaded_seq = 0;
        std::vector<uint8_t> scratch_rgba;
    };

    std::unique_ptr<IFeedReader> CreateReader() const;
    std::shared_ptr<IFeedReader> GetReaderForIndex(size_t index) const;
    void StartAllFeeds();
    void StopAllFeeds();
    void ReleaseRuntimeTexture(FeedRuntime& rt);
    void UploadLatestTextureIfNeeded(size_t index);

    void RenderGridContents();
    void RenderFeedDialog();
    void RenderSoundMixDialog();
    void CloseFeedDialogInternal();
    void EnsureLatencyMeter();

    std::vector<FeedConfig>& feeds_;
    FeedReaderFactory reader_factory_;
    UIConfig* ui_config_ = nullptr;
    FeedStreamManager* stream_manager_ = nullptr;
    std::vector<SoundMixConfig>* sound_mixes_ = nullptr;
    AudioMixer* audio_mixer_ = nullptr;
    std::vector<std::string> search_dirs_;
    std::vector<ColorProfileConfig> color_profiles_;
    std::string color_profiles_base_dir_;
    std::unordered_map<int, Lut3D> color_profile_luts_;
    Callbacks callbacks_;

    bool is_open_ = false;
    SDL_Window* sdl_window_ = nullptr;
    SDL_GLContext gl_context_ = nullptr;
    ImGuiContext* imgui_context_ = nullptr;
    uint32_t sdl_window_id_ = 0;

    std::vector<FeedRuntime> runtimes_;

    // Add/Edit feed dialog state
    bool show_feed_dialog_ = false;
    bool pending_open_feed_dialog_ = false;
    int editing_feed_index_ = -1;
    char dialog_name_buf_[256]{};
    char dialog_url_buf_[1024]{};
    int64_t dialog_latency_ms_ = 0;
    char dialog_latency_buf_[64]{"0"};
    bool dialog_latency_valid_ = true;
    int dialog_focus_player_index_ = -1;
    int dialog_color_profile_id_ = -1;
    std::string last_validated_url_;
    std::string dialog_error_message_;
    std::shared_ptr<IFeedReader> dialog_preview_reader_;
    bool dialog_preview_is_shared_ = false;
    LatencyMeterWindow::BeepCallback latency_beep_callback_;
    std::unique_ptr<LatencyMeterWindow> feed_latency_meter_;

    // Save/Update Sound Mix dialog state
    bool show_sound_mix_dialog_ = false;
    bool pending_open_sound_mix_dialog_ = false;
    int dialog_sound_mix_target_index_ = -1;
    char dialog_sound_mix_name_buf_[256]{};
    std::string sound_mix_error_message_;
};

}  // namespace live_renderer

#endif  // LIVE_RENDERER_WINDOWS_FEED_MANAGER_WINDOW_HPP_
