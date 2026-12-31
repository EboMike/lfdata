#ifndef LIVE_RENDERER_WINDOWS_MAIN_CONTROL_WINDOW_HPP_
#define LIVE_RENDERER_WINDOWS_MAIN_CONTROL_WINDOW_HPP_

#include <array>
#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

#include "live_renderer/audio/audio_mixer.hpp"
#include "live_renderer/audio/audio_output.hpp"
#include "live_renderer/color/lut_3d.hpp"
#include "live_renderer/config/global_config.hpp"
#include "live_renderer/config/ui_config.hpp"
#include "live_renderer/iplaylaserforce/iplaylaserforce_fetcher.hpp"
#include "live_renderer/lfstats/competition_info.hpp"
#include "live_renderer/lfstats/lfstats_fetcher.hpp"
#include "live_renderer/network/tcp_consumer_client.hpp"
#include "live_renderer/state/live_state_store.hpp"

namespace live_renderer {

/**
 * @brief Dynamic loading states for competition dropdown element.
 */
enum class CompetitionLoadingState {
    kLoading,
    kLoaded,
    kError
};

/**
 * @brief Main control window managing connection status, primary control buttons,
 *        tournament settings dialog, menus (File -> Open configuration /
 *        Settings, Help -> About), and modal dialogs.
 */
class MainControlWindow {
public:
    struct Callbacks {
        std::function<void()> on_reconnect;
        std::function<void()> on_enter_ui_editor;
        std::function<void()> on_open_feeds;
        std::function<void(const std::string& config_path)> on_open_configuration;
        std::function<void(const GlobalConfig& new_config)> on_save_settings;
        std::function<void(bool enabled, int64_t latency_ms)> on_stream_settings_changed;
        std::function<void(bool enabled, int buffer_seconds)> on_replay_settings_changed;
        std::function<void(bool vsync_enabled, int target_fps)> on_render_settings_changed;
        std::function<void(size_t slot_index, int player_id)> on_focus_player_changed;
        std::function<void(size_t window_index, int scene_id)> on_window_scene_selected;
        std::function<void(const UIConfig& ui_config)> on_ui_config_changed;
        std::function<void(const std::vector<AutomationConfig>& automations)> on_automations_changed;
        std::function<void(const SoundMixConfig& mix)> on_sound_mix_selected;
        std::function<void()> on_color_profiles_changed;
        std::function<void(const CompetitionInfo& competition)> on_competition_selected;
        std::function<void(const std::vector<ScheduledGame>& schedule)> on_schedule_loaded;
    };

    MainControlWindow(
        const std::string& global_config_path,
        GlobalConfig& global_config,
        UIConfig& ui_config,
        LiveStateStore& state_store,
        TcpConsumerClient& client,
        std::shared_ptr<LFStatsFetcher> stats_fetcher = nullptr,
        std::shared_ptr<IPlayLaserforceFetcher> iplay_fetcher = nullptr);

    ~MainControlWindow();

    void SetCallbacks(Callbacks callbacks);

    /**
     * @brief Renders the Main Control Window contents using Dear ImGui.
     *        Must be called within an active ImGui frame.
     */
    void RenderImGui();

    // Status helpers
    ConnectionStatus GetConnectionStatus() const;
    std::string GetConnectionStatusText() const;
    std::array<float, 4> GetConnectionStatusColor() const;

    // Competition management & dropdown helpers
    void SetStatsFetcher(
        std::shared_ptr<LFStatsFetcher> fetcher,
        bool auto_fetch = true);
    void SetIPlayLaserforceFetcher(
        std::shared_ptr<IPlayLaserforceFetcher> fetcher);
    void PollMemberDetailsFetches();
    void PollSm5RoleStatsFetches();
    void PollCompetitionRoleStatsFetches();
    void StartFetchCompetitions();
    bool WaitForCompetitionFetch(int timeout_ms = 2000);

    CompetitionLoadingState GetCompetitionLoadingState() const;
    std::string GetCompetitionDropdownText() const;
    std::vector<CompetitionInfo> GetCompetitions() const;
    const CompetitionInfo* GetSelectedCompetition() const;
    int GetSelectedCompetitionIndex() const;
    std::string GetSelectedCompetitionSlug() const;
    std::string GetCompetitionErrorMessage() const;

    void SelectCompetition(int index);
    bool SelectCompetitionBySlug(const std::string& slug);
    void LoadCompetitionDetails(const std::string& slug);
    bool WaitForCompetitionDetails(int timeout_ms = 2000);

    // Schedule access & fetch
    void FetchTournamentSchedule(const std::string& tournament_slug);
    std::vector<ScheduledGame> GetSchedule() const;
    std::vector<ScheduledGame> GetSortedSchedule() const;
    bool HasSchedule() const;
    bool IsScheduleLoading() const { return schedule_loading_; }
    std::string GetScheduleErrorMessage() const;
    bool WaitForSchedule(int timeout_ms = 2000);

    // Tournament Settings dialog & match override helpers
    void ClickTournament();
    void OpenTournamentDialog();
    void CloseTournamentDialog();
    bool IsTournamentDialogOpen() const { return show_tournament_modal_; }

    std::string GetCurrentMatchDropdownText() const;
    std::string GetNextMatchDropdownText() const;
    void SetCurrentMatchOverrideEnabled(bool enabled);
    void SetNextMatchOverrideEnabled(bool enabled);
    bool IsCurrentMatchOverridden() const;
    bool IsNextMatchOverridden() const;
    void SelectCurrentMatchOverride(int sorted_match_index);
    void SelectNextMatchOverride(int sorted_match_index);
    static std::string FormatScheduledGameLabel(const ScheduledGame& game);

    void SetPreferredCompetitionSlug(const std::string& slug);
    std::string GetPreferredCompetitionSlug() const;

    // Mock/Testing helpers
    void SetCompetitionsForTesting(const std::vector<CompetitionInfo>& competitions);
    void SetCompetitionErrorForTesting(const std::string& error_message);
    void SetCompetitionLoadingForTesting();

    // Button & menu actions (callable directly in unit tests or via ImGui buttons)
    void ClickReconnect();
    void ClickUIEditor();
    void ClickFeeds();
    void ClickQuit();
    void ConfirmQuit();
    void CancelQuit();

    void OpenConfigurationDialog();
    bool ConfirmOpenConfiguration(const std::string& new_config_path);
    void CancelOpenConfiguration();

    void OpenSettingsDialog();
    bool SaveSettingsDialog();
    void CancelSettingsDialog();

    void ClickStreamSettings();
    void OpenStreamSettingsDialog();
    bool SaveStreamSettingsDialog();
    void CancelStreamSettingsDialog();
    void SetDraftStreamSettings(bool enabled, int64_t latency_ms);
    bool IsStreamSettingsDialogOpen() const {
        return show_stream_settings_modal_;
    }
    bool GetDraftStreamDelayEnabled() const {
        return stream_delay_enabled_buf_;
    }
    int64_t GetDraftStreamLatencyMs() const {
        return static_cast<int64_t>(stream_latency_ms_buf_);
    }

    static constexpr size_t kFocusPlayerSlotCount = 2;

    /**
     * @brief Returns all focus player slots exposed by Stream Control.
     *
     * Each entry pairs the 0-based focus player slot index with its display
     * label (currently "Focus Player 1" and "Focus Player 2").
     */
    static std::vector<std::pair<size_t, std::string>>
    GetFocusPlayerSlotOptions();

    /**
     * @brief Returns the Stream Control display label for a slot index.
     */
    static std::string GetFocusPlayerSlotLabel(size_t slot_index);

    void ClickStreamControl();
    void OpenStreamControlDialog();
    void CloseStreamControlDialog();
    bool IsStreamControlDialogOpen() const {
        return show_stream_control_modal_;
    }
    std::vector<std::pair<int, std::string>> GetAvailableFocusPlayers() const;
    std::string GetFocusPlayerDropdownText(size_t slot_index) const;
    void SelectFocusPlayer(size_t slot_index, int player_id);
    int GetFocusPlayerId(size_t slot_index) const;

    /**
     * @brief Looks up the player currently assigned to a focus player slot.
     *
     * @param slot_index 0-based Stream Control focus player slot index.
     * @return The assigned PlayerSnapshot, or std::nullopt if unassigned/missing.
     */
    std::optional<PlayerSnapshot> GetFocusPlayer(size_t slot_index) const;

    /**
     * @brief Returns ordered eligible scenes configured for a window.
     */
    std::vector<const SceneConfig*> GetEligibleScenesForWindow(
        size_t window_index) const;

    /**
     * @brief Returns true if Stream Control should render a scene dropdown for a window.
     */
    bool ShouldShowWindowSceneDropdown(size_t window_index) const;

    /**
     * @brief Returns the display label for a window in Stream Control.
     */
    std::string GetWindowDisplayLabel(size_t window_index) const;

    /**
     * @brief Returns the current scene dropdown text for a window.
     */
    std::string GetWindowSceneDropdownText(size_t window_index) const;

    /**
     * @brief Selects an eligible scene to render in the given window.
     */
    bool SelectWindowScene(size_t window_index, int scene_id);

    /**
     * @brief Summary of a feed element in a window's active scene.
     */
    struct SceneFeedElementInfo {
        int flat_index = -1;
        std::string label;
        std::string feed_name;
    };

    /**
     * @brief Returns all feed elements in the given window's active scene.
     */
    std::vector<SceneFeedElementInfo> GetWindowSceneFeedElements(
        size_t window_index) const;

    /**
     * @brief Updates the feed source displayed by a feed element in the
     *        given window's active scene.
     */
    bool SelectWindowFeedElementSource(
        size_t window_index,
        int element_flat_index,
        const std::string& feed_name);

    void SetCallerDirectory(const std::string& dir) { caller_dir_ = dir; }
    const std::string& GetCallerDirectory() const { return caller_dir_; }

    void ClickAutomations();
    void OpenAutomationsDialog();
    void CloseAutomationsDialog();
    bool IsAutomationsDialogOpen() const {
        return show_automations_modal_;
    }

    // Color Correction dialog & profile helpers
    void ClickColorCorrection();
    void OpenColorCorrectionDialog();
    void CloseColorCorrectionDialog();
    bool IsColorCorrectionDialogOpen() const {
        return show_color_correction_modal_;
    }
    int AddColorProfile(const std::string& name = "");
    bool DeleteSelectedColorProfile();
    bool SelectColorProfile(int profile_id);
    int GetSelectedColorProfileId() const;
    const ColorProfileConfig* GetSelectedColorProfile() const;
    bool SetSelectedColorProfileName(const std::string& name);
    bool LoadSelectedColorProfileCube(
        const std::string& path,
        std::string* out_error = nullptr);
    bool SaveSelectedColorProfileCube(
        const std::string& path,
        std::string* out_error = nullptr) const;
    const Lut3D& GetActiveColorLut() const { return active_color_lut_; }
    std::string GetColorProfileCubePath(int profile_id) const;
    const std::vector<AutomationConfig>& GetAutomations() const {
        return ui_config_.automations;
    }

    /**
     * @brief Appends a new automation rule to the UI config.
     *
     * @param trigger Lifecycle trigger ("Game start" or "End of game").
     * @param delay_seconds Delay in seconds after trigger before executing.
     * @param action Action to execute.
     * @param window_id Target window ID (-1 defaults to first configured window).
     * @param scene_id Target scene ID (-1 defaults to first configured scene).
     * @return The generated unique automation ID (> 0).
     */
    int AddAutomation(
        AutomationTrigger trigger = AutomationTrigger::GameStart,
        float delay_seconds = 0.0f,
        AutomationActionType action = AutomationActionType::SetScene,
        int window_id = -1,
        int scene_id = -1);

    /**
     * @brief Removes an automation rule by ID.
     */
    bool RemoveAutomation(int automation_id);

    /**
     * @brief Updates an existing automation rule matching `updated.id`.
     */
    bool UpdateAutomation(const AutomationConfig& updated);

    /**
     * @brief Sets the audio output backend controlled by Stream Control.
     */
    void SetAudioOutput(IAudioOutput* audio_output);
    void SetAudioMixer(AudioMixer* audio_mixer);

    // Replay settings in Stream Control
    void SetReplayEnabled(bool enabled);
    bool IsReplayEnabled() const;
    void SetReplayBufferSeconds(int seconds);
    int GetReplayBufferSeconds() const;
    static std::string FormatReplayBufferDuration(int seconds);

    // Rendering / frame rate settings in Stream Control
    void SetVsyncEnabled(bool enabled);
    bool IsVsyncEnabled() const;
    void SetTargetFps(int fps);
    int GetTargetFps() const;

    // Spout settings in Stream Control
    std::vector<size_t> GetSpoutEligibleWindowIndices() const;
    bool SetWindowSpoutEnabled(size_t window_index, bool enabled);
    std::string GetSoundMixDropdownText() const;
    bool SelectSoundMix(int index);
    bool SelectSoundMixByName(const std::string& name);
    const std::string& GetSelectedSoundMixName() const {
        return selected_sound_mix_name_;
    }

    /**
     * @brief Refreshes the cached list of available audio output devices.
     */
    void RefreshAvailableAudioDevices();

    /**
     * @brief Sets the list of available audio output devices (for UI/tests).
     */
    void SetAvailableAudioDevices(const std::vector<std::string>& devices);

    /**
     * @brief Returns the cached list of available audio output devices.
     */
    const std::vector<std::string>& GetAvailableAudioDevices() const {
        return available_audio_devices_;
    }

    /**
     * @brief Selects the target audio output device (empty = system default).
     */
    bool SelectAudioOutputDevice(const std::string& device_name);

    /**
     * @brief Returns the currently selected audio output device name.
     */
    const std::string& GetSelectedAudioOutputDevice() const {
        return selected_audio_device_;
    }

    /**
     * @brief Returns the display text shown in the Output Device dropdown.
     */
    std::string GetAudioOutputDeviceDropdownText() const;

    /**
     * @brief Returns the last audio device selection error, if any.
     */
    const std::string& GetAudioOutputErrorMessage() const {
        return audio_output_error_message_;
    }

    /**
     * @brief Registers a callback invoked when the output device changes.
     */
    void SetOnAudioDeviceChangedCallback(
        std::function<void(const std::string&)> callback);

    void OpenAboutDialog();
    void CloseAboutDialog();

    // State inspection
    bool IsQuitConfirmationOpen() const { return show_quit_confirm_modal_; }
    bool IsQuitConfirmed() const { return quit_confirmed_; }
    bool IsInUIEditorMode() const { return in_ui_editor_mode_; }
    void SetUIEditorMode(bool enabled) { in_ui_editor_mode_ = enabled; }

    bool IsOpenConfigDialogOpen() const { return show_open_config_modal_; }
    bool IsSettingsDialogOpen() const { return show_settings_modal_; }
    bool IsAboutDialogOpen() const { return show_about_modal_; }
    const std::string& GetModalErrorMessage() const { return modal_error_message_; }

    // About metadata
    static const char* GetApplicationName();
    static const char* GetApplicationVersion();
    static const char* GetApplicationAuthor();

    // Draft settings accessors for Settings dialog & tests
    void SetDraftSettings(
        const std::string& host,
        int port,
        const std::string& ui_config_file,
        const std::string& default_profile_picture_url = "");
    const GlobalConfig& GetDraftSettings() const { return draft_settings_; }
    const std::string& GetGlobalConfigPath() const { return global_config_path_; }

private:
    void RenderMenuBar();
    void RenderStatusSection();
    void RenderMainButtons();
    void RenderModals();
    void RenderTournamentModal();
    void RenderStreamSettingsModal();
    void RenderStreamControlModal();
    void RenderAutomationsModal();
    void RenderColorCorrectionModal();
    void EnsureColorLutTexture();
    void SaveGlobalConfigQuiet();
    std::string GetWindowLabelById(int window_id) const;
    std::string GetSceneLabelById(int scene_id) const;
    void RenderFocusPlayerSelector(
        const char* label,
        const char* combo_id,
        size_t slot_index,
        const std::vector<std::pair<int, std::string>>& available_players);
    void RenderWindowSceneSelectors();
    void RenderSpoutSelectors();
    void RenderSoundMixSelector();
    void RenderAudioOutputSelector();
    void RenderTournamentMatchSelector(
        const char* label,
        const char* combo_id,
        const char* override_id,
        const std::string& preview_text,
        bool has_tournament,
        bool is_loading,
        const std::string& load_error,
        bool is_overridden,
        int effective_index,
        const std::vector<ScheduledGame>& sorted_schedule,
        const std::function<void(bool)>& on_toggle_override,
        const std::function<void(int)>& on_select_match);
    static std::string BrowseYamlFileDialog(const char* dialog_title);

    std::string GetCompetitionDropdownTextLocked() const;

    std::string global_config_path_;
    std::string caller_dir_;
    GlobalConfig& global_config_;
    UIConfig& ui_config_;
    LiveStateStore& state_store_;
    TcpConsumerClient& client_;
    Callbacks callbacks_;

    std::shared_ptr<LFStatsFetcher> stats_fetcher_;
    std::shared_ptr<IPlayLaserforceFetcher> iplay_fetcher_;
    uint64_t last_member_poll_version_{0};
    std::unordered_set<std::string> fetched_member_ids_;
    uint64_t last_sm5_role_poll_version_{0};
    std::unordered_set<std::string> fetched_sm5_role_ids_;
    uint64_t last_competition_role_poll_version_{0};
    std::unordered_set<std::string> fetched_competition_role_keys_;
    std::shared_ptr<std::atomic<bool>> is_alive_;
    mutable std::mutex competitions_mutex_;
    CompetitionLoadingState competition_state_{CompetitionLoadingState::kLoading};
    std::vector<CompetitionInfo> competitions_;
    int selected_competition_index_{-1};
    std::string preferred_competition_slug_;
    std::string competition_error_message_;

    bool in_ui_editor_mode_ = false;

    bool show_quit_confirm_modal_ = false;
    bool pending_open_quit_modal_ = false;
    bool quit_confirmed_ = false;

    bool show_open_config_modal_ = false;
    bool pending_open_config_modal_ = false;
    char open_config_path_buf_[512]{};

    bool show_settings_modal_ = false;
    bool pending_open_settings_modal_ = false;
    GlobalConfig draft_settings_;
    char settings_host_buf_[256]{};
    int settings_port_ = 8001;
    char settings_ui_file_buf_[512]{};
    char settings_default_picture_url_buf_[512]{};
    std::atomic<bool> details_loading_{false};

    mutable std::mutex schedule_mutex_;
    std::vector<ScheduledGame> schedule_;
    std::string schedule_error_message_;
    std::atomic<bool> schedule_loading_{false};

    bool show_tournament_modal_ = false;
    bool pending_open_tournament_modal_ = false;

    bool show_stream_settings_modal_ = false;
    bool pending_open_stream_settings_modal_ = false;
    bool stream_delay_enabled_buf_ = false;
    int stream_latency_ms_buf_ = 0;

    bool show_stream_control_modal_ = false;
    bool pending_open_stream_control_modal_ = false;
    IAudioOutput* audio_output_ = nullptr;
    AudioMixer* audio_mixer_ = nullptr;
    std::string selected_sound_mix_name_;
    std::vector<std::string> available_audio_devices_;
    std::string selected_audio_device_;
    std::string audio_output_error_message_;
    std::function<void(const std::string&)> on_audio_device_changed_callback_;

    bool show_about_modal_ = false;
    bool pending_open_about_modal_ = false;

    bool show_automations_modal_ = false;
    bool pending_open_automations_modal_ = false;

    bool show_color_correction_modal_ = false;
    bool pending_open_color_correction_modal_ = false;
    int selected_color_profile_index_ = -1;
    Lut3D active_color_lut_;
    unsigned int color_lut_texture_ = 0;
    bool color_lut_texture_dirty_ = true;
    std::string color_correction_error_;

    std::string modal_error_message_;
};

}  // namespace live_renderer

#endif  // LIVE_RENDERER_WINDOWS_MAIN_CONTROL_WINDOW_HPP_
