#include "live_renderer/windows/main_control_window.hpp"
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <thread>
#include <SDL.h>
#include <SDL_opengl.h>
#include <imgui.h>
#include "live_renderer/config/config_serializer.hpp"
#include "live_renderer/version.hpp"

#include "live_renderer/widgets/file_dialog.hpp"

namespace live_renderer {

namespace {
constexpr const char* kAppName = "LF Live Renderer";
constexpr const char* kAppAuthor = "EboMike";
}  // namespace

const char* MainControlWindow::GetApplicationName() {
    return kAppName;
}

const char* MainControlWindow::GetApplicationVersion() {
    return kLiveRendererVersion;
}

const char* MainControlWindow::GetApplicationAuthor() {
    return kAppAuthor;
}

MainControlWindow::MainControlWindow(
    const std::string& global_config_path,
    GlobalConfig& global_config,
    UIConfig& ui_config,
    LiveStateStore& state_store,
    TcpConsumerClient& client,
    std::shared_ptr<LFStatsFetcher> stats_fetcher,
    std::shared_ptr<IPlayLaserforceFetcher> iplay_fetcher)
    : global_config_path_(global_config_path),
      global_config_(global_config),
      ui_config_(ui_config),
      state_store_(state_store),
      client_(client),
      stats_fetcher_(std::move(stats_fetcher)),
      iplay_fetcher_(std::move(iplay_fetcher)),
      is_alive_(std::make_shared<std::atomic<bool>>(true)),
      draft_settings_(global_config) {
    std::snprintf(open_config_path_buf_, sizeof(open_config_path_buf_), "%s", global_config_path_.c_str());
    std::snprintf(settings_host_buf_, sizeof(settings_host_buf_), "%s", global_config_.host.c_str());
    settings_port_ = global_config_.port;
    std::snprintf(settings_ui_file_buf_, sizeof(settings_ui_file_buf_), "%s", global_config_.ui_config_file.c_str());
    std::snprintf(
        settings_default_picture_url_buf_,
        sizeof(settings_default_picture_url_buf_),
        "%s",
        global_config_.default_profile_picture_url.c_str());

    if (stats_fetcher_) {
        StartFetchCompetitions();
    }
}

MainControlWindow::~MainControlWindow() {
    if (color_lut_texture_ != 0 && SDL_GL_GetCurrentContext() != nullptr) {
        GLuint tex = color_lut_texture_;
        glDeleteTextures(1, &tex);
        color_lut_texture_ = 0;
    }
    if (is_alive_) {
        *is_alive_ = false;
    }
}

void MainControlWindow::SetCallbacks(Callbacks callbacks) {
    callbacks_ = std::move(callbacks);
}

void MainControlWindow::SetStatsFetcher(
    std::shared_ptr<LFStatsFetcher> fetcher,
    bool auto_fetch) {
    stats_fetcher_ = std::move(fetcher);
    last_sm5_role_poll_version_ = 0;
    last_competition_role_poll_version_ = 0;
    if (auto_fetch && stats_fetcher_) {
        StartFetchCompetitions();
    }
}

void MainControlWindow::SetIPlayLaserforceFetcher(
    std::shared_ptr<IPlayLaserforceFetcher> fetcher) {
    iplay_fetcher_ = std::move(fetcher);
    last_member_poll_version_ = 0;
}

void MainControlWindow::PollMemberDetailsFetches() {
    if (!iplay_fetcher_) return;
    const GameStateSnapshot snap = state_store_.GetSnapshot();
    if (snap.version == last_member_poll_version_) {
        return;
    }
    last_member_poll_version_ = snap.version;

    auto alive = is_alive_;
    for (const auto& [pid, player] : snap.players) {
        if (player.is_dummy || player.member_id.empty() ||
            player.member_details.has_value()) {
            continue;
        }
        if (!fetched_member_ids_.insert(player.member_id).second) {
            continue;
        }
        const std::string member_id = player.member_id;
        iplay_fetcher_->FetchMemberDetailsAsync(
            member_id,
            "",
            [this, alive, member_id](
                const MemberDetails& details, const std::string& error) {
                if (!alive || !*alive) return;
                if (error.empty()) {
                    state_store_.UpdatePlayerMemberDetails(member_id, details);
                }
            });
    }
}

void MainControlWindow::PollSm5RoleStatsFetches() {
    if (!stats_fetcher_ || !stats_fetcher_->CanQueryPlayerStats()) return;
    const GameStateSnapshot snap = state_store_.GetSnapshot();
    if (snap.version == last_sm5_role_poll_version_) {
        return;
    }
    last_sm5_role_poll_version_ = snap.version;

    std::vector<std::string> pending_ids;
    for (const auto& [pid, player] : snap.players) {
        if (player.is_dummy || player.sm5_role_stats.has_value()) {
            continue;
        }
        std::string query_id;
        if (!player.ipl_id.empty()) {
            query_id = player.ipl_id;
        } else if (!player.member_id.empty()) {
            query_id = player.member_id;
        } else if (!player.entity_id.empty() && player.entity_id[0] == '#') {
            query_id = player.entity_id;
        } else {
            continue;
        }
        if (!fetched_sm5_role_ids_.insert(query_id).second) {
            continue;
        }
        pending_ids.push_back(std::move(query_id));
    }

    if (pending_ids.empty()) {
        return;
    }

    auto alive = is_alive_;
    stats_fetcher_->FetchPlayerSm5RoleStatsAsync(
        pending_ids,
        [this, alive](
            const std::vector<PlayerSm5RoleStats>& results,
            const std::string& error) {
            if (!alive || !*alive) return;
            if (error.empty() && !results.empty()) {
                state_store_.UpdatePlayerSm5RoleStatsBatch(results);
            }
        });
}

void MainControlWindow::PollCompetitionRoleStatsFetches() {
    if (!stats_fetcher_ || !stats_fetcher_->CanQueryPlayerStats()) return;
    const GameStateSnapshot snap = state_store_.GetSnapshot();
    if (snap.version == last_competition_role_poll_version_) {
        return;
    }
    last_competition_role_poll_version_ = snap.version;

    auto to_lower_trim = [](const std::string& s) {
        size_t start = 0;
        while (start < s.size() &&
               std::isspace(static_cast<unsigned char>(s[start]))) {
            ++start;
        }
        size_t end = s.size();
        while (end > start &&
               std::isspace(static_cast<unsigned char>(s[end - 1]))) {
            --end;
        }
        std::string out;
        out.reserve(end - start);
        for (size_t i = start; i < end; ++i) {
            out.push_back(static_cast<char>(
                std::tolower(static_cast<unsigned char>(s[i]))));
        }
        return out;
    };

    const std::string game_type_low = to_lower_trim(snap.game_type);
    if (game_type_low != "sm5" && game_type_low != "space marines 5") {
        return;
    }

    const std::string comp_slug = snap.competition_slug;
    const std::string comp_low = to_lower_trim(comp_slug);

    std::vector<PlayerCompetitionRoleQuery> pending_queries;
    for (const auto& [pid, player] : snap.players) {
        if (player.is_dummy) {
            continue;
        }
        const std::string role_low = to_lower_trim(player.role);
        if (role_low != "commander" && role_low != "heavy" &&
            role_low != "scout" && role_low != "ammo" &&
            role_low != "medic") {
            continue;
        }
        if (player.competition_role_stats.has_value() &&
            to_lower_trim(player.competition_role_stats->competition_slug) ==
                comp_low &&
            to_lower_trim(player.competition_role_stats->role) == role_low) {
            continue;
        }

        std::string query_id;
        if (!player.ipl_id.empty()) {
            query_id = player.ipl_id;
        } else if (!player.member_id.empty()) {
            query_id = player.member_id;
        } else if (!player.entity_id.empty() && player.entity_id[0] == '#') {
            query_id = player.entity_id;
        } else {
            continue;
        }

        const std::string dedup_key =
            comp_low + "|" + role_low + "|" + to_lower_trim(query_id);
        if (!fetched_competition_role_keys_.insert(dedup_key).second) {
            continue;
        }
        pending_queries.push_back({query_id, role_low});
    }

    if (pending_queries.empty()) {
        return;
    }

    auto alive = is_alive_;
    stats_fetcher_->FetchPlayerCompetitionRoleStatsAsync(
        pending_queries,
        comp_slug,
        [this, alive](
            const std::vector<PlayerCompetitionRoleStats>& results,
            const std::string& error) {
            if (!alive || !*alive) return;
            if (error.empty() && !results.empty()) {
                state_store_.UpdatePlayerCompetitionRoleStatsBatch(results);
            }
        });
}

void MainControlWindow::StartFetchCompetitions() {
    {
        std::lock_guard<std::mutex> lock(competitions_mutex_);
        competition_state_ = CompetitionLoadingState::kLoading;
        competition_error_message_.clear();
    }

    if (!stats_fetcher_) {
        stats_fetcher_ = std::make_shared<LFStatsFetcher>();
    }

    auto alive = is_alive_;
    stats_fetcher_->FetchCompetitionsAsync(
        [this, alive](const std::vector<CompetitionInfo>& comps, const std::string& error) {
            if (!*alive) {
                return;
            }
            std::string auto_select_slug;
            {
                std::lock_guard<std::mutex> lock(competitions_mutex_);
                if (!error.empty()) {
                    competition_state_ = CompetitionLoadingState::kError;
                    competition_error_message_ = error;
                    competitions_.clear();
                    selected_competition_index_ = -1;
                } else {
                    competition_state_ = CompetitionLoadingState::kLoaded;
                    competitions_ = comps;
                    competition_error_message_.clear();
                    if (selected_competition_index_ >=
                        static_cast<int>(competitions_.size())) {
                        selected_competition_index_ = -1;
                    }
                    if (selected_competition_index_ < 0 &&
                        !preferred_competition_slug_.empty()) {
                        auto_select_slug = preferred_competition_slug_;
                    }
                }
            }
            if (!auto_select_slug.empty()) {
                SelectCompetitionBySlug(auto_select_slug);
            }
        });
}

bool MainControlWindow::WaitForCompetitionFetch(int timeout_ms) {
    const auto start = std::chrono::steady_clock::now();
    while (std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::steady_clock::now() - start).count() < timeout_ms) {
        {
            std::lock_guard<std::mutex> lock(competitions_mutex_);
            if (competition_state_ != CompetitionLoadingState::kLoading) {
                return true;
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return false;
}

CompetitionLoadingState MainControlWindow::GetCompetitionLoadingState() const {
    std::lock_guard<std::mutex> lock(competitions_mutex_);
    return competition_state_;
}

std::string MainControlWindow::GetCompetitionDropdownTextLocked() const {
    switch (competition_state_) {
        case CompetitionLoadingState::kLoading:
            return "Loading...";
        case CompetitionLoadingState::kError:
            return "ERROR";
        case CompetitionLoadingState::kLoaded:
        default:
            if (selected_competition_index_ >= 0 &&
                selected_competition_index_ < static_cast<int>(competitions_.size())) {
                return competitions_[selected_competition_index_].GetName();
            }
            return "Social";
    }
}

std::string MainControlWindow::GetCompetitionDropdownText() const {
    std::lock_guard<std::mutex> lock(competitions_mutex_);
    return GetCompetitionDropdownTextLocked();
}

std::vector<CompetitionInfo> MainControlWindow::GetCompetitions() const {
    std::lock_guard<std::mutex> lock(competitions_mutex_);
    return competitions_;
}

const CompetitionInfo* MainControlWindow::GetSelectedCompetition() const {
    std::lock_guard<std::mutex> lock(competitions_mutex_);
    if (selected_competition_index_ >= 0 &&
        selected_competition_index_ < static_cast<int>(competitions_.size())) {
        return &competitions_[selected_competition_index_];
    }
    return nullptr;
}

int MainControlWindow::GetSelectedCompetitionIndex() const {
    std::lock_guard<std::mutex> lock(competitions_mutex_);
    return selected_competition_index_;
}

std::string MainControlWindow::GetSelectedCompetitionSlug() const {
    std::lock_guard<std::mutex> lock(competitions_mutex_);
    if (selected_competition_index_ >= 0 &&
        selected_competition_index_ < static_cast<int>(competitions_.size())) {
        return competitions_[selected_competition_index_].GetSlug();
    }
    return "";
}

std::string MainControlWindow::GetCompetitionErrorMessage() const {
    std::lock_guard<std::mutex> lock(competitions_mutex_);
    return competition_error_message_;
}

void MainControlWindow::SelectCompetition(int index) {
    CompetitionInfo comp_to_notify;
    bool notify = false;
    bool notify_cleared = false;
    {
        std::lock_guard<std::mutex> lock(competitions_mutex_);
        if (index >= 0 && index < static_cast<int>(competitions_.size())) {
            selected_competition_index_ = index;
            comp_to_notify = competitions_[index];
            preferred_competition_slug_ = comp_to_notify.GetSlug();
            notify = true;
        } else if (index < 0) {
            selected_competition_index_ = -1;
            preferred_competition_slug_.clear();
            {
                std::lock_guard<std::mutex> sched_lock(schedule_mutex_);
                schedule_.clear();
                schedule_error_message_.clear();
            }
            schedule_loading_ = false;
            state_store_.ClearCompetition();
            notify_cleared = true;
        }
    }
    if (notify) {
        {
            std::lock_guard<std::mutex> sched_lock(schedule_mutex_);
            schedule_.clear();
            schedule_error_message_.clear();
        }
        state_store_.SetCompetition(
            comp_to_notify.GetName(), {}, comp_to_notify.GetSlug());
        LoadCompetitionDetails(comp_to_notify.GetSlug());
        if (callbacks_.on_competition_selected) {
            callbacks_.on_competition_selected(comp_to_notify);
        }
    } else if (notify_cleared && callbacks_.on_competition_selected) {
        callbacks_.on_competition_selected(CompetitionInfo{});
    }
}

bool MainControlWindow::SelectCompetitionBySlug(const std::string& slug) {
    if (slug.empty()) {
        SelectCompetition(-1);
        return true;
    }
    CompetitionInfo comp_to_notify;
    bool notify = false;
    {
        std::lock_guard<std::mutex> lock(competitions_mutex_);
        for (size_t i = 0; i < competitions_.size(); ++i) {
            if (competitions_[i].GetSlug() == slug) {
                selected_competition_index_ = static_cast<int>(i);
                comp_to_notify = competitions_[i];
                preferred_competition_slug_ = slug;
                notify = true;
                break;
            }
        }
    }
    if (notify) {
        {
            std::lock_guard<std::mutex> sched_lock(schedule_mutex_);
            schedule_.clear();
            schedule_error_message_.clear();
        }
        state_store_.SetCompetition(
            comp_to_notify.GetName(), {}, comp_to_notify.GetSlug());
        LoadCompetitionDetails(comp_to_notify.GetSlug());
        if (callbacks_.on_competition_selected) {
            callbacks_.on_competition_selected(comp_to_notify);
        }
        return true;
    }
    return false;
}

void MainControlWindow::SetPreferredCompetitionSlug(const std::string& slug) {
    bool is_loaded = false;
    {
        std::lock_guard<std::mutex> lock(competitions_mutex_);
        preferred_competition_slug_ = slug;
        is_loaded = (competition_state_ == CompetitionLoadingState::kLoaded);
    }
    if (is_loaded && !slug.empty()) {
        SelectCompetitionBySlug(slug);
    }
}

std::string MainControlWindow::GetPreferredCompetitionSlug() const {
    std::lock_guard<std::mutex> lock(competitions_mutex_);
    return preferred_competition_slug_;
}

void MainControlWindow::LoadCompetitionDetails(const std::string& slug) {
    if (slug.empty() || !stats_fetcher_) return;
    details_loading_ = true;
    auto alive = is_alive_;
    stats_fetcher_->FetchCompetitionPlayerDetailsAsync(
        slug,
        [this, alive](const std::vector<CompetitionPlayerInfo>& players,
                      const std::string& error) {
            if (!alive || !*alive) return;
            details_loading_ = false;
            if (error.empty() && !players.empty()) {
                std::vector<PlayerDetailsUpdate> updates;
                updates.reserve(players.size());
                for (const auto& p : players) {
                    updates.push_back({
                        p.entity_id,
                        p.player_name,
                        p.picture_url,
                        p.team_name,
                        p.team_logo_url
                    });
                }
                state_store_.UpdateCompetitionPlayerDetails(updates);
            }
        });
    stats_fetcher_->FetchCompetitionTeamsAsync(
        slug,
        [this, alive](const std::vector<CompetitionTeam>& teams,
                      const std::string& error) {
            if (!alive || !*alive) return;
            if (error.empty()) {
                state_store_.SetCompetitionTeams(teams);
            }
        });
    FetchTournamentSchedule(slug);
}

void MainControlWindow::FetchTournamentSchedule(
    const std::string& tournament_slug) {
    if (tournament_slug.empty() || !stats_fetcher_) return;
    {
        std::lock_guard<std::mutex> lock(schedule_mutex_);
        schedule_error_message_.clear();
    }
    schedule_loading_ = true;
    auto alive = is_alive_;
    stats_fetcher_->FetchTournamentScheduleAsync(
        tournament_slug,
        [this, alive](const std::vector<ScheduledGame>& games,
                      const std::string& error) {
            if (!alive || !*alive) return;
            {
                std::lock_guard<std::mutex> lock(schedule_mutex_);
                if (error.empty()) {
                    schedule_ = games;
                    schedule_error_message_.clear();
                } else {
                    schedule_.clear();
                    schedule_error_message_ = error;
                }
            }
            if (error.empty()) {
                state_store_.SetCompetitionSchedule(games);
            } else {
                state_store_.SetCompetitionSchedule({});
            }
            schedule_loading_ = false;
            if (error.empty() && callbacks_.on_schedule_loaded) {
                callbacks_.on_schedule_loaded(games);
            }
        });
}

std::vector<ScheduledGame> MainControlWindow::GetSchedule() const {
    std::lock_guard<std::mutex> lock(schedule_mutex_);
    return schedule_;
}

std::vector<ScheduledGame> MainControlWindow::GetSortedSchedule() const {
    return state_store_.GetSortedSchedule();
}

bool MainControlWindow::HasSchedule() const {
    std::lock_guard<std::mutex> lock(schedule_mutex_);
    return !schedule_.empty();
}

std::string MainControlWindow::GetScheduleErrorMessage() const {
    std::lock_guard<std::mutex> lock(schedule_mutex_);
    return schedule_error_message_;
}

bool MainControlWindow::WaitForSchedule(int timeout_ms) {
    auto start = std::chrono::steady_clock::now();
    while (schedule_loading_) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - start).count();
        if (elapsed >= timeout_ms) {
            return false;
        }
    }
    return true;
}

bool MainControlWindow::WaitForCompetitionDetails(int timeout_ms) {
    auto start = std::chrono::steady_clock::now();
    while (details_loading_ || schedule_loading_) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - start).count();
        if (elapsed >= timeout_ms) {
            return false;
        }
    }
    return true;
}

void MainControlWindow::SetCompetitionsForTesting(const std::vector<CompetitionInfo>& competitions) {
    std::lock_guard<std::mutex> lock(competitions_mutex_);
    competitions_ = competitions;
    competition_state_ = CompetitionLoadingState::kLoaded;
    competition_error_message_.clear();
    if (selected_competition_index_ >= static_cast<int>(competitions_.size())) {
        selected_competition_index_ = -1;
    }
}

void MainControlWindow::SetCompetitionErrorForTesting(const std::string& error_message) {
    std::lock_guard<std::mutex> lock(competitions_mutex_);
    competition_state_ = CompetitionLoadingState::kError;
    competition_error_message_ = error_message;
    competitions_.clear();
    selected_competition_index_ = -1;
}

void MainControlWindow::SetCompetitionLoadingForTesting() {
    std::lock_guard<std::mutex> lock(competitions_mutex_);
    competition_state_ = CompetitionLoadingState::kLoading;
    competition_error_message_.clear();
}

ConnectionStatus MainControlWindow::GetConnectionStatus() const {
    return client_.GetStatus();
}

std::string MainControlWindow::GetConnectionStatusText() const {
    const std::string endpoint = client_.GetHost() + ":" + std::to_string(client_.GetPort());
    switch (client_.GetStatus()) {
        case ConnectionStatus::Connected:
            return "Connected (" + endpoint + ")";
        case ConnectionStatus::Connecting:
            return "Connecting (" + endpoint + ")...";
        case ConnectionStatus::Disconnected:
        default:
            return "Disconnected (" + endpoint + ")";
    }
}

std::array<float, 4> MainControlWindow::GetConnectionStatusColor() const {
    switch (client_.GetStatus()) {
        case ConnectionStatus::Connected:
            return {0.18f, 0.80f, 0.44f, 1.0f};  // Green
        case ConnectionStatus::Connecting:
            return {0.95f, 0.61f, 0.07f, 1.0f};  // Amber
        case ConnectionStatus::Disconnected:
        default:
            return {0.91f, 0.30f, 0.24f, 1.0f};  // Red
    }
}

void MainControlWindow::ClickReconnect() {
    state_store_.ClearState();
    client_.Reconnect();
    if (callbacks_.on_reconnect) {
        callbacks_.on_reconnect();
    }
}

void MainControlWindow::ClickUIEditor() {
    in_ui_editor_mode_ = true;
    if (callbacks_.on_enter_ui_editor) {
        callbacks_.on_enter_ui_editor();
    }
}

void MainControlWindow::ClickQuit() {
    show_quit_confirm_modal_ = true;
    pending_open_quit_modal_ = true;
}

void MainControlWindow::ConfirmQuit() {
    show_quit_confirm_modal_ = false;
    pending_open_quit_modal_ = false;
    quit_confirmed_ = true;
}

void MainControlWindow::CancelQuit() {
    show_quit_confirm_modal_ = false;
    pending_open_quit_modal_ = false;
}

void MainControlWindow::OpenConfigurationDialog() {
    modal_error_message_.clear();
    std::snprintf(open_config_path_buf_, sizeof(open_config_path_buf_), "%s", global_config_path_.c_str());
    show_open_config_modal_ = true;
    pending_open_config_modal_ = true;
}

bool MainControlWindow::ConfirmOpenConfiguration(const std::string& new_config_path) {
    if (new_config_path.empty()) {
        modal_error_message_ = "Configuration file path cannot be empty.";
        return false;
    }

    GlobalConfig loaded_global;
    std::string load_err;
    if (!ConfigSerializer::LoadGlobalConfig(
            new_config_path, loaded_global, &load_err)) {
        modal_error_message_ =
            "Failed to load configuration file: " + load_err;
        return false;
    }
    ConfigSerializer::ResolveGlobalConfigPaths(
        loaded_global, new_config_path, caller_dir_);

    UIConfig loaded_ui;
    std::string ui_err;
    if (!ConfigSerializer::LoadUIConfig(
            loaded_global.ui_config_file, loaded_ui, &ui_err)) {
        modal_error_message_ =
            "Failed to load UI configuration file: " + ui_err;
        return false;
    }

    global_config_path_ = new_config_path;
    global_config_ = loaded_global;
    ui_config_ = loaded_ui;
    selected_sound_mix_name_.clear();

    // Reset entire program state and reconnect to configured server
    in_ui_editor_mode_ = false;
    state_store_.ClearState();
    client_.UpdateTarget(global_config_.host, global_config_.port);

    if (callbacks_.on_open_configuration) {
        callbacks_.on_open_configuration(new_config_path);
    }

    modal_error_message_.clear();
    show_open_config_modal_ = false;
    pending_open_config_modal_ = false;
    return true;
}

void MainControlWindow::CancelOpenConfiguration() {
    modal_error_message_.clear();
    show_open_config_modal_ = false;
    pending_open_config_modal_ = false;
}

void MainControlWindow::OpenSettingsDialog() {
    modal_error_message_.clear();
    draft_settings_ = global_config_;
    std::snprintf(settings_host_buf_, sizeof(settings_host_buf_), "%s", draft_settings_.host.c_str());
    settings_port_ = draft_settings_.port;
    std::snprintf(settings_ui_file_buf_, sizeof(settings_ui_file_buf_), "%s", draft_settings_.ui_config_file.c_str());
    std::snprintf(
        settings_default_picture_url_buf_,
        sizeof(settings_default_picture_url_buf_),
        "%s",
        draft_settings_.default_profile_picture_url.c_str());
    show_settings_modal_ = true;
    pending_open_settings_modal_ = true;
}

void MainControlWindow::SetDraftSettings(
    const std::string& host,
    int port,
    const std::string& ui_config_file,
    const std::string& default_profile_picture_url) {
    draft_settings_.host = host;
    draft_settings_.port = port;
    draft_settings_.ui_config_file = ui_config_file;
    if (!default_profile_picture_url.empty()) {
        draft_settings_.default_profile_picture_url = default_profile_picture_url;
    }
    std::snprintf(settings_host_buf_, sizeof(settings_host_buf_), "%s", host.c_str());
    settings_port_ = port;
    std::snprintf(settings_ui_file_buf_, sizeof(settings_ui_file_buf_), "%s", ui_config_file.c_str());
    std::snprintf(
        settings_default_picture_url_buf_,
        sizeof(settings_default_picture_url_buf_),
        "%s",
        draft_settings_.default_profile_picture_url.c_str());
}

bool MainControlWindow::SaveSettingsDialog() {
    draft_settings_.host = settings_host_buf_;
    draft_settings_.port = settings_port_;
    draft_settings_.ui_config_file = settings_ui_file_buf_;
    draft_settings_.default_profile_picture_url = settings_default_picture_url_buf_;

    if (draft_settings_.host.empty()) {
        modal_error_message_ = "Server IP / Host cannot be empty.";
        return false;
    }
    if (draft_settings_.port <= 0 || draft_settings_.port > 65535) {
        modal_error_message_ = "Consumer Port must be between 1 and 65535.";
        return false;
    }
    if (draft_settings_.ui_config_file.empty()) {
        modal_error_message_ = "UI Configuration File cannot be empty.";
        return false;
    }

    if (!ConfigSerializer::SaveGlobalConfig(global_config_path_, draft_settings_)) {
        modal_error_message_ = "Failed to save configuration file: " + global_config_path_;
        return false;
    }

    const bool target_changed =
        (global_config_.host != draft_settings_.host) ||
        (global_config_.port != draft_settings_.port);
    const bool ui_file_changed =
        (global_config_.ui_config_file != draft_settings_.ui_config_file);

    global_config_ = draft_settings_;
    ConfigSerializer::ResolveGlobalConfigPaths(
        global_config_, global_config_path_, caller_dir_);
    state_store_.SetDefaultProfilePictureUrl(global_config_.default_profile_picture_url);

    if (ui_file_changed) {
        UIConfig loaded_ui;
        if (ConfigSerializer::LoadUIConfig(global_config_.ui_config_file, loaded_ui)) {
            ui_config_ = loaded_ui;
        }
    }

    if (target_changed) {
        state_store_.ClearState();
        client_.UpdateTarget(global_config_.host, global_config_.port);
    }

    if (callbacks_.on_save_settings) {
        callbacks_.on_save_settings(global_config_);
    }

    modal_error_message_.clear();
    show_settings_modal_ = false;
    pending_open_settings_modal_ = false;
    return true;
}

void MainControlWindow::CancelSettingsDialog() {
    modal_error_message_.clear();
    show_settings_modal_ = false;
    pending_open_settings_modal_ = false;
}

void MainControlWindow::OpenAboutDialog() {
    show_about_modal_ = true;
    pending_open_about_modal_ = true;
}

void MainControlWindow::CloseAboutDialog() {
    show_about_modal_ = false;
    pending_open_about_modal_ = false;
}

void MainControlWindow::ClickTournament() {
    OpenTournamentDialog();
}

void MainControlWindow::OpenTournamentDialog() {
    show_tournament_modal_ = true;
    pending_open_tournament_modal_ = true;
}

void MainControlWindow::CloseTournamentDialog() {
    show_tournament_modal_ = false;
    pending_open_tournament_modal_ = false;
}

std::string MainControlWindow::FormatScheduledGameLabel(
    const ScheduledGame& game) {
    const auto& teams = game.GetTeamNames();
    std::string teams_str;
    for (size_t i = 0; i < teams.size(); ++i) {
        if (i > 0) {
            teams_str += " vs ";
        }
        teams_str += teams[i];
    }
    const std::string& name = game.GetGameName();
    if (!name.empty() && !teams_str.empty()) {
        return name + ": " + teams_str;
    }
    if (!name.empty()) {
        return name;
    }
    if (!teams_str.empty()) {
        return teams_str;
    }
    return "(unnamed game)";
}

std::string MainControlWindow::GetCurrentMatchDropdownText() const {
    if (GetSelectedCompetitionIndex() < 0) {
        return "(not set)";
    }
    if (schedule_loading_) {
        return "Loading...";
    }
    {
        std::lock_guard<std::mutex> lock(schedule_mutex_);
        if (!schedule_error_message_.empty()) {
            return "ERROR";
        }
    }
    const auto sorted_schedule = state_store_.GetSortedSchedule();
    const int idx = state_store_.GetEffectiveCurrentMatchIndex();
    if (idx >= 0 && idx < static_cast<int>(sorted_schedule.size())) {
        return FormatScheduledGameLabel(sorted_schedule[idx]);
    }
    return state_store_.GetCurrentMatchOverride().has_value()
        ? "(not set)"
        : "(tournament over)";
}

std::string MainControlWindow::GetNextMatchDropdownText() const {
    if (GetSelectedCompetitionIndex() < 0) {
        return "(not set)";
    }
    if (schedule_loading_) {
        return "Loading...";
    }
    {
        std::lock_guard<std::mutex> lock(schedule_mutex_);
        if (!schedule_error_message_.empty()) {
            return "ERROR";
        }
    }
    const auto sorted_schedule = state_store_.GetSortedSchedule();
    const int idx = state_store_.GetEffectiveNextMatchIndex();
    if (idx >= 0 && idx < static_cast<int>(sorted_schedule.size())) {
        return FormatScheduledGameLabel(sorted_schedule[idx]);
    }
    return state_store_.GetNextMatchOverride().has_value()
        ? "(not set)"
        : "(no more games)";
}

void MainControlWindow::SetCurrentMatchOverrideEnabled(bool enabled) {
    if (enabled) {
        if (!state_store_.GetCurrentMatchOverride().has_value()) {
            state_store_.SetCurrentMatchOverride(
                state_store_.GetEffectiveCurrentMatchIndex());
        }
    } else {
        state_store_.SetCurrentMatchOverride(std::nullopt);
    }
}

void MainControlWindow::SetNextMatchOverrideEnabled(bool enabled) {
    if (enabled) {
        if (!state_store_.GetNextMatchOverride().has_value()) {
            state_store_.SetNextMatchOverride(
                state_store_.GetEffectiveNextMatchIndex());
        }
    } else {
        state_store_.SetNextMatchOverride(std::nullopt);
    }
}

bool MainControlWindow::IsCurrentMatchOverridden() const {
    return state_store_.GetCurrentMatchOverride().has_value();
}

bool MainControlWindow::IsNextMatchOverridden() const {
    return state_store_.GetNextMatchOverride().has_value();
}

void MainControlWindow::SelectCurrentMatchOverride(int sorted_match_index) {
    state_store_.SetCurrentMatchOverride(sorted_match_index);
}

void MainControlWindow::SelectNextMatchOverride(int sorted_match_index) {
    state_store_.SetNextMatchOverride(sorted_match_index);
}

std::string MainControlWindow::BrowseYamlFileDialog(const char* dialog_title) {
    static const char kFilter[] =
        "YAML Configuration (*.yaml;*.yml)\0"
        "*.yaml;*.yml\0"
        "All Files (*.*)\0*.*\0";
    return FileDialog::ShowOpenFileDialog(dialog_title, kFilter);
}

void MainControlWindow::RenderImGui() {
    PollMemberDetailsFetches();
    PollSm5RoleStatsFetches();
    PollCompetitionRoleStatsFetches();
    RenderMenuBar();

    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->WorkPos);
    ImGui::SetNextWindowSize(viewport->WorkSize);

    constexpr ImGuiWindowFlags kWindowFlags =
        ImGuiWindowFlags_NoDecoration |
        ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoSavedSettings;

    if (ImGui::Begin("LF Live Renderer Control", nullptr, kWindowFlags)) {
        ImGui::Spacing();
        RenderStatusSection();
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
        RenderMainButtons();
        RenderModals();
    }
    ImGui::End();
}

void MainControlWindow::RenderMenuBar() {
    if (ImGui::BeginMainMenuBar()) {
        if (ImGui::BeginMenu("File")) {
            if (ImGui::MenuItem("Open configuration")) {
                OpenConfigurationDialog();
            }
            if (ImGui::MenuItem("Settings")) {
                OpenSettingsDialog();
            }
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Help")) {
            if (ImGui::MenuItem("About")) {
                OpenAboutDialog();
            }
            ImGui::EndMenu();
        }
        ImGui::EndMainMenuBar();
    }
}

void MainControlWindow::RenderStatusSection() {
    const auto color = GetConnectionStatusColor();
    const std::string status_text = GetConnectionStatusText();

    ImGui::TextUnformatted("Connection Status:");
    ImGui::SameLine();

    // Draw colored status indicator circle
    ImDrawList* draw_list = ImGui::GetWindowDrawList();
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    const float radius = ImGui::GetTextLineHeight() * 0.40f;
    const ImVec2 center(pos.x + radius + 2.0f, pos.y + ImGui::GetTextLineHeight() * 0.50f);
    draw_list->AddCircleFilled(
        center,
        radius,
        ImGui::ColorConvertFloat4ToU32(ImVec4(color[0], color[1], color[2], color[3])));
    ImGui::Dummy(ImVec2(radius * 2.5f, ImGui::GetTextLineHeight()));
    ImGui::SameLine();

    ImGui::TextColored(ImVec4(color[0], color[1], color[2], color[3]), "%s", status_text.c_str());
}

void MainControlWindow::ClickFeeds() {
    if (callbacks_.on_open_feeds) {
        callbacks_.on_open_feeds();
    }
}

void MainControlWindow::RenderMainButtons() {
    const float button_width = ImGui::GetContentRegionAvail().x;
    const ImVec2 button_size(button_width, 36.0f);

    if (ImGui::Button("Reconnect", button_size)) {
        ClickReconnect();
    }
    ImGui::Spacing();

    if (ImGui::Button("Tournament", button_size)) {
        ClickTournament();
    }
    ImGui::Spacing();

    if (ImGui::Button("UI Editor", button_size)) {
        ClickUIEditor();
    }
    ImGui::Spacing();

    if (ImGui::Button("Feeds", button_size)) {
        ClickFeeds();
    }
    ImGui::Spacing();

    if (ImGui::Button("Stream Settings", button_size)) {
        ClickStreamSettings();
    }
    ImGui::Spacing();

    if (ImGui::Button("Stream Control", button_size)) {
        ClickStreamControl();
    }
    ImGui::Spacing();

    if (ImGui::Button("Automations", button_size)) {
        ClickAutomations();
    }
    ImGui::Spacing();

    if (ImGui::Button("Color Correction", button_size)) {
        ClickColorCorrection();
    }
    ImGui::Spacing();

    if (ImGui::Button("Quit", button_size)) {
        ClickQuit();
    }
}

void MainControlWindow::RenderModals() {
    // Quit Confirmation Modal
    if (pending_open_quit_modal_) {
        ImGui::OpenPopup("Confirm Quit");
        pending_open_quit_modal_ = false;
    }
    if (ImGui::BeginPopupModal("Confirm Quit", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted("Are you sure you want to quit LF Live Renderer?");
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        if (ImGui::Button("Quit", ImVec2(120.0f, 0.0f))) {
            ConfirmQuit();
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(120.0f, 0.0f))) {
            CancelQuit();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    // Open Configuration Modal
    if (pending_open_config_modal_) {
        ImGui::OpenPopup("Open Configuration");
        pending_open_config_modal_ = false;
    }
    if (ImGui::BeginPopupModal("Open Configuration", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted("Global Configuration YAML File:");
        const bool open_valid =
            FileDialog::IsValidPath(open_config_path_buf_);
        if (!open_valid) {
            ImGui::PushStyleColor(
                ImGuiCol_Text, ImVec4(1.0f, 0.35f, 0.35f, 1.0f));
            ImGui::PushStyleColor(
                ImGuiCol_Border, ImVec4(0.9f, 0.25f, 0.25f, 1.0f));
        }
        ImGui::SetNextItemWidth(280.0f);
        ImGui::InputText(
            "##open_config_path",
            open_config_path_buf_,
            sizeof(open_config_path_buf_));
        if (ImGui::IsItemDeactivated()) {
            std::string norm =
                FileDialog::NormalizePath(open_config_path_buf_);
            std::snprintf(
                open_config_path_buf_,
                sizeof(open_config_path_buf_),
                "%s",
                norm.c_str());
        }
        if (!open_valid) {
            ImGui::PopStyleColor(2);
        }
        ImGui::SameLine();
        if (ImGui::Button("Browse...")) {
            std::string picked =
                BrowseYamlFileDialog("Open Global Configuration File");
            if (!picked.empty()) {
                std::snprintf(
                    open_config_path_buf_,
                    sizeof(open_config_path_buf_),
                    "%s",
                    picked.c_str());
            }
        }

        if (!modal_error_message_.empty()) {
            ImGui::Spacing();
            ImGui::TextColored(ImVec4(0.95f, 0.30f, 0.25f, 1.0f), "%s", modal_error_message_.c_str());
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        if (ImGui::Button("Open", ImVec2(120.0f, 0.0f))) {
            if (ConfirmOpenConfiguration(open_config_path_buf_)) {
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(120.0f, 0.0f))) {
            CancelOpenConfiguration();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    // Settings Modal
    if (pending_open_settings_modal_) {
        ImGui::OpenPopup("Settings");
        pending_open_settings_modal_ = false;
    }
    if (ImGui::BeginPopupModal("Settings", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::SetNextItemWidth(260.0f);
        ImGui::InputText("Server IP / Host", settings_host_buf_, sizeof(settings_host_buf_));

        ImGui::SetNextItemWidth(260.0f);
        ImGui::InputInt("Consumer Port", &settings_port_);

        const std::filesystem::path cfg_p(global_config_path_);
        const std::string cfg_dir =
            cfg_p.has_parent_path() ? cfg_p.parent_path().string() : ".";
        const bool ui_valid =
            FileDialog::IsValidPath(settings_ui_file_buf_, cfg_dir);
        if (!ui_valid) {
            ImGui::PushStyleColor(
                ImGuiCol_Text, ImVec4(1.0f, 0.35f, 0.35f, 1.0f));
            ImGui::PushStyleColor(
                ImGuiCol_Border, ImVec4(0.9f, 0.25f, 0.25f, 1.0f));
        }
        ImGui::SetNextItemWidth(260.0f);
        ImGui::InputText(
            "UI Configuration File",
            settings_ui_file_buf_,
            sizeof(settings_ui_file_buf_));
        if (ImGui::IsItemDeactivated()) {
            std::string norm =
                FileDialog::NormalizePath(settings_ui_file_buf_, cfg_dir);
            std::snprintf(
                settings_ui_file_buf_,
                sizeof(settings_ui_file_buf_),
                "%s",
                norm.c_str());
        }
        if (!ui_valid) {
            ImGui::PopStyleColor(2);
        }
        ImGui::SameLine();
        if (ImGui::Button("Browse...##browse_ui")) {
            std::string picked =
                BrowseYamlFileDialog("Select UI Configuration File");
            if (!picked.empty()) {
                picked = FileDialog::NormalizePath(picked, cfg_dir);
                std::snprintf(
                    settings_ui_file_buf_,
                    sizeof(settings_ui_file_buf_),
                    "%s",
                    picked.c_str());
            }
        }

        ImGui::SetNextItemWidth(260.0f);
        ImGui::InputText(
            "Default Profile Picture URL",
            settings_default_picture_url_buf_,
            sizeof(settings_default_picture_url_buf_));

        if (!modal_error_message_.empty()) {
            ImGui::Spacing();
            ImGui::TextColored(ImVec4(0.95f, 0.30f, 0.25f, 1.0f), "%s", modal_error_message_.c_str());
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        if (ImGui::Button("Save", ImVec2(120.0f, 0.0f))) {
            if (SaveSettingsDialog()) {
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(120.0f, 0.0f))) {
            CancelSettingsDialog();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    // About Modal
    if (pending_open_about_modal_) {
        ImGui::OpenPopup("About");
        pending_open_about_modal_ = false;
    }
    if (ImGui::BeginPopupModal("About", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::Text("Application: %s", kAppName);
        ImGui::Text("Version: %s", kLiveRendererVersion);
        ImGui::Text("Author: %s", kAppAuthor);
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        if (ImGui::Button("OK", ImVec2(120.0f, 0.0f))) {
            CloseAboutDialog();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    RenderTournamentModal();
    RenderStreamSettingsModal();
    RenderStreamControlModal();
    RenderAutomationsModal();
    RenderColorCorrectionModal();
}

void MainControlWindow::ClickStreamSettings() {
    OpenStreamSettingsDialog();
}

void MainControlWindow::OpenStreamSettingsDialog() {
    stream_delay_enabled_buf_ = global_config_.stream_realtime_delay;
    stream_latency_ms_buf_ = static_cast<int>(
        std::max<int64_t>(0, global_config_.stream_latency_ms));
    modal_error_message_.clear();
    show_stream_settings_modal_ = true;
    pending_open_stream_settings_modal_ = true;
}

void MainControlWindow::SetDraftStreamSettings(
    bool enabled,
    int64_t latency_ms) {
    stream_delay_enabled_buf_ = enabled;
    stream_latency_ms_buf_ = static_cast<int>(std::max<int64_t>(0, latency_ms));
}

bool MainControlWindow::SaveStreamSettingsDialog() {
    global_config_.stream_realtime_delay = stream_delay_enabled_buf_;
    global_config_.stream_latency_ms =
        std::max<int64_t>(0, static_cast<int64_t>(stream_latency_ms_buf_));

    if (!global_config_path_.empty()) {
        if (!ConfigSerializer::SaveGlobalConfig(
                global_config_path_, global_config_)) {
            modal_error_message_ =
                "Failed to save global config to: " + global_config_path_;
            return false;
        }
    }

    if (callbacks_.on_stream_settings_changed) {
        callbacks_.on_stream_settings_changed(
            global_config_.stream_realtime_delay,
            global_config_.stream_latency_ms);
    }

    show_stream_settings_modal_ = false;
    pending_open_stream_settings_modal_ = false;
    return true;
}

void MainControlWindow::CancelStreamSettingsDialog() {
    show_stream_settings_modal_ = false;
    pending_open_stream_settings_modal_ = false;
    modal_error_message_.clear();
}

void MainControlWindow::RenderStreamSettingsModal() {
    if (pending_open_stream_settings_modal_) {
        ImGui::OpenPopup("Stream Settings");
        pending_open_stream_settings_modal_ = false;
    }

    bool modal_open = true;
    if (ImGui::BeginPopupModal(
            "Stream Settings",
            &modal_open,
            ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::Checkbox("Add realtime delay", &stream_delay_enabled_buf_);

        if (stream_delay_enabled_buf_) {
            ImGui::Spacing();
            ImGui::SetNextItemWidth(180.0f);
            if (ImGui::InputInt(
                    "Stream Latency (ms)",
                    &stream_latency_ms_buf_,
                    100,
                    1000)) {
                stream_latency_ms_buf_ = std::max(0, stream_latency_ms_buf_);
            }
        }

        if (!modal_error_message_.empty()) {
            ImGui::Spacing();
            ImGui::TextColored(
                ImVec4(1.0f, 0.35f, 0.35f, 1.0f),
                "%s",
                modal_error_message_.c_str());
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        if (ImGui::Button("Save", ImVec2(120.0f, 0.0f))) {
            if (SaveStreamSettingsDialog()) {
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(120.0f, 0.0f))) {
            CancelStreamSettingsDialog();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    if (!modal_open && show_stream_settings_modal_) {
        CancelStreamSettingsDialog();
    }
}

void MainControlWindow::ClickStreamControl() {
    OpenStreamControlDialog();
}

void MainControlWindow::OpenStreamControlDialog() {
    RefreshAvailableAudioDevices();
    show_stream_control_modal_ = true;
    pending_open_stream_control_modal_ = true;
}

void MainControlWindow::CloseStreamControlDialog() {
    show_stream_control_modal_ = false;
    pending_open_stream_control_modal_ = false;
}

std::vector<std::pair<int, std::string>>
MainControlWindow::GetAvailableFocusPlayers() const {
    const GameStateSnapshot snap = state_store_.GetSnapshot();
    std::vector<std::pair<int, std::string>> players;
    players.reserve(snap.players.size());
    for (const auto& [pid, player] : snap.players) {
        if (player.is_dummy) continue;
        bool is_team_dummy = false;
        for (const auto& [tid, team] : snap.teams) {
            if (team.dummy_player_id == pid) {
                is_team_dummy = true;
                break;
            }
        }
        if (is_team_dummy) continue;
        const std::string display_name = player.name.empty()
            ? ("Player " + std::to_string(pid))
            : player.name;
        players.emplace_back(pid, display_name);
    }

    auto to_lower = [](const std::string& s) {
        std::string out;
        out.reserve(s.size());
        for (char c : s) {
            out.push_back(
                static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
        }
        return out;
    };
    std::sort(
        players.begin(),
        players.end(),
        [&](const auto& lhs, const auto& rhs) {
            const std::string l_low = to_lower(lhs.second);
            const std::string r_low = to_lower(rhs.second);
            if (l_low != r_low) {
                return l_low < r_low;
            }
            return lhs.first < rhs.first;
        });
    return players;
}

std::string MainControlWindow::GetFocusPlayerDropdownText(
    size_t slot_index) const {
    const GameStateSnapshot snap = state_store_.GetSnapshot();
    if (slot_index >= snap.focus_player_ids.size()) {
        return "(None)";
    }
    const int pid = snap.focus_player_ids[slot_index];
    if (pid <= 0) {
        return "(None)";
    }
    auto it = snap.players.find(pid);
    if (it == snap.players.end() || it->second.is_dummy) {
        return "(None)";
    }
    return it->second.name.empty()
        ? ("Player " + std::to_string(pid))
        : it->second.name;
}

void MainControlWindow::SelectFocusPlayer(size_t slot_index, int player_id) {
    state_store_.SetFocusPlayer(slot_index, player_id);
    if (callbacks_.on_focus_player_changed) {
        callbacks_.on_focus_player_changed(
            slot_index, state_store_.GetFocusPlayerId(slot_index));
    }
}

std::vector<std::pair<size_t, std::string>>
MainControlWindow::GetFocusPlayerSlotOptions() {
    std::vector<std::pair<size_t, std::string>> options;
    options.reserve(kFocusPlayerSlotCount);
    for (size_t i = 0; i < kFocusPlayerSlotCount; ++i) {
        options.emplace_back(i, GetFocusPlayerSlotLabel(i));
    }
    return options;
}

std::string MainControlWindow::GetFocusPlayerSlotLabel(size_t slot_index) {
    if (slot_index >= kFocusPlayerSlotCount) {
        return {};
    }
    return "Focus Player " + std::to_string(slot_index + 1);
}

int MainControlWindow::GetFocusPlayerId(size_t slot_index) const {
    return state_store_.GetFocusPlayerId(slot_index);
}

std::optional<PlayerSnapshot> MainControlWindow::GetFocusPlayer(
    size_t slot_index) const {
    const GameStateSnapshot snap = state_store_.GetSnapshot();
    if (slot_index >= snap.focus_player_ids.size()) {
        return std::nullopt;
    }
    const int pid = snap.focus_player_ids[slot_index];
    if (pid <= 0) {
        return std::nullopt;
    }
    const auto it = snap.players.find(pid);
    if (it == snap.players.end() || it->second.is_dummy) {
        return std::nullopt;
    }
    return it->second;
}

void MainControlWindow::RenderFocusPlayerSelector(
    const char* label,
    const char* combo_id,
    size_t slot_index,
    const std::vector<std::pair<int, std::string>>& available_players) {
    ImGui::TextUnformatted(label);
    const int selected_id = state_store_.GetFocusPlayerId(slot_index);
    const std::string preview = GetFocusPlayerDropdownText(slot_index);

    ImGui::SetNextItemWidth(260.0f);
    if (ImGui::BeginCombo(combo_id, preview.c_str())) {
        const bool none_selected = (selected_id <= 0);
        if (ImGui::Selectable("(None)", none_selected)) {
            SelectFocusPlayer(slot_index, 0);
        }
        if (none_selected) {
            ImGui::SetItemDefaultFocus();
        }
        for (const auto& [pid, pname] : available_players) {
            const bool is_selected = (pid == selected_id);
            ImGui::PushID(pid);
            if (ImGui::Selectable(pname.c_str(), is_selected)) {
                SelectFocusPlayer(slot_index, pid);
            }
            if (is_selected) {
                ImGui::SetItemDefaultFocus();
            }
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
}

std::vector<const SceneConfig*> MainControlWindow::GetEligibleScenesForWindow(
    size_t window_index) const {
    if (window_index >= ui_config_.windows.size()) {
        return {};
    }
    return ui_config_.GetEligibleScenesForWindow(
        ui_config_.windows[window_index]);
}

bool MainControlWindow::ShouldShowWindowSceneDropdown(
    size_t window_index) const {
    return GetEligibleScenesForWindow(window_index).size() > 1;
}

std::string MainControlWindow::GetWindowDisplayLabel(
    size_t window_index) const {
    if (window_index >= ui_config_.windows.size()) {
        return "";
    }
    const auto& win = ui_config_.windows[window_index];
    if (!win.title.empty()) {
        return win.title;
    }
    return "Window #" + std::to_string(win.id);
}

std::string MainControlWindow::GetWindowSceneDropdownText(
    size_t window_index) const {
    if (window_index >= ui_config_.windows.size()) {
        return "(None)";
    }
    const int scene_id = ui_config_.windows[window_index].scene_id;
    const SceneConfig* scene = ui_config_.FindScene(scene_id);
    if (!scene) {
        return "(None)";
    }
    if (scene->name.empty()) {
        return "Scene #" + std::to_string(scene->id);
    }
    return "#" + std::to_string(scene->id) + ": " + scene->name;
}

bool MainControlWindow::SelectWindowScene(size_t window_index, int scene_id) {
    if (window_index >= ui_config_.windows.size()) {
        return false;
    }
    const auto eligible = GetEligibleScenesForWindow(window_index);
    const bool is_eligible = std::any_of(
        eligible.begin(),
        eligible.end(),
        [scene_id](const SceneConfig* scene) {
            return scene != nullptr && scene->id == scene_id;
        });
    if (!is_eligible) {
        return false;
    }
    ui_config_.windows[window_index].scene_id = scene_id;
    if (callbacks_.on_window_scene_selected) {
        callbacks_.on_window_scene_selected(window_index, scene_id);
    }
    return true;
}

std::vector<MainControlWindow::SceneFeedElementInfo>
MainControlWindow::GetWindowSceneFeedElements(size_t window_index) const {
    std::vector<SceneFeedElementInfo> result;
    if (window_index >= ui_config_.windows.size()) {
        return result;
    }
    const SceneConfig* scene =
        ui_config_.FindScene(ui_config_.windows[window_index].scene_id);
    if (!scene) {
        return result;
    }
    const auto flat = FlattenElements(scene->elements);
    int feed_ordinal = 0;
    for (int i = 0; i < static_cast<int>(flat.size()); ++i) {
        const ElementConfig* el = flat[i].element;
        if (!el || el->type != "feed") {
            continue;
        }
        ++feed_ordinal;
        SceneFeedElementInfo info;
        info.flat_index = i;
        if (!el->name.empty()) {
            info.label = el->name;
        } else if (!el->feed_container_name.empty()) {
            info.label = el->feed_container_name;
        } else {
            info.label = "Feed #" + std::to_string(feed_ordinal);
        }
        info.feed_name = el->feed_name;
        result.push_back(std::move(info));
    }
    return result;
}

bool MainControlWindow::SelectWindowFeedElementSource(
    size_t window_index,
    int element_flat_index,
    const std::string& feed_name) {
    if (window_index >= ui_config_.windows.size()) {
        return false;
    }
    SceneConfig* scene =
        ui_config_.FindScene(ui_config_.windows[window_index].scene_id);
    if (!scene) {
        return false;
    }
    auto flat = FlattenElements(scene->elements);
    if (element_flat_index < 0 ||
        element_flat_index >= static_cast<int>(flat.size())) {
        return false;
    }
    ElementConfig* el = flat[element_flat_index].element;
    if (!el || el->type != "feed") {
        return false;
    }
    if (el->feed_name != feed_name) {
        el->feed_name = feed_name;
        if (callbacks_.on_ui_config_changed) {
            callbacks_.on_ui_config_changed(ui_config_);
        }
    }
    return true;
}

void MainControlWindow::RenderWindowSceneSelectors() {
    ImGui::TextUnformatted("Windows");
    ImGui::Spacing();
    if (ui_config_.windows.empty()) {
        ImGui::TextDisabled("No windows configured.");
        return;
    }
    for (size_t i = 0; i < ui_config_.windows.size(); ++i) {
        if (i > 0) {
            ImGui::Spacing();
        }
        const auto& win = ui_config_.windows[i];
        const auto eligible = GetEligibleScenesForWindow(i);
        const std::string win_label = GetWindowDisplayLabel(i);

        ImGui::PushID(static_cast<int>(i));
        ImGui::BulletText("%s", win_label.c_str());
        if (eligible.size() > 1) {
            const std::string preview = GetWindowSceneDropdownText(i);
            const std::string combo_id =
                "##WindowScene" + std::to_string(i) + "Dropdown";
            ImGui::SetNextItemWidth(260.0f);
            if (ImGui::BeginCombo(combo_id.c_str(), preview.c_str())) {
                for (const SceneConfig* scene : eligible) {
                    const bool is_selected = (win.scene_id == scene->id);
                    const std::string item_label = scene->name.empty()
                        ? ("Scene #" + std::to_string(scene->id))
                        : ("#" + std::to_string(scene->id) + ": " +
                           scene->name);
                    ImGui::PushID(scene->id);
                    if (ImGui::Selectable(item_label.c_str(), is_selected)) {
                        SelectWindowScene(i, scene->id);
                    }
                    if (is_selected) {
                        ImGui::SetItemDefaultFocus();
                    }
                    ImGui::PopID();
                }
                ImGui::EndCombo();
            }
        } else if (eligible.size() == 1) {
            const SceneConfig* sole = eligible.front();
            const std::string sole_label = sole->name.empty()
                ? ("Scene #" + std::to_string(sole->id))
                : ("#" + std::to_string(sole->id) + ": " + sole->name);
            ImGui::SameLine();
            ImGui::TextDisabled("- %s", sole_label.c_str());
        }

        const auto feed_elements = GetWindowSceneFeedElements(i);
        if (!feed_elements.empty()) {
            ImGui::Indent(16.0f);
            for (const auto& fe : feed_elements) {
                ImGui::PushID(fe.flat_index);
                ImGui::Text("%s:", fe.label.c_str());
                ImGui::SameLine();
                const std::string preview =
                    fe.feed_name.empty() ? "(None)" : fe.feed_name;
                ImGui::SetNextItemWidth(200.0f);
                if (ImGui::BeginCombo("##FeedSource", preview.c_str())) {
                    const bool none_selected = fe.feed_name.empty();
                    if (ImGui::Selectable("(None)", none_selected)) {
                        SelectWindowFeedElementSource(i, fe.flat_index, "");
                    }
                    if (none_selected) {
                        ImGui::SetItemDefaultFocus();
                    }
                    for (const auto& feed : global_config_.feeds) {
                        if (feed.name.empty()) {
                            continue;
                        }
                        const bool is_selected = (fe.feed_name == feed.name);
                        if (ImGui::Selectable(feed.name.c_str(), is_selected)) {
                            SelectWindowFeedElementSource(
                                i, fe.flat_index, feed.name);
                        }
                        if (is_selected) {
                            ImGui::SetItemDefaultFocus();
                        }
                    }
                    ImGui::EndCombo();
                }
                ImGui::PopID();
            }
            ImGui::Unindent(16.0f);
        }
        ImGui::PopID();
    }
}

std::vector<size_t> MainControlWindow::GetSpoutEligibleWindowIndices() const {
    std::vector<size_t> indices;
    for (size_t i = 0; i < ui_config_.windows.size(); ++i) {
        if (ui_config_.windows[i].spout_support != SpoutSupport::kNone) {
            indices.push_back(i);
        }
    }
    return indices;
}

bool MainControlWindow::SetWindowSpoutEnabled(
    size_t window_index,
    bool enabled) {
    if (window_index >= ui_config_.windows.size()) {
        return false;
    }
    WindowConfig& win = ui_config_.windows[window_index];
    if (win.spout_support == SpoutSupport::kNone) {
        return false;
    }
    if (win.spout_enabled != enabled) {
        win.spout_enabled = enabled;
        if (callbacks_.on_ui_config_changed) {
            callbacks_.on_ui_config_changed(ui_config_);
        }
    }
    return true;
}

void MainControlWindow::RenderSpoutSelectors() {
    ImGui::TextUnformatted("Spout");
    ImGui::Spacing();
    const auto eligible = GetSpoutEligibleWindowIndices();
    if (eligible.empty()) {
        ImGui::TextDisabled("No Spout-enabled windows configured.");
        return;
    }
    for (size_t idx : eligible) {
        const auto& win = ui_config_.windows[idx];
        bool enabled = win.spout_enabled;
        const std::string label = GetWindowDisplayLabel(idx);
        const std::string checkbox_label =
            label + "##SpoutWindow_" + std::to_string(idx);
        if (ImGui::Checkbox(checkbox_label.c_str(), &enabled)) {
            SetWindowSpoutEnabled(idx, enabled);
        }
    }
}

void MainControlWindow::RenderStreamControlModal() {
    if (pending_open_stream_control_modal_) {
        ImGui::OpenPopup("Stream Control");
        pending_open_stream_control_modal_ = false;
    }

    bool modal_open = show_stream_control_modal_;
    if (ImGui::BeginPopupModal(
            "Stream Control",
            &modal_open,
            ImGuiWindowFlags_AlwaysAutoResize)) {
        const auto available_players = GetAvailableFocusPlayers();
        const auto focus_slots = GetFocusPlayerSlotOptions();
        for (size_t i = 0; i < focus_slots.size(); ++i) {
            if (i > 0) {
                ImGui::Spacing();
            }
            const std::string label = focus_slots[i].second + ":";
            const std::string combo_id =
                "##FocusPlayer" + std::to_string(focus_slots[i].first + 1) +
                "Dropdown";
            RenderFocusPlayerSelector(
                label.c_str(),
                combo_id.c_str(),
                focus_slots[i].first,
                available_players);
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
        RenderWindowSceneSelectors();

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
        ImGui::TextUnformatted("Audio");
        ImGui::Spacing();
        RenderSoundMixSelector();
        ImGui::Spacing();
        RenderAudioOutputSelector();

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
        ImGui::TextUnformatted("Replay");
        ImGui::Spacing();
        bool replay_enabled = global_config_.replay_enabled;
        if (ImGui::Checkbox("Enable Replay", &replay_enabled)) {
            SetReplayEnabled(replay_enabled);
        }
        int replay_buffer_sec = std::clamp(
            global_config_.replay_buffer_seconds,
            GlobalConfig::kMinReplayBufferSeconds,
            GlobalConfig::kMaxReplayBufferSeconds);
        const std::string buffer_label =
            FormatReplayBufferDuration(replay_buffer_sec);
        ImGui::SetNextItemWidth(260.0f);
        if (ImGui::SliderInt(
                "Replay Buffer",
                &replay_buffer_sec,
                GlobalConfig::kMinReplayBufferSeconds,
                GlobalConfig::kMaxReplayBufferSeconds,
                buffer_label.c_str())) {
            SetReplayBufferSeconds(replay_buffer_sec);
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
        RenderSpoutSelectors();

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
        ImGui::TextUnformatted("Rendering");
        ImGui::Spacing();
        bool vsync_enabled = global_config_.vsync_enabled;
        if (ImGui::Checkbox("VSync", &vsync_enabled)) {
            SetVsyncEnabled(vsync_enabled);
        }
        if (!global_config_.vsync_enabled) {
            int target_fps = GetTargetFps();
            ImGui::SetNextItemWidth(140.0f);
            if (ImGui::InputInt("Frame Rate (FPS)", &target_fps, 1, 10)) {
                SetTargetFps(target_fps);
            }
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        if (ImGui::Button("Close", ImVec2(120.0f, 0.0f))) {
            CloseStreamControlDialog();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    if (!modal_open && show_stream_control_modal_) {
        CloseStreamControlDialog();
    }
}

void MainControlWindow::ClickAutomations() {
    OpenAutomationsDialog();
}

void MainControlWindow::OpenAutomationsDialog() {
    show_automations_modal_ = true;
    pending_open_automations_modal_ = true;
}

void MainControlWindow::CloseAutomationsDialog() {
    show_automations_modal_ = false;
    pending_open_automations_modal_ = false;
}

int MainControlWindow::AddAutomation(
    AutomationTrigger trigger,
    float delay_seconds,
    AutomationActionType action,
    int window_id,
    int scene_id) {
    int max_id = 0;
    for (const auto& existing : ui_config_.automations) {
        max_id = std::max(max_id, existing.id);
    }
    AutomationConfig item;
    item.id = max_id + 1;
    item.trigger = trigger;
    item.delay_seconds = std::max(0.0f, delay_seconds);
    item.action = action;
    if (window_id >= 0) {
        item.window_id = window_id;
    } else if (!ui_config_.windows.empty()) {
        item.window_id = ui_config_.windows.front().id;
    }
    if (scene_id >= 0) {
        item.scene_id = scene_id;
    } else if (!ui_config_.scenes.empty()) {
        item.scene_id = ui_config_.scenes.front().id;
    }
    ui_config_.automations.push_back(item);
    if (callbacks_.on_automations_changed) {
        callbacks_.on_automations_changed(ui_config_.automations);
    }
    return item.id;
}

bool MainControlWindow::RemoveAutomation(int automation_id) {
    const size_t before = ui_config_.automations.size();
    ui_config_.automations.erase(
        std::remove_if(
            ui_config_.automations.begin(),
            ui_config_.automations.end(),
            [automation_id](const AutomationConfig& item) {
                return item.id == automation_id;
            }),
        ui_config_.automations.end());
    if (ui_config_.automations.size() == before) {
        return false;
    }
    if (callbacks_.on_automations_changed) {
        callbacks_.on_automations_changed(ui_config_.automations);
    }
    return true;
}

bool MainControlWindow::UpdateAutomation(const AutomationConfig& updated) {
    for (auto& existing : ui_config_.automations) {
        if (existing.id == updated.id) {
            existing = updated;
            existing.delay_seconds = std::max(0.0f, existing.delay_seconds);
            if (callbacks_.on_automations_changed) {
                callbacks_.on_automations_changed(ui_config_.automations);
            }
            return true;
        }
    }
    return false;
}

std::string MainControlWindow::GetWindowLabelById(int window_id) const {
    for (size_t i = 0; i < ui_config_.windows.size(); ++i) {
        if (ui_config_.windows[i].id == window_id) {
            return GetWindowDisplayLabel(i);
        }
    }
    return "(None)";
}

std::string MainControlWindow::GetSceneLabelById(int scene_id) const {
    const SceneConfig* scene = ui_config_.FindScene(scene_id);
    if (!scene) {
        return "(None)";
    }
    if (scene->name.empty()) {
        return "Scene #" + std::to_string(scene->id);
    }
    return "#" + std::to_string(scene->id) + ": " + scene->name;
}

void MainControlWindow::RenderAutomationsModal() {
    if (pending_open_automations_modal_) {
        ImGui::OpenPopup("Automations");
        pending_open_automations_modal_ = false;
    }

    bool modal_open = show_automations_modal_;
    if (ImGui::BeginPopupModal(
            "Automations",
            &modal_open,
            ImGuiWindowFlags_AlwaysAutoResize)) {
        if (ui_config_.automations.empty()) {
            ImGui::TextDisabled("No automations configured.");
        } else if (ImGui::BeginTable(
                       "##automations_table",
                       6,
                       ImGuiTableFlags_BordersInnerH |
                           ImGuiTableFlags_SizingFixedFit)) {
            ImGui::TableSetupColumn("Trigger");
            ImGui::TableSetupColumn("Delay (s)");
            ImGui::TableSetupColumn("Action");
            ImGui::TableSetupColumn("Window");
            ImGui::TableSetupColumn("Scene");
            ImGui::TableSetupColumn("");
            ImGui::TableHeadersRow();

            int remove_id = -1;
            bool modified = false;
            constexpr AutomationTrigger kTriggers[] = {
                AutomationTrigger::GameStart,
                AutomationTrigger::EndOfGame,
            };
            constexpr AutomationActionType kActions[] = {
                AutomationActionType::SetScene,
            };

            for (auto& item : ui_config_.automations) {
                ImGui::TableNextRow();
                ImGui::PushID(item.id);

                ImGui::TableNextColumn();
                ImGui::SetNextItemWidth(130.0f);
                if (ImGui::BeginCombo(
                        "##trigger",
                        AutomationTriggerDisplayName(item.trigger))) {
                    for (AutomationTrigger trig : kTriggers) {
                        const bool selected = (item.trigger == trig);
                        if (ImGui::Selectable(
                                AutomationTriggerDisplayName(trig), selected)) {
                            item.trigger = trig;
                            modified = true;
                        }
                        if (selected) {
                            ImGui::SetItemDefaultFocus();
                        }
                    }
                    ImGui::EndCombo();
                }

                ImGui::TableNextColumn();
                ImGui::SetNextItemWidth(100.0f);
                float delay_buf = item.delay_seconds;
                if (ImGui::InputFloat(
                        "##delay", &delay_buf, 0.5f, 1.0f, "%.1f")) {
                    item.delay_seconds = std::max(0.0f, delay_buf);
                    if (ImGui::IsItemDeactivatedAfterEdit() ||
                        delay_buf != item.delay_seconds) {
                        modified = true;
                    }
                }
                if (ImGui::IsItemDeactivatedAfterEdit()) {
                    modified = true;
                }

                ImGui::TableNextColumn();
                ImGui::SetNextItemWidth(110.0f);
                if (ImGui::BeginCombo(
                        "##action",
                        AutomationActionTypeDisplayName(item.action))) {
                    for (AutomationActionType act : kActions) {
                        const bool selected = (item.action == act);
                        if (ImGui::Selectable(
                                AutomationActionTypeDisplayName(act),
                                selected)) {
                            item.action = act;
                            modified = true;
                        }
                        if (selected) {
                            ImGui::SetItemDefaultFocus();
                        }
                    }
                    ImGui::EndCombo();
                }

                ImGui::TableNextColumn();
                ImGui::SetNextItemWidth(150.0f);
                const std::string win_preview =
                    GetWindowLabelById(item.window_id);
                if (ImGui::BeginCombo("##window", win_preview.c_str())) {
                    for (size_t wi = 0; wi < ui_config_.windows.size(); ++wi) {
                        const int wid = ui_config_.windows[wi].id;
                        const bool selected = (item.window_id == wid);
                        const std::string wlabel = GetWindowDisplayLabel(wi);
                        ImGui::PushID(wid);
                        if (ImGui::Selectable(wlabel.c_str(), selected)) {
                            item.window_id = wid;
                            modified = true;
                        }
                        if (selected) {
                            ImGui::SetItemDefaultFocus();
                        }
                        ImGui::PopID();
                    }
                    ImGui::EndCombo();
                }

                ImGui::TableNextColumn();
                ImGui::SetNextItemWidth(170.0f);
                const std::string scene_preview =
                    GetSceneLabelById(item.scene_id);
                if (ImGui::BeginCombo("##scene", scene_preview.c_str())) {
                    for (const auto& scene : ui_config_.scenes) {
                        const bool selected = (item.scene_id == scene.id);
                        const std::string slabel = GetSceneLabelById(scene.id);
                        ImGui::PushID(scene.id);
                        if (ImGui::Selectable(slabel.c_str(), selected)) {
                            item.scene_id = scene.id;
                            modified = true;
                        }
                        if (selected) {
                            ImGui::SetItemDefaultFocus();
                        }
                        ImGui::PopID();
                    }
                    ImGui::EndCombo();
                }

                ImGui::TableNextColumn();
                if (ImGui::Button("Remove")) {
                    remove_id = item.id;
                }

                ImGui::PopID();
            }
            ImGui::EndTable();

            if (remove_id >= 0) {
                RemoveAutomation(remove_id);
            } else if (modified && callbacks_.on_automations_changed) {
                callbacks_.on_automations_changed(ui_config_.automations);
            }
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        if (ImGui::Button("Add Automation", ImVec2(140.0f, 0.0f))) {
            AddAutomation();
        }
        ImGui::SameLine();
        if (ImGui::Button("Close", ImVec2(120.0f, 0.0f))) {
            CloseAutomationsDialog();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    if (!modal_open && show_automations_modal_) {
        CloseAutomationsDialog();
    }
}

void MainControlWindow::SaveGlobalConfigQuiet() {
    if (!global_config_path_.empty()) {
        ConfigSerializer::SaveGlobalConfig(global_config_path_, global_config_);
    }
}

std::string MainControlWindow::GetColorProfileCubePath(int profile_id) const {
    const std::string rel =
        "colorprofiles/lut_" + std::to_string(profile_id) + ".cube";
    if (!global_config_path_.empty()) {
        const std::filesystem::path cfg_dir =
            std::filesystem::path(global_config_path_).parent_path();
        if (!cfg_dir.empty()) {
            return (cfg_dir / rel).lexically_normal().generic_string();
        }
    }
    return rel;
}

void MainControlWindow::ClickColorCorrection() {
    OpenColorCorrectionDialog();
}

void MainControlWindow::OpenColorCorrectionDialog() {
    color_correction_error_.clear();
    if (global_config_.color_profiles.empty()) {
        selected_color_profile_index_ = -1;
        active_color_lut_.ResetToIdentity();
        color_lut_texture_dirty_ = true;
    } else {
        if (selected_color_profile_index_ < 0 ||
            selected_color_profile_index_ >=
                static_cast<int>(global_config_.color_profiles.size())) {
            selected_color_profile_index_ = 0;
        }
        SelectColorProfile(
            global_config_.color_profiles[selected_color_profile_index_].id);
    }
    show_color_correction_modal_ = true;
    pending_open_color_correction_modal_ = true;
}

void MainControlWindow::CloseColorCorrectionDialog() {
    show_color_correction_modal_ = false;
    pending_open_color_correction_modal_ = false;
    color_correction_error_.clear();
}

int MainControlWindow::AddColorProfile(const std::string& name) {
    int max_id = 0;
    for (const auto& cp : global_config_.color_profiles) {
        if (cp.id > max_id) {
            max_id = cp.id;
        }
    }
    const int new_id = max_id + 1;
    ColorProfileConfig profile;
    profile.id = new_id;
    profile.name = name.empty()
        ? ("Profile " + std::to_string(new_id))
        : name;
    global_config_.color_profiles.push_back(profile);
    selected_color_profile_index_ =
        static_cast<int>(global_config_.color_profiles.size()) - 1;

    active_color_lut_.ResetToIdentity();
    active_color_lut_.SetTitle(profile.name);
    std::string err;
    if (!active_color_lut_.SaveCubeFile(
            GetColorProfileCubePath(new_id), profile.name, &err)) {
        color_correction_error_ = err;
    } else {
        color_correction_error_.clear();
    }
    color_lut_texture_dirty_ = true;
    SaveGlobalConfigQuiet();
    if (callbacks_.on_color_profiles_changed) {
        callbacks_.on_color_profiles_changed();
    }
    return new_id;
}

bool MainControlWindow::DeleteSelectedColorProfile() {
    if (selected_color_profile_index_ < 0 ||
        selected_color_profile_index_ >=
            static_cast<int>(global_config_.color_profiles.size())) {
        return false;
    }
    const int removed_id =
        global_config_.color_profiles[selected_color_profile_index_].id;
    global_config_.color_profiles.erase(
        global_config_.color_profiles.begin() + selected_color_profile_index_);

    std::error_code ec;
    std::filesystem::remove(GetColorProfileCubePath(removed_id), ec);

    if (global_config_.color_profiles.empty()) {
        selected_color_profile_index_ = -1;
        active_color_lut_.ResetToIdentity();
        color_lut_texture_dirty_ = true;
    } else {
        selected_color_profile_index_ = std::min(
            selected_color_profile_index_,
            static_cast<int>(global_config_.color_profiles.size()) - 1);
        SelectColorProfile(
            global_config_.color_profiles[selected_color_profile_index_].id);
    }
    color_correction_error_.clear();
    SaveGlobalConfigQuiet();
    if (callbacks_.on_color_profiles_changed) {
        callbacks_.on_color_profiles_changed();
    }
    return true;
}

bool MainControlWindow::SelectColorProfile(int profile_id) {
    for (size_t i = 0; i < global_config_.color_profiles.size(); ++i) {
        if (global_config_.color_profiles[i].id == profile_id) {
            selected_color_profile_index_ = static_cast<int>(i);
            const std::string cube_path = GetColorProfileCubePath(profile_id);
            if (std::filesystem::exists(cube_path)) {
                std::string err;
                if (!active_color_lut_.LoadCubeFile(cube_path, &err)) {
                    active_color_lut_.ResetToIdentity();
                    color_correction_error_ = err;
                } else {
                    color_correction_error_.clear();
                }
            } else {
                active_color_lut_.ResetToIdentity();
                color_correction_error_.clear();
            }
            color_lut_texture_dirty_ = true;
            return true;
        }
    }
    return false;
}

int MainControlWindow::GetSelectedColorProfileId() const {
    const ColorProfileConfig* cp = GetSelectedColorProfile();
    return cp ? cp->id : -1;
}

const ColorProfileConfig* MainControlWindow::GetSelectedColorProfile() const {
    if (selected_color_profile_index_ < 0 ||
        selected_color_profile_index_ >=
            static_cast<int>(global_config_.color_profiles.size())) {
        return nullptr;
    }
    return &global_config_.color_profiles[selected_color_profile_index_];
}

bool MainControlWindow::SetSelectedColorProfileName(const std::string& name) {
    if (selected_color_profile_index_ < 0 ||
        selected_color_profile_index_ >=
            static_cast<int>(global_config_.color_profiles.size())) {
        return false;
    }
    global_config_.color_profiles[selected_color_profile_index_].name = name;
    SaveGlobalConfigQuiet();
    if (callbacks_.on_color_profiles_changed) {
        callbacks_.on_color_profiles_changed();
    }
    return true;
}

bool MainControlWindow::LoadSelectedColorProfileCube(
    const std::string& path,
    std::string* out_error) {
    const ColorProfileConfig* cp = GetSelectedColorProfile();
    if (!cp) {
        if (out_error) {
            *out_error = "No color profile selected.";
        }
        return false;
    }
    Lut3D loaded;
    std::string err;
    if (!loaded.LoadCubeFile(path, &err)) {
        color_correction_error_ = err;
        if (out_error) {
            *out_error = err;
        }
        return false;
    }
    if (!loaded.SaveCubeFile(GetColorProfileCubePath(cp->id), cp->name, &err)) {
        color_correction_error_ = err;
        if (out_error) {
            *out_error = err;
        }
        return false;
    }
    active_color_lut_ = std::move(loaded);
    color_lut_texture_dirty_ = true;
    color_correction_error_.clear();
    if (callbacks_.on_color_profiles_changed) {
        callbacks_.on_color_profiles_changed();
    }
    return true;
}

bool MainControlWindow::SaveSelectedColorProfileCube(
    const std::string& path,
    std::string* out_error) const {
    const ColorProfileConfig* cp = GetSelectedColorProfile();
    if (!cp) {
        if (out_error) {
            *out_error = "No color profile selected.";
        }
        return false;
    }
    return active_color_lut_.SaveCubeFile(path, cp->name, out_error);
}

void MainControlWindow::EnsureColorLutTexture() {
    if (SDL_GL_GetCurrentContext() == nullptr) {
        return;
    }
    constexpr int kVisWidth = 320;
    constexpr int kVisHeight = 72;
    if (color_lut_texture_ == 0) {
        GLuint tex = 0;
        glGenTextures(1, &tex);
        color_lut_texture_ = tex;
        glBindTexture(GL_TEXTURE_2D, color_lut_texture_);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        color_lut_texture_dirty_ = true;
    }
    if (color_lut_texture_dirty_ && color_lut_texture_ != 0) {
        const std::vector<uint8_t> rgba =
            active_color_lut_.GenerateVisualizationRgba(kVisWidth, kVisHeight);
        glBindTexture(GL_TEXTURE_2D, color_lut_texture_);
        glTexImage2D(
            GL_TEXTURE_2D,
            0,
            GL_RGBA,
            kVisWidth,
            kVisHeight,
            0,
            GL_RGBA,
            GL_UNSIGNED_BYTE,
            rgba.data());
        color_lut_texture_dirty_ = false;
    }
}

void MainControlWindow::RenderColorCorrectionModal() {
    if (pending_open_color_correction_modal_) {
        ImGui::OpenPopup("Color Correction");
        pending_open_color_correction_modal_ = false;
    }

    ImGui::SetNextWindowSize(ImVec2(460.0f, 0.0f), ImGuiCond_Appearing);
    bool modal_open = show_color_correction_modal_;
    if (ImGui::BeginPopupModal(
            "Color Correction",
            &modal_open,
            ImGuiWindowFlags_AlwaysAutoResize)) {
        const ColorProfileConfig* selected = GetSelectedColorProfile();
        std::string preview_label = "(No profiles)";
        if (selected) {
            preview_label = "#" + std::to_string(selected->id) + " - " +
                (selected->name.empty() ? "(Unnamed)" : selected->name);
        }

        ImGui::SetNextItemWidth(240.0f);
        if (ImGui::BeginCombo("Profile##cc_profile", preview_label.c_str())) {
            for (const auto& cp : global_config_.color_profiles) {
                const bool is_sel = (selected && selected->id == cp.id);
                const std::string item = "#" + std::to_string(cp.id) + " - " +
                    (cp.name.empty() ? "(Unnamed)" : cp.name);
                if (ImGui::Selectable(item.c_str(), is_sel)) {
                    SelectColorProfile(cp.id);
                }
                if (is_sel) {
                    ImGui::SetItemDefaultFocus();
                }
            }
            ImGui::EndCombo();
        }
        ImGui::SameLine();
        if (ImGui::Button("Add##cc_add", ImVec2(60.0f, 0.0f))) {
            AddColorProfile();
        }
        ImGui::SameLine();
        if (!selected) {
            ImGui::BeginDisabled();
        }
        if (ImGui::Button("Delete##cc_delete", ImVec2(65.0f, 0.0f))) {
            DeleteSelectedColorProfile();
        }
        if (!selected) {
            ImGui::EndDisabled();
        }

        selected = GetSelectedColorProfile();
        if (selected) {
            char name_buf[256]{};
            std::snprintf(
                name_buf, sizeof(name_buf), "%s", selected->name.c_str());
            ImGui::SetNextItemWidth(240.0f);
            if (ImGui::InputText(
                    "Name##cc_name", name_buf, sizeof(name_buf))) {
                SetSelectedColorProfileName(name_buf);
            }
            ImGui::TextDisabled(
                "Stored as: %s",
                selected->GetCubeRelativePath().c_str());

            ImGui::Spacing();
            if (ImGui::Button("Load .cube##cc_load", ImVec2(120.0f, 0.0f))) {
                const std::string picked = FileDialog::ShowOpenCubeDialog();
                if (!picked.empty()) {
                    LoadSelectedColorProfileCube(picked);
                }
            }
            ImGui::SameLine();
            if (ImGui::Button("Save .cube##cc_save", ImVec2(120.0f, 0.0f))) {
                const std::string picked = FileDialog::ShowSaveCubeDialog(
                    selected->GetCubeRelativePath());
                if (!picked.empty()) {
                    std::string err;
                    if (!SaveSelectedColorProfileCube(picked, &err)) {
                        color_correction_error_ = err;
                    } else {
                        color_correction_error_.clear();
                    }
                }
            }

            ImGui::Spacing();
            ImGui::Text("LUT Preview (%dx%dx%d):",
                        active_color_lut_.GetSize(),
                        active_color_lut_.GetSize(),
                        active_color_lut_.GetSize());
            EnsureColorLutTexture();
            if (color_lut_texture_ != 0) {
                ImGui::Image(
                    static_cast<ImTextureID>(
                        static_cast<uintptr_t>(color_lut_texture_)),
                    ImVec2(320.0f, 72.0f),
                    ImVec2(0.0f, 0.0f),
                    ImVec2(1.0f, 1.0f),
                    ImVec4(1.0f, 1.0f, 1.0f, 1.0f),
                    ImVec4(0.4f, 0.4f, 0.4f, 1.0f));
            }
        } else {
            ImGui::Spacing();
            ImGui::TextDisabled(
                "Click Add to create a color correction profile.");
        }

        if (!color_correction_error_.empty()) {
            ImGui::Spacing();
            ImGui::TextColored(
                ImVec4(0.95f, 0.30f, 0.25f, 1.0f),
                "%s",
                color_correction_error_.c_str());
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
        if (ImGui::Button("Close##cc_close", ImVec2(120.0f, 0.0f))) {
            CloseColorCorrectionDialog();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    if (!modal_open && show_color_correction_modal_) {
        CloseColorCorrectionDialog();
    }
}

void MainControlWindow::SetAudioOutput(IAudioOutput* audio_output) {
    audio_output_ = audio_output;
    if (audio_output_ != nullptr) {
        selected_audio_device_ = audio_output_->GetDeviceName();
        RefreshAvailableAudioDevices();
    }
}

void MainControlWindow::SetAudioMixer(AudioMixer* audio_mixer) {
    audio_mixer_ = audio_mixer;
}

void MainControlWindow::SetReplayEnabled(bool enabled) {
    if (global_config_.replay_enabled == enabled) {
        return;
    }
    global_config_.replay_enabled = enabled;
    SaveGlobalConfigQuiet();
    if (callbacks_.on_replay_settings_changed) {
        callbacks_.on_replay_settings_changed(
            global_config_.replay_enabled,
            global_config_.replay_buffer_seconds);
    }
}

bool MainControlWindow::IsReplayEnabled() const {
    return global_config_.replay_enabled;
}

void MainControlWindow::SetReplayBufferSeconds(int seconds) {
    const int clamped = std::clamp(
        seconds,
        GlobalConfig::kMinReplayBufferSeconds,
        GlobalConfig::kMaxReplayBufferSeconds);
    if (global_config_.replay_buffer_seconds == clamped) {
        return;
    }
    global_config_.replay_buffer_seconds = clamped;
    SaveGlobalConfigQuiet();
    if (callbacks_.on_replay_settings_changed) {
        callbacks_.on_replay_settings_changed(
            global_config_.replay_enabled,
            global_config_.replay_buffer_seconds);
    }
}

int MainControlWindow::GetReplayBufferSeconds() const {
    return std::clamp(
        global_config_.replay_buffer_seconds,
        GlobalConfig::kMinReplayBufferSeconds,
        GlobalConfig::kMaxReplayBufferSeconds);
}

void MainControlWindow::SetVsyncEnabled(bool enabled) {
    if (global_config_.vsync_enabled == enabled) {
        return;
    }
    global_config_.vsync_enabled = enabled;
    SaveGlobalConfigQuiet();
    if (callbacks_.on_render_settings_changed) {
        callbacks_.on_render_settings_changed(
            global_config_.vsync_enabled,
            GetTargetFps());
    }
}

bool MainControlWindow::IsVsyncEnabled() const {
    return global_config_.vsync_enabled;
}

void MainControlWindow::SetTargetFps(int fps) {
    const int clamped = std::clamp(
        fps,
        GlobalConfig::kMinTargetFps,
        GlobalConfig::kMaxTargetFps);
    if (global_config_.target_fps == clamped) {
        return;
    }
    global_config_.target_fps = clamped;
    SaveGlobalConfigQuiet();
    if (callbacks_.on_render_settings_changed) {
        callbacks_.on_render_settings_changed(
            global_config_.vsync_enabled,
            global_config_.target_fps);
    }
}

int MainControlWindow::GetTargetFps() const {
    return std::clamp(
        global_config_.target_fps,
        GlobalConfig::kMinTargetFps,
        GlobalConfig::kMaxTargetFps);
}

std::string MainControlWindow::FormatReplayBufferDuration(int seconds) {
    const int clamped = std::clamp(
        seconds,
        GlobalConfig::kMinReplayBufferSeconds,
        GlobalConfig::kMaxReplayBufferSeconds);
    const int mins = clamped / 60;
    const int secs = clamped % 60;
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%dm %02ds", mins, secs);
    return std::string(buf);
}

std::string MainControlWindow::GetSoundMixDropdownText() const {
    if (selected_sound_mix_name_.empty()) {
        return "(None)";
    }
    for (const auto& mix : global_config_.sound_mixes) {
        if (mix.name == selected_sound_mix_name_) {
            return mix.name;
        }
    }
    return "(None)";
}

bool MainControlWindow::SelectSoundMix(int index) {
    if (index < 0 ||
        index >= static_cast<int>(global_config_.sound_mixes.size())) {
        return false;
    }
    const SoundMixConfig& mix =
        global_config_.sound_mixes[static_cast<size_t>(index)];
    selected_sound_mix_name_ = mix.name;
    for (const auto& [feed_name, target_vol] : mix.feed_volumes) {
        const float clamped = std::max(0.0f, target_vol);
        for (auto& feed : global_config_.feeds) {
            if (feed.name == feed_name) {
                feed.volume = clamped;
            }
        }
        if (audio_mixer_ != nullptr) {
            audio_mixer_->FadeStreamVolume(
                feed_name, clamped, AudioMixer::kDefaultSoundMixFadeSeconds);
        }
    }
    if (callbacks_.on_sound_mix_selected) {
        callbacks_.on_sound_mix_selected(mix);
    }
    return true;
}

bool MainControlWindow::SelectSoundMixByName(const std::string& name) {
    for (size_t i = 0; i < global_config_.sound_mixes.size(); ++i) {
        if (global_config_.sound_mixes[i].name == name) {
            return SelectSoundMix(static_cast<int>(i));
        }
    }
    return false;
}

void MainControlWindow::RenderSoundMixSelector() {
    ImGui::TextUnformatted("Sound Mix:");
    ImGui::SetNextItemWidth(320.0f);
    const std::string preview = GetSoundMixDropdownText();
    if (ImGui::BeginCombo("##SoundMixDropdown", preview.c_str())) {
        if (global_config_.sound_mixes.empty()) {
            ImGui::TextDisabled("No sound mixes configured.");
        } else {
            for (size_t i = 0; i < global_config_.sound_mixes.size(); ++i) {
                const auto& mix = global_config_.sound_mixes[i];
                const bool is_selected =
                    (mix.name == selected_sound_mix_name_);
                ImGui::PushID(static_cast<int>(i));
                if (ImGui::Selectable(mix.name.c_str(), is_selected)) {
                    SelectSoundMix(static_cast<int>(i));
                }
                if (is_selected) {
                    ImGui::SetItemDefaultFocus();
                }
                ImGui::PopID();
            }
        }
        ImGui::EndCombo();
    }
}

void MainControlWindow::RefreshAvailableAudioDevices() {
    if (audio_output_ != nullptr) {
        available_audio_devices_ = audio_output_->GetAvailableDevices();
    }
}

void MainControlWindow::SetAvailableAudioDevices(
    const std::vector<std::string>& devices) {
    available_audio_devices_ = devices;
}

bool MainControlWindow::SelectAudioOutputDevice(
    const std::string& device_name) {
    audio_output_error_message_.clear();
    if (audio_output_ != nullptr) {
        if (!audio_output_->SetDevice(device_name)) {
            audio_output_error_message_ = audio_output_->GetLastError();
            return false;
        }
        selected_audio_device_ = audio_output_->GetDeviceName();
    } else {
        selected_audio_device_ = device_name;
    }

    if (on_audio_device_changed_callback_) {
        on_audio_device_changed_callback_(selected_audio_device_);
    }
    return true;
}

std::string MainControlWindow::GetAudioOutputDeviceDropdownText() const {
    if (selected_audio_device_.empty()) {
        return "System Default";
    }
    for (const auto& device : available_audio_devices_) {
        if (device == selected_audio_device_) {
            return selected_audio_device_;
        }
    }
    return selected_audio_device_ + " (Unavailable)";
}

void MainControlWindow::SetOnAudioDeviceChangedCallback(
    std::function<void(const std::string&)> callback) {
    on_audio_device_changed_callback_ = std::move(callback);
}

void MainControlWindow::RenderAudioOutputSelector() {
    ImGui::TextUnformatted("Output Device:");
    ImGui::SetNextItemWidth(320.0f);
    const std::string preview = GetAudioOutputDeviceDropdownText();
    if (ImGui::BeginCombo("##AudioOutputDeviceDropdown", preview.c_str())) {
        const bool is_default = selected_audio_device_.empty();
        if (ImGui::Selectable("System Default", is_default)) {
            SelectAudioOutputDevice("");
        }
        if (is_default) {
            ImGui::SetItemDefaultFocus();
        }
        for (const auto& device : available_audio_devices_) {
            const bool is_selected = (device == selected_audio_device_);
            if (ImGui::Selectable(device.c_str(), is_selected)) {
                SelectAudioOutputDevice(device);
            }
            if (is_selected) {
                ImGui::SetItemDefaultFocus();
            }
        }
        ImGui::EndCombo();
    }
    if (!audio_output_error_message_.empty()) {
        ImGui::TextColored(
            ImVec4(1.0f, 0.35f, 0.35f, 1.0f),
            "%s",
            audio_output_error_message_.c_str());
    }
}

void MainControlWindow::RenderTournamentMatchSelector(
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
    const std::function<void(int)>& on_select_match) {
    ImGui::TextUnformatted(label);

    const bool schedule_ready =
        has_tournament && !is_loading && load_error.empty();
    const bool combo_disabled = !schedule_ready || !is_overridden;

    if (combo_disabled) {
        ImGui::BeginDisabled(true);
    }

    ImGui::SetNextItemWidth(340.0f);
    if (ImGui::BeginCombo(combo_id, preview_text.c_str())) {
        if (ImGui::Selectable("(not set)", effective_index < 0)) {
            on_select_match(-1);
        }
        if (effective_index < 0) {
            ImGui::SetItemDefaultFocus();
        }
        for (int i = 0; i < static_cast<int>(sorted_schedule.size()); ++i) {
            const bool is_selected = (effective_index == i);
            const std::string item_label =
                FormatScheduledGameLabel(sorted_schedule[i]);
            ImGui::PushID(i);
            if (ImGui::Selectable(item_label.c_str(), is_selected)) {
                on_select_match(i);
            }
            if (is_selected) {
                ImGui::SetItemDefaultFocus();
            }
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }

    if (combo_disabled) {
        ImGui::EndDisabled();
    }

    if (!load_error.empty() &&
        ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
        ImGui::SetTooltip("%s", load_error.c_str());
    }

    ImGui::SameLine();
    if (!schedule_ready) {
        ImGui::BeginDisabled(true);
    }
    bool override_checked = is_overridden;
    if (ImGui::Checkbox(override_id, &override_checked)) {
        on_toggle_override(override_checked);
    }
    if (!schedule_ready) {
        ImGui::EndDisabled();
    }
}

void MainControlWindow::RenderTournamentModal() {
    if (pending_open_tournament_modal_) {
        ImGui::OpenPopup("Tournament Settings");
        pending_open_tournament_modal_ = false;
    }

    bool modal_open = show_tournament_modal_;
    if (ImGui::BeginPopupModal(
            "Tournament Settings",
            &modal_open,
            ImGuiWindowFlags_AlwaysAutoResize)) {
        // 1. Tournament dropdown
        ImGui::TextUnformatted("Tournament:");
        int selected_to_apply = -2;  // -2 = unchanged, -1 = Social, >=0 = index
        {
            std::lock_guard<std::mutex> lock(competitions_mutex_);
            const std::string preview = GetCompetitionDropdownTextLocked();
            const bool is_disabled =
                (competition_state_ != CompetitionLoadingState::kLoaded);

            if (is_disabled) {
                ImGui::BeginDisabled(true);
            }

            ImGui::SetNextItemWidth(340.0f);
            if (ImGui::BeginCombo("##TournamentDropdown", preview.c_str())) {
                const bool is_social = (selected_competition_index_ < 0);
                if (ImGui::Selectable("Social", is_social)) {
                    selected_to_apply = -1;
                }
                if (is_social) {
                    ImGui::SetItemDefaultFocus();
                }

                for (size_t i = 0; i < competitions_.size(); ++i) {
                    const bool is_selected =
                        (selected_competition_index_ == static_cast<int>(i));
                    ImGui::PushID(static_cast<int>(i));
                    if (ImGui::Selectable(
                            competitions_[i].GetName().c_str(), is_selected)) {
                        selected_to_apply = static_cast<int>(i);
                    }
                    if (is_selected) {
                        ImGui::SetItemDefaultFocus();
                    }
                    ImGui::PopID();
                }
                ImGui::EndCombo();
            }

            if (is_disabled) {
                ImGui::EndDisabled();
            }

            if (competition_state_ == CompetitionLoadingState::kError &&
                !competition_error_message_.empty() &&
                ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
                ImGui::SetTooltip("%s", competition_error_message_.c_str());
            }
        }

        if (selected_to_apply != -2) {
            SelectCompetition(selected_to_apply);
        }

        ImGui::Spacing();

        const bool has_tournament = (GetSelectedCompetitionIndex() >= 0);
        const bool is_sched_loading = schedule_loading_;
        const std::string sched_error = GetScheduleErrorMessage();
        const auto sorted_schedule = state_store_.GetSortedSchedule();

        // 2. Current match (Overridable)
        RenderTournamentMatchSelector(
            "Current match:",
            "##CurrentMatchDropdown",
            "Override##CurrentMatchOverride",
            GetCurrentMatchDropdownText(),
            has_tournament,
            is_sched_loading,
            sched_error,
            IsCurrentMatchOverridden(),
            state_store_.GetEffectiveCurrentMatchIndex(),
            sorted_schedule,
            [this](bool enabled) { SetCurrentMatchOverrideEnabled(enabled); },
            [this](int idx) { SelectCurrentMatchOverride(idx); });

        ImGui::Spacing();

        // 3. Next match (Overridable)
        RenderTournamentMatchSelector(
            "Next match:",
            "##NextMatchDropdown",
            "Override##NextMatchOverride",
            GetNextMatchDropdownText(),
            has_tournament,
            is_sched_loading,
            sched_error,
            IsNextMatchOverridden(),
            state_store_.GetEffectiveNextMatchIndex(),
            sorted_schedule,
            [this](bool enabled) { SetNextMatchOverrideEnabled(enabled); },
            [this](int idx) { SelectNextMatchOverride(idx); });

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
        ImGui::TextUnformatted("Audio");
        ImGui::Spacing();
        RenderSoundMixSelector();
        ImGui::Spacing();
        RenderAudioOutputSelector();

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
        ImGui::TextUnformatted("Replay");
        ImGui::Spacing();
        bool replay_enabled = global_config_.replay_enabled;
        if (ImGui::Checkbox("Enable Replay", &replay_enabled)) {
            SetReplayEnabled(replay_enabled);
        }
        int replay_buffer_sec = std::clamp(
            global_config_.replay_buffer_seconds,
            GlobalConfig::kMinReplayBufferSeconds,
            GlobalConfig::kMaxReplayBufferSeconds);
        const std::string buffer_label =
            FormatReplayBufferDuration(replay_buffer_sec);
        ImGui::SetNextItemWidth(260.0f);
        if (ImGui::SliderInt(
                "Replay Buffer",
                &replay_buffer_sec,
                GlobalConfig::kMinReplayBufferSeconds,
                GlobalConfig::kMaxReplayBufferSeconds,
                buffer_label.c_str())) {
            SetReplayBufferSeconds(replay_buffer_sec);
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        if (ImGui::Button("Close", ImVec2(120.0f, 0.0f))) {
            CloseTournamentDialog();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    if (!modal_open && show_tournament_modal_) {
        CloseTournamentDialog();
    }
}

}  // namespace live_renderer
