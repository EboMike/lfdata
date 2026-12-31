#include <gtest/gtest.h>
#include <filesystem>
#include <fstream>
#include <imgui.h>
#include <yaml-cpp/yaml.h>
#include "live_renderer/config/config_serializer.hpp"
#include "live_renderer/lfstats/lfstats_fetcher.hpp"
#include "live_renderer/network/protocol_parser.hpp"
#include "live_renderer/network/tcp_consumer_client.hpp"
#include "live_renderer/state/live_state_store.hpp"
#include "live_renderer/version.hpp"
#include "live_renderer/windows/main_control_window.hpp"

using namespace live_renderer;

TEST(MainControlWindowTest, DisplaysInitialConnectionStatus) {
    GlobalConfig global_cfg{"127.0.0.1", 8001, "ui_layout.yaml"};
    UIConfig ui_cfg;
    LiveStateStore store;
    ProtocolParser parser(store);
    TcpConsumerClient client(parser, global_cfg.host, global_cfg.port);

    MainControlWindow win("test_ctrl_cfg.yaml", global_cfg, ui_cfg, store, client);

    EXPECT_EQ(win.GetConnectionStatus(), ConnectionStatus::Disconnected);
    EXPECT_EQ(win.GetConnectionStatusText(), "Disconnected (127.0.0.1:8001)");
    auto color = win.GetConnectionStatusColor();
    EXPECT_GT(color[0], 0.8f);  // Red channel dominant when disconnected
}

TEST(MainControlWindowTest, ReconnectResetsStateAndTriggersCallback) {
    GlobalConfig global_cfg{"127.0.0.1", 8001, "ui_layout.yaml"};
    UIConfig ui_cfg;
    LiveStateStore store;
    ProtocolParser parser(store);
    TcpConsumerClient client(parser, global_cfg.host, global_cfg.port);

    // Populate state store with a player
    store.ResetSession();
    store.UpdatePlayerDescription(11, "Alpha", "#101", 1, "commander");
    ASSERT_FALSE(store.GetSnapshot().players.empty());
    ASSERT_TRUE(store.GetSnapshot().in_session);

    MainControlWindow win("test_ctrl_cfg.yaml", global_cfg, ui_cfg, store, client);
    bool reconnect_called = false;
    MainControlWindow::Callbacks cbs;
    cbs.on_reconnect = [&]() { reconnect_called = true; };
    win.SetCallbacks(cbs);

    win.ClickReconnect();
    EXPECT_TRUE(reconnect_called);
    EXPECT_TRUE(store.GetSnapshot().players.empty());
    EXPECT_FALSE(store.GetSnapshot().in_session);
}

TEST(MainControlWindowTest, UIEditorButtonEntersEditorMode) {
    GlobalConfig global_cfg;
    UIConfig ui_cfg;
    LiveStateStore store;
    ProtocolParser parser(store);
    TcpConsumerClient client(parser, global_cfg.host, global_cfg.port);

    MainControlWindow win("test_ctrl_cfg.yaml", global_cfg, ui_cfg, store, client);
    bool editor_entered = false;
    MainControlWindow::Callbacks cbs;
    cbs.on_enter_ui_editor = [&]() { editor_entered = true; };
    win.SetCallbacks(cbs);

    EXPECT_FALSE(win.IsInUIEditorMode());
    win.ClickUIEditor();
    EXPECT_TRUE(win.IsInUIEditorMode());
    EXPECT_TRUE(editor_entered);
}

TEST(MainControlWindowTest, QuitButtonRequiresConfirmation) {
    GlobalConfig global_cfg;
    UIConfig ui_cfg;
    LiveStateStore store;
    ProtocolParser parser(store);
    TcpConsumerClient client(parser, global_cfg.host, global_cfg.port);

    MainControlWindow win("test_ctrl_cfg.yaml", global_cfg, ui_cfg, store, client);

    EXPECT_FALSE(win.IsQuitConfirmationOpen());
    EXPECT_FALSE(win.IsQuitConfirmed());

    win.ClickQuit();
    EXPECT_TRUE(win.IsQuitConfirmationOpen());
    EXPECT_FALSE(win.IsQuitConfirmed());

    win.CancelQuit();
    EXPECT_FALSE(win.IsQuitConfirmationOpen());
    EXPECT_FALSE(win.IsQuitConfirmed());

    win.ClickQuit();
    win.ConfirmQuit();
    EXPECT_FALSE(win.IsQuitConfirmationOpen());
    EXPECT_TRUE(win.IsQuitConfirmed());
}

TEST(MainControlWindowTest, SettingsModalSavesCancelAndValidates) {
    const std::string cfg_path = "test_settings_modal.yaml";
    GlobalConfig global_cfg{"127.0.0.1", 8001, "ui_layout.yaml"};
    UIConfig ui_cfg;
    LiveStateStore store;
    ProtocolParser parser(store);
    TcpConsumerClient client(parser, global_cfg.host, global_cfg.port);

    MainControlWindow win(cfg_path, global_cfg, ui_cfg, store, client);

    // Test Cancel leaves config untouched
    win.OpenSettingsDialog();
    EXPECT_TRUE(win.IsSettingsDialogOpen());
    win.SetDraftSettings("192.168.1.99", 8000, "ignored.yaml");
    win.CancelSettingsDialog();
    EXPECT_FALSE(win.IsSettingsDialogOpen());
    EXPECT_EQ(global_cfg.host, "127.0.0.1");
    EXPECT_EQ(global_cfg.port, 8001);

    // Test validation failure on invalid port
    win.OpenSettingsDialog();
    win.SetDraftSettings("10.0.0.42", 0, "arena_ui.yaml");
    EXPECT_FALSE(win.SaveSettingsDialog());
    EXPECT_TRUE(win.IsSettingsDialogOpen());
    EXPECT_FALSE(win.GetModalErrorMessage().empty());

    // Test valid Save
    win.SetDraftSettings("10.0.0.42", 9555, "arena_ui.yaml");
    EXPECT_TRUE(win.SaveSettingsDialog());
    EXPECT_FALSE(win.IsSettingsDialogOpen());
    EXPECT_TRUE(win.GetModalErrorMessage().empty());

    EXPECT_EQ(global_cfg.host, "10.0.0.42");
    EXPECT_EQ(global_cfg.port, 9555);
    EXPECT_EQ(global_cfg.ui_config_file, "arena_ui.yaml");
    EXPECT_EQ(client.GetHost(), "10.0.0.42");
    EXPECT_EQ(client.GetPort(), 9555);

    GlobalConfig disk_cfg;
    EXPECT_TRUE(ConfigSerializer::LoadGlobalConfig(cfg_path, disk_cfg));
    EXPECT_EQ(disk_cfg.host, "10.0.0.42");
    EXPECT_EQ(disk_cfg.port, 9555);

    std::filesystem::remove(cfg_path);
}

TEST(MainControlWindowTest, OpenConfigurationResetsProgramStateAndLoadsUI) {
    const std::string new_cfg_path = "test_open_new_cfg.yaml";
    const std::string new_ui_path = "test_open_new_ui.yaml";

    UIConfig saved_ui;
    WindowConfig wcfg;
    wcfg.id = 1;
    wcfg.title = "Custom Scoreboard Window";
    saved_ui.windows.push_back(wcfg);
    ASSERT_TRUE(ConfigSerializer::SaveUIConfig(new_ui_path, saved_ui));

    GlobalConfig saved_cfg{"192.168.10.20", 9123, new_ui_path};
    ASSERT_TRUE(ConfigSerializer::SaveGlobalConfig(new_cfg_path, saved_cfg));

    GlobalConfig global_cfg{"127.0.0.1", 8001, "ui_layout.yaml"};
    UIConfig ui_cfg;
    LiveStateStore store;
    store.ResetSession();
    store.UpdatePlayerDescription(11, "Alpha", "#101", 1, "commander");

    ProtocolParser parser(store);
    TcpConsumerClient client(parser, global_cfg.host, global_cfg.port);

    MainControlWindow win("initial.yaml", global_cfg, ui_cfg, store, client);
    win.ClickUIEditor();
    EXPECT_TRUE(win.IsInUIEditorMode());

    win.OpenConfigurationDialog();
    EXPECT_TRUE(win.IsOpenConfigDialogOpen());

    // Invalid file path should fail and stay open
    EXPECT_FALSE(win.ConfirmOpenConfiguration("non_existent_config_12345.yaml"));
    EXPECT_TRUE(win.IsOpenConfigDialogOpen());
    EXPECT_FALSE(win.GetModalErrorMessage().empty());

    // Global config referencing missing UI config dependency should fail
    const std::string broken_cfg_path = "test_open_missing_ui_dep.yaml";
    GlobalConfig broken_cfg{"10.0.0.1", 9000, "missing_ui_layout_999.yaml"};
    ASSERT_TRUE(ConfigSerializer::SaveGlobalConfig(broken_cfg_path, broken_cfg));
    EXPECT_FALSE(win.ConfirmOpenConfiguration(broken_cfg_path));
    EXPECT_TRUE(win.IsOpenConfigDialogOpen());
    EXPECT_FALSE(win.GetModalErrorMessage().empty());
    EXPECT_EQ(global_cfg.host, "127.0.0.1");
    std::filesystem::remove(broken_cfg_path);

    // Valid file path resets state and loads new config + UI config
    EXPECT_TRUE(win.ConfirmOpenConfiguration(new_cfg_path));
    EXPECT_FALSE(win.IsOpenConfigDialogOpen());
    EXPECT_FALSE(win.IsInUIEditorMode());
    EXPECT_EQ(global_cfg.host, "192.168.10.20");
    EXPECT_EQ(global_cfg.port, 9123);
    EXPECT_EQ(client.GetHost(), "192.168.10.20");
    EXPECT_EQ(client.GetPort(), 9123);
    EXPECT_TRUE(store.GetSnapshot().players.empty());
    EXPECT_FALSE(store.GetSnapshot().in_session);
    ASSERT_EQ(ui_cfg.windows.size(), 1u);
    EXPECT_EQ(ui_cfg.windows[0].title, "Custom Scoreboard Window");

    std::filesystem::remove(new_cfg_path);
    std::filesystem::remove(new_ui_path);
}

TEST(MainControlWindowTest, AboutModalAndMetadata) {
    GlobalConfig global_cfg;
    UIConfig ui_cfg;
    LiveStateStore store;
    ProtocolParser parser(store);
    TcpConsumerClient client(parser, global_cfg.host, global_cfg.port);

    MainControlWindow win("test_ctrl_cfg.yaml", global_cfg, ui_cfg, store, client);
    EXPECT_FALSE(win.IsAboutDialogOpen());

    win.OpenAboutDialog();
    EXPECT_TRUE(win.IsAboutDialogOpen());
    EXPECT_STREQ(
        MainControlWindow::GetApplicationName(), "LF Live Renderer");
    EXPECT_STREQ(
        MainControlWindow::GetApplicationVersion(), kLiveRendererVersion);
    EXPECT_STREQ(
        MainControlWindow::GetApplicationVersion(), "0.1.188");
    EXPECT_STREQ(
        MainControlWindow::GetApplicationAuthor(), "EboMike");

    win.CloseAboutDialog();
    EXPECT_FALSE(win.IsAboutDialogOpen());
}

TEST(MainControlWindowTest, InitialCompetitionLoadingState) {
    GlobalConfig global_cfg;
    UIConfig ui_cfg;
    LiveStateStore store;
    ProtocolParser parser(store);
    TcpConsumerClient client(parser, global_cfg.host, global_cfg.port);

    MainControlWindow win("test_ctrl_cfg.yaml", global_cfg, ui_cfg, store, client);

    EXPECT_EQ(win.GetCompetitionLoadingState(), CompetitionLoadingState::kLoading);
    EXPECT_EQ(win.GetCompetitionDropdownText(), "Loading...");
    EXPECT_TRUE(win.GetCompetitions().empty());
    EXPECT_EQ(win.GetSelectedCompetition(), nullptr);
    EXPECT_EQ(win.GetSelectedCompetitionIndex(), -1);
    EXPECT_EQ(win.GetSelectedCompetitionSlug(), "");
    EXPECT_TRUE(win.GetCompetitionErrorMessage().empty());
}

TEST(MainControlWindowTest, CompetitionFetchStartupInTestMode) {
    GlobalConfig global_cfg;
    UIConfig ui_cfg;
    LiveStateStore store;
    ProtocolParser parser(store);
    TcpConsumerClient client(parser, global_cfg.host, global_cfg.port);

    auto fetcher = std::make_shared<LFStatsFetcher>(true, "tests/fixtures/lfstats");
    MainControlWindow win("test_ctrl_cfg.yaml", global_cfg, ui_cfg, store, client, fetcher);

    EXPECT_TRUE(win.WaitForCompetitionFetch());
    EXPECT_EQ(win.GetCompetitionLoadingState(), CompetitionLoadingState::kLoaded);

    const auto competitions = win.GetCompetitions();
    ASSERT_EQ(competitions.size(), 2u);
    EXPECT_EQ(competitions[0].GetName(), "Syracuse Trios 2026");
    EXPECT_EQ(competitions[0].GetSlug(), "syracuse_trios_2026");
    EXPECT_EQ(competitions[1].GetName(), "Internationals 2026");
    EXPECT_EQ(competitions[1].GetSlug(), "internationals_2026");

    // Initially none selected ("Social")
    EXPECT_EQ(win.GetSelectedCompetitionIndex(), -1);
    EXPECT_EQ(win.GetCompetitionDropdownText(), "Social");
    EXPECT_EQ(win.GetSelectedCompetition(), nullptr);

    // Select first competition
    win.SelectCompetition(0);
    EXPECT_EQ(win.GetSelectedCompetitionIndex(), 0);
    ASSERT_NE(win.GetSelectedCompetition(), nullptr);
    EXPECT_EQ(win.GetSelectedCompetition()->GetName(), "Syracuse Trios 2026");
    EXPECT_EQ(win.GetSelectedCompetitionSlug(), "syracuse_trios_2026");
    EXPECT_EQ(win.GetCompetitionDropdownText(), "Syracuse Trios 2026");
    EXPECT_TRUE(win.WaitForCompetitionDetails());

    // Select second competition by slug
    EXPECT_TRUE(win.SelectCompetitionBySlug("internationals_2026"));
    EXPECT_EQ(win.GetSelectedCompetitionIndex(), 1);
    ASSERT_NE(win.GetSelectedCompetition(), nullptr);
    EXPECT_EQ(win.GetSelectedCompetition()->GetName(), "Internationals 2026");
    EXPECT_EQ(win.GetSelectedCompetitionSlug(), "internationals_2026");
    EXPECT_EQ(win.GetCompetitionDropdownText(), "Internationals 2026");
    EXPECT_TRUE(win.WaitForCompetitionDetails());

    // Select invalid slug fails and leaves current selection
    EXPECT_FALSE(win.SelectCompetitionBySlug("non_existent_comp"));
    EXPECT_EQ(win.GetSelectedCompetitionIndex(), 1);

    // Deselect with index -1 ("Social")
    win.SelectCompetition(-1);
    EXPECT_EQ(win.GetSelectedCompetitionIndex(), -1);
    EXPECT_EQ(win.GetCompetitionDropdownText(), "Social");
}

TEST(MainControlWindowTest, CompetitionSelectionInvokesCallback) {
    GlobalConfig global_cfg;
    UIConfig ui_cfg;
    LiveStateStore store;
    ProtocolParser parser(store);
    TcpConsumerClient client(parser, global_cfg.host, global_cfg.port);

    auto fetcher = std::make_shared<LFStatsFetcher>(true, "tests/fixtures/lfstats");
    MainControlWindow win("test_ctrl_cfg.yaml", global_cfg, ui_cfg, store, client, fetcher);

    EXPECT_TRUE(win.WaitForCompetitionFetch());

    CompetitionInfo selected_comp;
    bool callback_called = false;
    MainControlWindow::Callbacks cbs;
    cbs.on_competition_selected = [&](const CompetitionInfo& comp) {
        selected_comp = comp;
        callback_called = true;
    };
    win.SetCallbacks(cbs);

    win.SelectCompetition(0);
    EXPECT_TRUE(callback_called);
    EXPECT_EQ(selected_comp.GetName(), "Syracuse Trios 2026");
    EXPECT_EQ(selected_comp.GetSlug(), "syracuse_trios_2026");

    callback_called = false;
    win.SelectCompetitionBySlug("internationals_2026");
    EXPECT_TRUE(callback_called);
    EXPECT_EQ(selected_comp.GetName(), "Internationals 2026");
    EXPECT_EQ(selected_comp.GetSlug(), "internationals_2026");
}

TEST(MainControlWindowTest, CompetitionFetchErrorState) {
    GlobalConfig global_cfg;
    UIConfig ui_cfg;
    LiveStateStore store;
    ProtocolParser parser(store);
    TcpConsumerClient client(parser, global_cfg.host, global_cfg.port);

    auto fetcher = std::make_shared<LFStatsFetcher>(false);
    fetcher->SetHttpTransport(
        [](const std::string&, const std::string&, int64_t) -> std::string {
            throw std::runtime_error("Server unreachable: 503 Service Unavailable");
        });

    MainControlWindow win("test_ctrl_cfg.yaml", global_cfg, ui_cfg, store, client, fetcher);

    EXPECT_TRUE(win.WaitForCompetitionFetch());
    EXPECT_EQ(win.GetCompetitionLoadingState(), CompetitionLoadingState::kError);
    EXPECT_EQ(win.GetCompetitionDropdownText(), "ERROR");
    EXPECT_NE(win.GetCompetitionErrorMessage().find("Server unreachable"), std::string::npos);
    EXPECT_TRUE(win.GetCompetitions().empty());
}

TEST(MainControlWindowTest, RenderImGuiWithCompetitionDropdownStates) {
    IMGUI_CHECKVERSION();
    ImGuiContext* ctx = ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(420.0f, 340.0f);

    unsigned char* pixels = nullptr;
    int width = 0;
    int height = 0;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);

    GlobalConfig global_cfg;
    UIConfig ui_cfg;
    LiveStateStore store;
    ProtocolParser parser(store);
    TcpConsumerClient client(parser, global_cfg.host, global_cfg.port);

    MainControlWindow win("test_ctrl_cfg.yaml", global_cfg, ui_cfg, store, client);

    // Frame 1: Loading state (element disabled, text "Loading...")
    win.SetCompetitionLoadingForTesting();
    ImGui::NewFrame();
    win.RenderImGui();
    ImGui::Render();
    EXPECT_EQ(win.GetCompetitionDropdownText(), "Loading...");

    // Frame 2: Error state (element disabled, text "ERROR")
    win.SetCompetitionErrorForTesting("Network timeout connecting to server");
    ImGui::NewFrame();
    win.RenderImGui();
    ImGui::Render();
    EXPECT_EQ(win.GetCompetitionDropdownText(), "ERROR");
    EXPECT_EQ(win.GetCompetitionErrorMessage(), "Network timeout connecting to server");

    // Frame 3: Loaded state with competitions (default is Social)
    std::vector<CompetitionInfo> test_comps = {
        CompetitionInfo("Loveland Nationals 2026", "loveland_nationals_2026"),
        CompetitionInfo("Brisbane League 2026", "brisbane_league_2026")
    };
    win.SetCompetitionsForTesting(test_comps);
    win.ClickTournament();
    EXPECT_TRUE(win.IsTournamentDialogOpen());
    ImGui::NewFrame();
    win.RenderImGui();
    ImGui::Render();
    EXPECT_EQ(win.GetCompetitionDropdownText(), "Social");

    // Frame 4: Select competition and render
    win.SelectCompetition(0);
    ImGui::NewFrame();
    win.RenderImGui();
    ImGui::Render();
    EXPECT_EQ(win.GetCompetitionDropdownText(), "Loveland Nationals 2026");
    win.CloseTournamentDialog();
    EXPECT_FALSE(win.IsTournamentDialogOpen());

    ImGui::DestroyContext(ctx);
}

TEST(MainControlWindowTest, SelectingCompetitionUpdatesPlayerDetailsInStateStore) {
    GlobalConfig global_cfg;
    UIConfig ui_cfg;
    LiveStateStore store;
    ProtocolParser parser(store);
    TcpConsumerClient client(parser, global_cfg.host, global_cfg.port);

    // Add player before competition is selected
    parser.ParseLine("16\t100\t11\tBaden\t#4-1-101\t1\tcommander\r\n");
    parser.ParseLine("16\t100\t12\tSunny\t#4-1-102\t1\theavy\r\n");

    auto fetcher = std::make_shared<LFStatsFetcher>(true, "tests/fixtures/lfstats");
    MainControlWindow win("test_ctrl_cfg.yaml", global_cfg, ui_cfg, store, client, fetcher);
    ASSERT_TRUE(win.WaitForCompetitionFetch(3000));

    EXPECT_TRUE(win.SelectCompetitionBySlug("syracuse_trios_2026"));
    EXPECT_TRUE(win.WaitForCompetitionDetails(3000));

    auto s = store.GetSnapshot();
    ASSERT_TRUE(s.players.contains(11));
    EXPECT_EQ(s.players[11].picture_url, "https://example.com/players/baden.png");
    EXPECT_EQ(s.players[11].team_name, "Baden's Overly Optimistic Buddies");

    ASSERT_TRUE(s.players.contains(12));
    EXPECT_EQ(s.players[12].picture_url, global_cfg.default_profile_picture_url);
    EXPECT_EQ(s.players[12].team_name, "Baden's Overly Optimistic Buddies");
    EXPECT_EQ(s.competition_name, "Syracuse Trios 2026");

    EXPECT_TRUE(win.HasSchedule());
    EXPECT_EQ(win.GetSchedule().size(), 5u);
    EXPECT_EQ(win.GetSchedule()[0].GetGameName(), "R1 M1 G1");

    std::filesystem::remove("test_ctrl_cfg.yaml");
}

TEST(MainControlWindowTest, FetchTournamentScheduleDirectly) {
    GlobalConfig global_cfg;
    UIConfig ui_cfg;
    LiveStateStore store;
    ProtocolParser parser(store);
    TcpConsumerClient client(parser, global_cfg.host, global_cfg.port);

    auto fetcher = std::make_shared<LFStatsFetcher>(true, "tests/fixtures/lfstats");
    MainControlWindow win("test_sched_cfg.yaml", global_cfg, ui_cfg, store, client, fetcher);

    bool callback_called = false;
    MainControlWindow::Callbacks cbs;
    cbs.on_schedule_loaded = [&](const std::vector<ScheduledGame>& games) {
        callback_called = true;
        EXPECT_EQ(games.size(), 5u);
    };
    win.SetCallbacks(cbs);

    win.FetchTournamentSchedule("syracuse_trios_2026");
    EXPECT_TRUE(win.WaitForSchedule(3000));
    EXPECT_TRUE(callback_called);
    EXPECT_TRUE(win.HasSchedule());
    EXPECT_EQ(win.GetSchedule().size(), 5u);

    std::filesystem::remove("test_sched_cfg.yaml");
}

TEST(MainControlWindowTest, SettingsDialogUpdatesDefaultProfilePictureUrl) {
    GlobalConfig global_cfg;
    UIConfig ui_cfg;
    LiveStateStore store;
    ProtocolParser parser(store);
    TcpConsumerClient client(parser, global_cfg.host, global_cfg.port);

    MainControlWindow win("test_settings_pic.yaml", global_cfg, ui_cfg, store, client);
    win.OpenSettingsDialog();
    win.SetDraftSettings(
        "127.0.0.1", 8001, "ui_layout.yaml", "https://custom.example.com/fallback.png");
    EXPECT_TRUE(win.SaveSettingsDialog());

    EXPECT_EQ(
        store.GetDefaultProfilePictureUrl(), "https://custom.example.com/fallback.png");
    EXPECT_EQ(
        global_cfg.default_profile_picture_url, "https://custom.example.com/fallback.png");

    std::filesystem::remove("test_settings_pic.yaml");
}

TEST(MainControlWindowTest, TournamentDialogMatchSelectionAndOverrides) {
    GlobalConfig global_cfg;
    UIConfig ui_cfg;
    LiveStateStore store;
    ProtocolParser parser(store);
    TcpConsumerClient client(parser, global_cfg.host, global_cfg.port);

    auto fetcher = std::make_shared<LFStatsFetcher>(
        true, "tests/fixtures/lfstats");
    MainControlWindow win(
        "test_tourn_dlg.yaml", global_cfg, ui_cfg, store, client, fetcher);
    ASSERT_TRUE(win.WaitForCompetitionFetch(3000));

    // Default Social state
    EXPECT_EQ(win.GetCompetitionDropdownText(), "Social");
    EXPECT_EQ(win.GetCurrentMatchDropdownText(), "(not set)");
    EXPECT_EQ(win.GetNextMatchDropdownText(), "(not set)");
    EXPECT_FALSE(win.IsCurrentMatchOverridden());
    EXPECT_FALSE(win.IsNextMatchOverridden());

    // Open and close dialog
    win.ClickTournament();
    EXPECT_TRUE(win.IsTournamentDialogOpen());
    win.CloseTournamentDialog();
    EXPECT_FALSE(win.IsTournamentDialogOpen());

    // Select Syracuse fixture (all 5 games in fixture already have scores)
    ASSERT_TRUE(win.SelectCompetitionBySlug("syracuse_trios_2026"));
    ASSERT_TRUE(win.WaitForCompetitionDetails(3000));
    EXPECT_EQ(win.GetCurrentMatchDropdownText(), "(tournament over)");
    EXPECT_EQ(win.GetNextMatchDropdownText(), "(no more games)");
    EXPECT_TRUE(store.GetSnapshot().competition_team_1_name.empty());
    EXPECT_TRUE(store.GetSnapshot().next_scheduled_game_team_1_name.empty());

    // Enable override on Current match -> starts at "(not set)" since
    // tournament was over, then select game 0 -> Next match automatically
    // becomes game 1
    win.SetCurrentMatchOverrideEnabled(true);
    EXPECT_TRUE(win.IsCurrentMatchOverridden());
    EXPECT_EQ(win.GetCurrentMatchDropdownText(), "(not set)");

    win.SelectCurrentMatchOverride(0);
    const auto sorted = win.GetSortedSchedule();
    ASSERT_GE(sorted.size(), 2u);
    EXPECT_EQ(
        win.GetCurrentMatchDropdownText(),
        MainControlWindow::FormatScheduledGameLabel(sorted[0]));
    EXPECT_EQ(
        win.GetNextMatchDropdownText(),
        MainControlWindow::FormatScheduledGameLabel(sorted[1]));
    EXPECT_EQ(
        store.GetSnapshot().competition_team_1_name,
        sorted[0].GetTeamNames()[0]);
    EXPECT_EQ(
        store.GetSnapshot().next_scheduled_game_team_1_name,
        sorted[1].GetTeamNames()[0]);

    // Override Next match to game 3, then set to "not set" (-1)
    win.SetNextMatchOverrideEnabled(true);
    EXPECT_TRUE(win.IsNextMatchOverridden());
    win.SelectNextMatchOverride(3);
    EXPECT_EQ(
        win.GetNextMatchDropdownText(),
        MainControlWindow::FormatScheduledGameLabel(sorted[3]));
    EXPECT_EQ(
        store.GetSnapshot().next_scheduled_game_team_1_name,
        sorted[3].GetTeamNames()[0]);

    win.SelectNextMatchOverride(-1);
    EXPECT_EQ(win.GetNextMatchDropdownText(), "(not set)");
    EXPECT_TRUE(store.GetSnapshot().next_scheduled_game_team_1_name.empty());

    // Disable Next match override -> reverts to game 1 (following game 0)
    win.SetNextMatchOverrideEnabled(false);
    EXPECT_FALSE(win.IsNextMatchOverridden());
    EXPECT_EQ(
        win.GetNextMatchDropdownText(),
        MainControlWindow::FormatScheduledGameLabel(sorted[1]));

    // Disable Current match override -> reverts to "(tournament over)"
    win.SetCurrentMatchOverrideEnabled(false);
    EXPECT_FALSE(win.IsCurrentMatchOverridden());
    EXPECT_EQ(win.GetCurrentMatchDropdownText(), "(tournament over)");
    EXPECT_EQ(win.GetNextMatchDropdownText(), "(no more games)");

    // Switch back to Social -> clears competition and match values
    win.SelectCompetition(-1);
    EXPECT_EQ(win.GetCompetitionDropdownText(), "Social");
    EXPECT_EQ(win.GetCurrentMatchDropdownText(), "(not set)");
    EXPECT_EQ(win.GetNextMatchDropdownText(), "(not set)");
    EXPECT_TRUE(store.GetSnapshot().competition_name.empty());

    std::filesystem::remove("test_tourn_dlg.yaml");
}

TEST(MainControlWindowTest, TournamentDialogRendersAllMatchStatesInImGui) {
    IMGUI_CHECKVERSION();
    ImGuiContext* ctx = ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(600.0f, 500.0f);

    unsigned char* pixels = nullptr;
    int width = 0;
    int height = 0;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);

    GlobalConfig global_cfg;
    UIConfig ui_cfg;
    LiveStateStore store;
    ProtocolParser parser(store);
    TcpConsumerClient client(parser, global_cfg.host, global_cfg.port);

    auto fetcher = std::make_shared<LFStatsFetcher>(
        true, "tests/fixtures/lfstats");
    MainControlWindow win(
        "test_tourn_imgui.yaml", global_cfg, ui_cfg, store, client, fetcher);
    ASSERT_TRUE(win.WaitForCompetitionFetch(3000));
    ASSERT_TRUE(win.SelectCompetitionBySlug("syracuse_trios_2026"));
    ASSERT_TRUE(win.WaitForCompetitionDetails(3000));

    win.OpenTournamentDialog();
    win.SetCurrentMatchOverrideEnabled(true);
    win.SelectCurrentMatchOverride(1);
    win.SetNextMatchOverrideEnabled(true);
    win.SelectNextMatchOverride(2);

    ImGui::NewFrame();
    win.RenderImGui();
    ImGui::Render();

    ImGui::DestroyContext(ctx);
    std::filesystem::remove("test_tourn_imgui.yaml");
}

TEST(MainControlWindowTest, PreferredCompetitionAutoSelectsOnFetchAndClears) {
    GlobalConfig global_cfg;
    UIConfig ui_cfg;
    LiveStateStore store;
    ProtocolParser parser(store);
    TcpConsumerClient client(parser, global_cfg.host, global_cfg.port);

    auto fetcher = std::make_shared<LFStatsFetcher>(
        true, "tests/fixtures/lfstats");
    MainControlWindow win(
        "test_pref_comp.yaml", global_cfg, ui_cfg, store, client, fetcher);
    win.SetPreferredCompetitionSlug("internationals_2026");
    EXPECT_EQ(win.GetPreferredCompetitionSlug(), "internationals_2026");

    ASSERT_TRUE(win.WaitForCompetitionFetch(3000));
    EXPECT_EQ(win.GetSelectedCompetitionSlug(), "internationals_2026");

    CompetitionInfo last_comp;
    int callback_count = 0;
    MainControlWindow::Callbacks cbs;
    cbs.on_competition_selected = [&](const CompetitionInfo& comp) {
        last_comp = comp;
        callback_count++;
    };
    win.SetCallbacks(cbs);

    win.SelectCompetition(-1);
    EXPECT_EQ(callback_count, 1);
    EXPECT_TRUE(last_comp.GetSlug().empty());
    EXPECT_TRUE(win.GetSelectedCompetitionSlug().empty());
    EXPECT_TRUE(win.GetPreferredCompetitionSlug().empty());
}

TEST(MainControlWindowTest, StreamSettingsDialogSaveAndCancel) {
    const std::string cfg_path = "test_stream_settings_cfg.yaml";
    std::filesystem::remove(cfg_path);

    GlobalConfig global_cfg;
    UIConfig ui_cfg;
    LiveStateStore store;
    ProtocolParser parser(store);
    TcpConsumerClient client(parser, global_cfg.host, global_cfg.port);

    auto fetcher = std::make_shared<LFStatsFetcher>(
        true, "tests/fixtures/lfstats");
    MainControlWindow win(
        cfg_path, global_cfg, ui_cfg, store, client, fetcher);

    bool cb_called = false;
    bool cb_enabled = false;
    int64_t cb_latency = -1;
    MainControlWindow::Callbacks cbs;
    cbs.on_stream_settings_changed = [&](bool enabled, int64_t latency_ms) {
        cb_called = true;
        cb_enabled = enabled;
        cb_latency = latency_ms;
    };
    win.SetCallbacks(cbs);

    EXPECT_FALSE(win.IsStreamSettingsDialogOpen());
    win.ClickStreamSettings();
    EXPECT_TRUE(win.IsStreamSettingsDialogOpen());

    win.SetDraftStreamSettings(true, 2000);
    win.CancelStreamSettingsDialog();
    EXPECT_FALSE(win.IsStreamSettingsDialogOpen());
    EXPECT_FALSE(global_cfg.stream_realtime_delay);
    EXPECT_EQ(global_cfg.stream_latency_ms, 0);
    EXPECT_FALSE(cb_called);

    win.OpenStreamSettingsDialog();
    win.SetDraftStreamSettings(true, 2500);
    EXPECT_TRUE(win.SaveStreamSettingsDialog());
    EXPECT_FALSE(win.IsStreamSettingsDialogOpen());
    EXPECT_TRUE(global_cfg.stream_realtime_delay);
    EXPECT_EQ(global_cfg.stream_latency_ms, 2500);
    EXPECT_TRUE(cb_called);
    EXPECT_TRUE(cb_enabled);
    EXPECT_EQ(cb_latency, 2500);

    GlobalConfig reloaded;
    EXPECT_TRUE(ConfigSerializer::LoadGlobalConfig(cfg_path, reloaded));
    EXPECT_TRUE(reloaded.stream_realtime_delay);
    EXPECT_EQ(reloaded.stream_latency_ms, 2500);

    std::filesystem::remove(cfg_path);
}

TEST(MainControlWindowTest, PollsAndCachesMemberDetailsForPlayers) {
    GlobalConfig global_cfg;
    UIConfig ui_cfg;
    LiveStateStore store;
    ProtocolParser parser(store);
    TcpConsumerClient client(parser, global_cfg.host, global_cfg.port);

    int fetch_count = 0;
    auto mock_transport = [&](const std::string&,
                              const std::string&,
                              const std::string&,
                              int64_t) -> std::string {
        fetch_count++;
        return R"({"requestId":1,"centre":[{"name":"Arena","codename":"EboMike","avatar":"118","joined":"2020-01-01","missions":42,"skillLevelNum":3,"skillLevelName":"Journeyman","summary":[]}]})";
    };
    auto iplay_fetcher = std::make_shared<IPlayLaserforceFetcher>(
        IPlayLaserforceFetcherOptions{}, mock_transport);

    MainControlWindow win(
        "test_ipl_poll_cfg.yaml",
        global_cfg,
        ui_cfg,
        store,
        client,
        nullptr,
        iplay_fetcher);

    // Non-member pack ID should not trigger fetch; member ID @4-1-101 should.
    store.UpdatePlayerDescription(1, "Guest", "#101", 1, "scout");
    store.UpdatePlayerDescription(2, "EboMike", "@4-1-101", 1, "commander");
    win.PollMemberDetailsFetches();

    // Wait briefly for detached async fetch to update LiveStateStore
    for (int i = 0; i < 100; ++i) {
        auto snap = store.GetSnapshot();
        if (snap.players.count(2) &&
            snap.players.at(2).member_details.has_value()) {
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }

    auto snap = store.GetSnapshot();
    ASSERT_TRUE(snap.players.count(1));
    EXPECT_TRUE(snap.players.at(1).member_id.empty());
    EXPECT_FALSE(snap.players.at(1).member_details.has_value());

    ASSERT_TRUE(snap.players.count(2));
    EXPECT_EQ(snap.players.at(2).member_id, "4-1-101");
    ASSERT_TRUE(snap.players.at(2).member_details.has_value());
    EXPECT_EQ(snap.players.at(2).member_details->centres.size(), 1u);
    EXPECT_EQ(snap.players.at(2).member_details->centres[0].missions, 42);
    EXPECT_EQ(fetch_count, 1);

    // Polling again should not re-fetch the same member_id
    win.PollMemberDetailsFetches();
    EXPECT_EQ(fetch_count, 1);
}

TEST(MainControlWindowTest, PollSm5RoleStatsFetchesOnceAndAttachesToStore) {
    GlobalConfig global_cfg;
    UIConfig ui_cfg;
    LiveStateStore store;
    ProtocolParser parser(store);
    TcpConsumerClient client(parser, global_cfg.host, global_cfg.port);

    auto stats_fetcher = std::make_shared<LFStatsFetcher>(false);
    stats_fetcher->SetApiKey("query_key_test");

    int post_count = 0;
    stats_fetcher->SetHttpPostTransport(
        [&](const std::string&,
            const std::string&,
            const std::string&,
            const std::string&,
            int64_t) -> std::string {
            post_count++;
            return R"({
                "data": {
                    "players": [
                        {
                            "ipl_id": "#3HcR6fG",
                            "member_id": null,
                            "callsign": "Sabo",
                            "breakdown": [
                                { "position": "commander", "games": 300 },
                                { "position": "scout", "games": 150 }
                            ]
                        },
                        {
                            "ipl_id": "#999999",
                            "member_id": "4-1-101",
                            "callsign": "EboMike",
                            "breakdown": [
                                { "position": "heavy", "games": 88 }
                            ]
                        }
                    ]
                }
            })";
        });

    MainControlWindow win(
        "test_sm5_poll_cfg.yaml",
        global_cfg,
        ui_cfg,
        store,
        client,
        stats_fetcher);

    store.UpdatePlayerDescription(1, "Sabo", "#3HcR6fG", 1, "commander");
    store.UpdatePlayerDescription(2, "EboMike", "@4-1-101", 1, "heavy");
    win.PollSm5RoleStatsFetches();

    for (int i = 0; i < 100; ++i) {
        auto snap = store.GetSnapshot();
        if (snap.players.count(1) &&
            snap.players.at(1).sm5_role_stats.has_value() &&
            snap.players.count(2) &&
            snap.players.at(2).sm5_role_stats.has_value()) {
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }

    auto snap = store.GetSnapshot();
    ASSERT_TRUE(snap.players.at(1).sm5_role_stats.has_value());
    ASSERT_EQ(snap.players.at(1).sm5_role_stats->roles.size(), 2u);
    EXPECT_EQ(snap.players.at(1).sm5_role_stats->roles[0].role, "commander");
    EXPECT_EQ(snap.players.at(1).sm5_role_stats->roles[0].games, 300);

    ASSERT_TRUE(snap.players.at(2).sm5_role_stats.has_value());
    ASSERT_EQ(snap.players.at(2).sm5_role_stats->roles.size(), 1u);
    EXPECT_EQ(snap.players.at(2).sm5_role_stats->roles[0].role, "heavy");
    EXPECT_EQ(snap.players.at(2).sm5_role_stats->roles[0].games, 88);
    EXPECT_EQ(post_count, 1);

    // Polling again must not re-fetch the same players
    win.PollSm5RoleStatsFetches();
    EXPECT_EQ(post_count, 1);
}

TEST(MainControlWindowTest, StreamControlDialogAndFocusPlayers) {
    GlobalConfig global_cfg;
    UIConfig ui_cfg;
    LiveStateStore store;
    ProtocolParser parser(store);
    TcpConsumerClient client(parser, global_cfg.host, global_cfg.port);

    MainControlWindow win(
        "test_stream_control_cfg.yaml", global_cfg, ui_cfg, store, client);

    size_t last_cb_slot = 99;
    int last_cb_player = -1;
    MainControlWindow::Callbacks cbs;
    cbs.on_focus_player_changed = [&](size_t slot_index, int player_id) {
        last_cb_slot = slot_index;
        last_cb_player = player_id;
    };
    win.SetCallbacks(cbs);

    // Dialog opens and closes cleanly
    EXPECT_FALSE(win.IsStreamControlDialogOpen());
    win.ClickStreamControl();
    EXPECT_TRUE(win.IsStreamControlDialogOpen());
    win.CloseStreamControlDialog();
    EXPECT_FALSE(win.IsStreamControlDialogOpen());

    // Add real players and dummy team totals players
    store.UpdateTeamDescription(1, "Fire", "#FF5000", 101);
    store.UpdateTeamDescription(2, "Earth", "#A0FF00", 102);
    store.UpdatePlayerDescription(11, "Zed", "#101", 1, "commander");
    store.UpdatePlayerDescription(12, "alpha", "#102", 1, "scout");
    store.UpdatePlayerDescription(21, "Beta", "#201", 2, "heavy");

    // Available focus players exclude dummies and are sorted by name
    const auto available = win.GetAvailableFocusPlayers();
    ASSERT_EQ(available.size(), 3u);
    EXPECT_EQ(available[0].first, 12);
    EXPECT_EQ(available[0].second, "alpha");
    EXPECT_EQ(available[1].first, 21);
    EXPECT_EQ(available[1].second, "Beta");
    EXPECT_EQ(available[2].first, 11);
    EXPECT_EQ(available[2].second, "Zed");

    // Stream Control exposes Focus Player 1 and Focus Player 2 slot options
    const auto slots = MainControlWindow::GetFocusPlayerSlotOptions();
    ASSERT_EQ(slots.size(), 2u);
    EXPECT_EQ(slots[0].first, 0u);
    EXPECT_EQ(slots[0].second, "Focus Player 1");
    EXPECT_EQ(slots[1].first, 1u);
    EXPECT_EQ(slots[1].second, "Focus Player 2");

    EXPECT_EQ(win.GetFocusPlayerId(0), 0);
    EXPECT_EQ(win.GetFocusPlayerId(1), 0);
    EXPECT_FALSE(win.GetFocusPlayer(0).has_value());
    EXPECT_FALSE(win.GetFocusPlayer(1).has_value());
    EXPECT_EQ(win.GetFocusPlayerDropdownText(0), "(None)");
    EXPECT_EQ(win.GetFocusPlayerDropdownText(1), "(None)");

    // Assign Focus Player 2 before Focus Player 1 (slot 1 without slot 0)
    win.SelectFocusPlayer(1, 21);
    EXPECT_EQ(last_cb_slot, 1u);
    EXPECT_EQ(last_cb_player, 21);
    EXPECT_EQ(win.GetFocusPlayerId(0), 0);
    EXPECT_EQ(win.GetFocusPlayerId(1), 21);
    EXPECT_FALSE(win.GetFocusPlayer(0).has_value());
    ASSERT_TRUE(win.GetFocusPlayer(1).has_value());
    EXPECT_EQ(win.GetFocusPlayer(1)->id, 21);
    EXPECT_EQ(win.GetFocusPlayer(1)->name, "Beta");
    EXPECT_EQ(win.GetFocusPlayerDropdownText(0), "(None)");
    EXPECT_EQ(win.GetFocusPlayerDropdownText(1), "Beta");
    EXPECT_EQ(store.GetSnapshot().focus_player_ids, (std::vector<int>{0, 21}));

    // Assign Focus Player 1
    win.SelectFocusPlayer(0, 12);
    EXPECT_EQ(last_cb_slot, 0u);
    EXPECT_EQ(last_cb_player, 12);
    EXPECT_EQ(win.GetFocusPlayerId(0), 12);
    ASSERT_TRUE(win.GetFocusPlayer(0).has_value());
    EXPECT_EQ(win.GetFocusPlayer(0)->id, 12);
    EXPECT_EQ(win.GetFocusPlayer(0)->name, "alpha");
    EXPECT_EQ(win.GetFocusPlayerDropdownText(0), "alpha");
    EXPECT_EQ(
        store.GetSnapshot().focus_player_ids, (std::vector<int>{12, 21}));

    // Supports any number of focus players beyond slot 0 and 1
    store.SetFocusPlayer(3, 11);
    EXPECT_EQ(
        store.GetSnapshot().focus_player_ids,
        (std::vector<int>{12, 21, 0, 11}));
    EXPECT_EQ(store.GetFocusPlayerId(3), 11);

    // Dummy or non-existent player cannot be set as focus player
    store.SetFocusPlayer(0, 101);
    store.SetFocusPlayer(0, 999);
    EXPECT_EQ(store.GetFocusPlayerId(0), 12);

    // Clearing trailing slots trims focus_player_ids cleanly
    store.SetFocusPlayer(3, 0);
    EXPECT_EQ(
        store.GetSnapshot().focus_player_ids, (std::vector<int>{12, 21}));
    win.SelectFocusPlayer(1, 0);
    EXPECT_EQ(store.GetSnapshot().focus_player_ids, (std::vector<int>{12}));

    // Session reset clears focus players
    store.ResetSession();
    EXPECT_TRUE(store.GetSnapshot().focus_player_ids.empty());
    EXPECT_FALSE(win.GetFocusPlayer(0).has_value());
    EXPECT_EQ(win.GetFocusPlayerDropdownText(0), "(None)");
}

TEST(MainControlWindowTest, RenderImGuiWithStreamControlDialogOpen) {
    IMGUI_CHECKVERSION();
    ImGuiContext* ctx = ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(800.0f, 600.0f);
    unsigned char* pixels = nullptr;
    int width = 0;
    int height = 0;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);

    GlobalConfig global_cfg;
    UIConfig ui_cfg;
    LiveStateStore store;
    store.UpdatePlayerDescription(11, "Alpha", "#101", 1, "commander");
    store.UpdatePlayerDescription(12, "Bravo", "#102", 1, "scout");
    store.SetFocusPlayer(0, 11);

    ProtocolParser parser(store);
    TcpConsumerClient client(parser, global_cfg.host, global_cfg.port);
    MainControlWindow win(
        "test_stream_control_render.yaml", global_cfg, ui_cfg, store, client);
    win.ClickStreamControl();

    ImGui::NewFrame();
    win.RenderImGui();
    ImGui::Render();

    EXPECT_TRUE(win.IsStreamControlDialogOpen());
    EXPECT_EQ(win.GetFocusPlayerId(0), 11);

    ImGui::DestroyContext(ctx);
}

namespace {

class FakeAudioOutputForControlTest : public IAudioOutput {
public:
    std::vector<std::string> devices = {"Speakers (Realtek)", "OBS Virtual Audio"};
    bool fail_on_set_device = false;

    bool Open(const AudioFormat& format, AudioRenderCallback callback) override {
        format_ = format;
        callback_ = std::move(callback);
        open_ = true;
        return true;
    }
    void Close() override { open_ = false; }
    bool IsOpen() const override { return open_; }
    AudioFormat GetFormat() const override { return format_; }
    std::vector<std::string> GetAvailableDevices() const override {
        return devices;
    }
    bool SetDevice(const std::string& device_name) override {
        if (fail_on_set_device) {
            last_error_ = "Simulated device open failure";
            return false;
        }
        device_name_ = device_name;
        last_error_.clear();
        return true;
    }
    std::string GetDeviceName() const override { return device_name_; }
    std::string GetLastError() const override { return last_error_; }

private:
    bool open_ = false;
    AudioFormat format_;
    AudioRenderCallback callback_;
    std::string device_name_;
    std::string last_error_;
};

}  // namespace

TEST(MainControlWindowTest, StreamControlAudioOutputDeviceSelection) {
    GlobalConfig global_cfg;
    UIConfig ui_cfg;
    LiveStateStore store;
    ProtocolParser parser(store);
    TcpConsumerClient client(parser, global_cfg.host, global_cfg.port);
    MainControlWindow win(
        "test_stream_control_audio.yaml", global_cfg, ui_cfg, store, client);

    FakeAudioOutputForControlTest fake_audio;
    std::string callback_device;
    int callback_count = 0;
    win.SetAudioOutput(&fake_audio);
    win.SetOnAudioDeviceChangedCallback([&](const std::string& dev) {
        callback_device = dev;
        ++callback_count;
    });

    EXPECT_EQ(win.GetAvailableAudioDevices().size(), 2u);
    EXPECT_TRUE(win.GetSelectedAudioOutputDevice().empty());
    EXPECT_EQ(win.GetAudioOutputDeviceDropdownText(), "System Default");

    EXPECT_TRUE(win.SelectAudioOutputDevice("Speakers (Realtek)"));
    EXPECT_EQ(fake_audio.GetDeviceName(), "Speakers (Realtek)");
    EXPECT_EQ(win.GetSelectedAudioOutputDevice(), "Speakers (Realtek)");
    EXPECT_EQ(win.GetAudioOutputDeviceDropdownText(), "Speakers (Realtek)");
    EXPECT_EQ(callback_count, 1);
    EXPECT_EQ(callback_device, "Speakers (Realtek)");

    // Unavailable device still displays clearly if not in enumerated list.
    EXPECT_TRUE(win.SelectAudioOutputDevice("Disconnected USB Headset"));
    EXPECT_EQ(
        win.GetAudioOutputDeviceDropdownText(),
        "Disconnected USB Headset (Unavailable)");

    // Simulated backend failure preserves previous selection and records error.
    fake_audio.fail_on_set_device = true;
    EXPECT_FALSE(win.SelectAudioOutputDevice("OBS Virtual Audio"));
    EXPECT_FALSE(win.GetAudioOutputErrorMessage().empty());
    EXPECT_EQ(win.GetSelectedAudioOutputDevice(), "Disconnected USB Headset");
}

TEST(
    MainControlWindowTest,
    PollCompetitionRoleStatsFetchesSocialAndTournamentScopes) {
    GlobalConfig global_cfg;
    UIConfig ui_cfg;
    LiveStateStore store;
    ProtocolParser parser(store);
    TcpConsumerClient client(parser, global_cfg.host, global_cfg.port);

    auto stats_fetcher = std::make_shared<LFStatsFetcher>(false);
    stats_fetcher->SetApiKey("query_key_test");

    std::vector<std::string> observed_scopes;
    stats_fetcher->SetHttpPostTransport(
        [&](const std::string& url,
            const std::string& body,
            const std::string&,
            const std::string&,
            int64_t) -> std::string {
            YAML::Node req = YAML::Load(body);
            if (url == "https://lfstats.com/api/query/v1/player_stats") {
                const bool is_social = req["scope"]["game_kind"] &&
                    req["scope"]["game_kind"].as<std::string>() == "social";
                observed_scopes.push_back(
                    is_social
                        ? "social"
                        : req["scope"]["competitions"][0].as<std::string>());
                if (is_social) {
                    return R"({
                        "data": {
                            "players": [{
                                "ipl_id": "#3HcR6fG",
                                "callsign": "Sabo",
                                "breakdown": [{
                                    "position": "commander",
                                    "games": 10,
                                    "avg_hit_diff": 1.45
                                }]
                            }]
                        }
                    })";
                }
                return R"({
                    "data": {
                        "players": [{
                            "ipl_id": "#3HcR6fG",
                            "callsign": "Sabo",
                            "breakdown": [{
                                "position": "commander",
                                "games": 3,
                                "avg_hit_diff": 2.15
                            }]
                        }]
                    }
                })";
            }
            if (url == "https://lfstats.com/api/query/v1/search_games") {
                const bool is_social = req["scope"]["game_kind"] &&
                    req["scope"]["game_kind"].as<std::string>() == "social";
                const int score = is_social ? 11200 : 14900;
                return "{\"data\":[{\"teams\":[{\"players\":[{"
                       "\"ipl_id\":\"#3HcR6fG\",\"position\":\"commander\","
                       "\"score\":" +
                       std::to_string(score) +
                       ",\"is_mercenary\":false}]}]}],"
                       "\"meta\":{\"truncated\":false,\"next_cursor\":null}}";
            }
            return "{}";
        });

    MainControlWindow win(
        "test_comp_role_poll_cfg.yaml",
        global_cfg,
        ui_cfg,
        store,
        client,
        stats_fetcher);

    store.UpdatePlayerDescription(1, "Sabo", "#3HcR6fG", 1, "commander");

    // 1. No tournament set -> queries social games
    win.PollCompetitionRoleStatsFetches();
    for (int i = 0; i < 100; ++i) {
        auto snap = store.GetSnapshot();
        if (snap.players.count(1) &&
            snap.players.at(1).competition_role_stats.has_value()) {
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }

    auto snap1 = store.GetSnapshot();
    ASSERT_TRUE(snap1.players.at(1).competition_role_stats.has_value());
    EXPECT_EQ(snap1.players.at(1).competition_role_stats->competition_slug, "");
    ASSERT_TRUE(
        snap1.players.at(1).competition_role_stats->avg_hit_diff.has_value());
    EXPECT_DOUBLE_EQ(
        *snap1.players.at(1).competition_role_stats->avg_hit_diff, 1.45);
    ASSERT_TRUE(
        snap1.players.at(1).competition_role_stats->highest_score.has_value());
    EXPECT_EQ(
        *snap1.players.at(1).competition_role_stats->highest_score, 11200);

    // 2. Selecting a tournament clears stale social stats and fetches
    //    tournament-scoped stats
    CompetitionInfo comp;
    comp.SetName("Cup 2026");
    comp.SetSlug("cup_2026");
    win.SetCompetitionsForTesting({comp});
    win.SelectCompetition(0);
    EXPECT_FALSE(
        store.GetSnapshot().players.at(1).competition_role_stats.has_value());

    win.PollCompetitionRoleStatsFetches();
    for (int i = 0; i < 100; ++i) {
        auto snap = store.GetSnapshot();
        if (snap.players.count(1) &&
            snap.players.at(1).competition_role_stats.has_value()) {
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }

    auto snap2 = store.GetSnapshot();
    ASSERT_TRUE(snap2.players.at(1).competition_role_stats.has_value());
    EXPECT_EQ(
        snap2.players.at(1).competition_role_stats->competition_slug,
        "cup_2026");
    ASSERT_TRUE(
        snap2.players.at(1).competition_role_stats->avg_hit_diff.has_value());
    EXPECT_DOUBLE_EQ(
        *snap2.players.at(1).competition_role_stats->avg_hit_diff, 2.15);
    ASSERT_TRUE(
        snap2.players.at(1).competition_role_stats->highest_score.has_value());
    EXPECT_EQ(
        *snap2.players.at(1).competition_role_stats->highest_score, 14900);

    // 3. Switching back to Social restores cached social stats immediately
    win.SelectCompetition(-1);
    auto snap3 = store.GetSnapshot();
    ASSERT_TRUE(snap3.players.at(1).competition_role_stats.has_value());
    EXPECT_EQ(snap3.players.at(1).competition_role_stats->competition_slug, "");
    EXPECT_EQ(
        *snap3.players.at(1).competition_role_stats->highest_score, 11200);
    EXPECT_EQ(observed_scopes, (std::vector<std::string>{"social", "cup_2026"}));
}

TEST(MainControlWindowTest, StreamControlWindowSceneSelection) {
    IMGUI_CHECKVERSION();
    ImGuiContext* ctx = ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(800.0f, 600.0f);
    unsigned char* pixels = nullptr;
    int width = 0;
    int height = 0;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);

    GlobalConfig global_cfg;
    UIConfig ui_cfg;
    SceneConfig s1;
    s1.id = 1;
    s1.name = "Scoreboard";
    SceneConfig s2;
    s2.id = 2;
    s2.name = "Intermission";
    SceneConfig s3;
    s3.id = 3;
    s3.name = "Stats";
    ui_cfg.scenes = {s1, s2, s3};

    WindowConfig w1;
    w1.id = 1;
    w1.title = "Main Window";
    w1.scene_id = 1;
    w1.eligible_scene_ids = {1, 2};
    WindowConfig w2;
    w2.id = 2;
    w2.title = "Booth Window";
    w2.scene_id = 3;
    w2.eligible_scene_ids = {3};
    ui_cfg.windows = {w1, w2};

    LiveStateStore store;
    ProtocolParser parser(store);
    TcpConsumerClient client(parser, global_cfg.host, global_cfg.port);
    MainControlWindow win(
        "test_stream_ctrl_scenes.yaml", global_cfg, ui_cfg, store, client);

    size_t callback_window = 99;
    int callback_scene = -1;
    win.SetCallbacks({
        .on_window_scene_selected = [&](size_t idx, int scene_id) {
            callback_window = idx;
            callback_scene = scene_id;
        },
    });

    EXPECT_EQ(win.GetWindowDisplayLabel(0), "Main Window");
    EXPECT_EQ(win.GetWindowDisplayLabel(1), "Booth Window");
    EXPECT_TRUE(win.ShouldShowWindowSceneDropdown(0));
    EXPECT_FALSE(win.ShouldShowWindowSceneDropdown(1));
    EXPECT_EQ(win.GetEligibleScenesForWindow(0).size(), 2u);
    EXPECT_EQ(win.GetEligibleScenesForWindow(1).size(), 1u);
    EXPECT_EQ(win.GetWindowSceneDropdownText(0), "#1: Scoreboard");
    EXPECT_EQ(win.GetWindowSceneDropdownText(1), "#3: Stats");

    // Ineligible scene selection is rejected
    EXPECT_FALSE(win.SelectWindowScene(0, 3));
    EXPECT_EQ(ui_cfg.windows[0].scene_id, 1);

    // Valid eligible scene updates config and notifies callback
    EXPECT_TRUE(win.SelectWindowScene(0, 2));
    EXPECT_EQ(ui_cfg.windows[0].scene_id, 2);
    EXPECT_EQ(callback_window, 0u);
    EXPECT_EQ(callback_scene, 2);
    EXPECT_EQ(win.GetWindowSceneDropdownText(0), "#2: Intermission");

    // Rendering ImGui with Stream Control open executes window list cleanly
    win.ClickStreamControl();
    ImGui::NewFrame();
    win.RenderImGui();
    ImGui::Render();
    EXPECT_TRUE(win.IsStreamControlDialogOpen());

    ImGui::DestroyContext(ctx);
}

TEST(MainControlWindowTest, AutomationsEditorDialogCrudAndRender) {
    IMGUI_CHECKVERSION();
    ImGuiContext* ctx = ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(800.0f, 600.0f);
    unsigned char* pixels = nullptr;
    int width = 0;
    int height = 0;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);

    GlobalConfig global_cfg;
    UIConfig ui_cfg;
    SceneConfig s1;
    s1.id = 1;
    s1.name = "Scoreboard";
    SceneConfig s2;
    s2.id = 2;
    s2.name = "Postgame";
    ui_cfg.scenes = {s1, s2};

    WindowConfig w1;
    w1.id = 5;
    w1.title = "Broadcast";
    w1.scene_id = 1;
    ui_cfg.windows.push_back(w1);

    LiveStateStore store;
    ProtocolParser parser(store);
    TcpConsumerClient client(parser, global_cfg.host, global_cfg.port);
    MainControlWindow win(
        "test_automations_ctrl.yaml", global_cfg, ui_cfg, store, client);

    int callback_count = 0;
    win.SetCallbacks({
        .on_automations_changed = [&](const std::vector<AutomationConfig>&) {
            ++callback_count;
        },
    });

    EXPECT_FALSE(win.IsAutomationsDialogOpen());
    win.ClickAutomations();
    EXPECT_TRUE(win.IsAutomationsDialogOpen());

    // Add default automation (uses first window & scene by default)
    const int id1 = win.AddAutomation();
    EXPECT_GT(id1, 0);
    ASSERT_EQ(win.GetAutomations().size(), 1u);
    EXPECT_EQ(win.GetAutomations()[0].trigger, AutomationTrigger::GameStart);
    EXPECT_FLOAT_EQ(win.GetAutomations()[0].delay_seconds, 0.0f);
    EXPECT_EQ(win.GetAutomations()[0].action, AutomationActionType::SetScene);
    EXPECT_EQ(win.GetAutomations()[0].window_id, 5);
    EXPECT_EQ(win.GetAutomations()[0].scene_id, 1);

    // Add second automation with EndOfGame + delay
    const int id2 = win.AddAutomation(
        AutomationTrigger::EndOfGame,
        8.5f,
        AutomationActionType::SetScene,
        5,
        2);
    EXPECT_GT(id2, id1);
    ASSERT_EQ(win.GetAutomations().size(), 2u);
    EXPECT_EQ(win.GetAutomations()[1].trigger, AutomationTrigger::EndOfGame);
    EXPECT_FLOAT_EQ(win.GetAutomations()[1].delay_seconds, 8.5f);
    EXPECT_EQ(win.GetAutomations()[1].scene_id, 2);

    // Update first automation delay
    AutomationConfig edited = win.GetAutomations()[0];
    edited.delay_seconds = 3.0f;
    EXPECT_TRUE(win.UpdateAutomation(edited));
    EXPECT_FLOAT_EQ(win.GetAutomations()[0].delay_seconds, 3.0f);

    // Render ImGui with Automations dialog open
    ImGui::NewFrame();
    win.RenderImGui();
    ImGui::Render();
    EXPECT_TRUE(win.IsAutomationsDialogOpen());

    // Remove first automation and close dialog
    EXPECT_TRUE(win.RemoveAutomation(id1));
    EXPECT_FALSE(win.RemoveAutomation(id1));
    ASSERT_EQ(win.GetAutomations().size(), 1u);
    EXPECT_EQ(win.GetAutomations()[0].id, id2);
    EXPECT_EQ(callback_count, 4);

    win.CloseAutomationsDialog();
    EXPECT_FALSE(win.IsAutomationsDialogOpen());

    ImGui::DestroyContext(ctx);
}

TEST(MainControlWindowTest, StreamControlSoundMixFadesVolumesOverOneSecond) {
    IMGUI_CHECKVERSION();
    ImGuiContext* ctx = ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(800.0f, 600.0f);
    unsigned char* pixels = nullptr;
    int width = 0;
    int height = 0;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);

    GlobalConfig global_cfg;
    global_cfg.feeds = {
        FeedConfig{"Cam 1", "rtsp://10.0.0.1/cam1", 0, -1, 1.0f},
        FeedConfig{"Mic 1", "rtsp://10.0.0.2/mic1", 0, -1, 0.0f},
    };
    SoundMixConfig mix;
    mix.name = "Commentary";
    mix.feed_volumes = {{"Cam 1", 0.20f}, {"Mic 1", 0.80f}};
    global_cfg.sound_mixes.push_back(mix);

    UIConfig ui_cfg;
    LiveStateStore store;
    ProtocolParser parser(store);
    TcpConsumerClient client(parser, global_cfg.host, global_cfg.port);
    AudioMixer mixer(AudioFormat{1000, 1});
    mixer.SetStreamVolume("Cam 1", 1.0f);
    mixer.SetStreamVolume("Mic 1", 0.0f);

    MainControlWindow win(
        "test_sound_mix_ctrl.yaml", global_cfg, ui_cfg, store, client);
    win.SetAudioMixer(&mixer);

    std::string applied_mix_name;
    win.SetCallbacks({
        .on_sound_mix_selected = [&](const SoundMixConfig& selected) {
            applied_mix_name = selected.name;
        },
    });

    EXPECT_EQ(win.GetSoundMixDropdownText(), "(None)");
    EXPECT_FALSE(win.SelectSoundMix(5));
    EXPECT_TRUE(win.SelectSoundMix(0));
    EXPECT_EQ(win.GetSoundMixDropdownText(), "Commentary");
    EXPECT_EQ(applied_mix_name, "Commentary");

    // Immediately after selection, mixer is starting the 1s linear fade.
    EXPECT_FLOAT_EQ(mixer.GetStreamVolume("Cam 1"), 1.0f);
    EXPECT_FLOAT_EQ(mixer.GetStreamVolume("Mic 1"), 0.0f);

    // At 0.5 seconds, volumes are halfway to target.
    mixer.AdvanceFades(0.5f);
    EXPECT_NEAR(mixer.GetStreamVolume("Cam 1"), 0.60f, 1e-3f);
    EXPECT_NEAR(mixer.GetStreamVolume("Mic 1"), 0.40f, 1e-3f);

    // At 1.0 second total, volumes reach target.
    mixer.AdvanceFades(0.5f);
    EXPECT_FLOAT_EQ(mixer.GetStreamVolume("Cam 1"), 0.20f);
    EXPECT_FLOAT_EQ(mixer.GetStreamVolume("Mic 1"), 0.80f);

    // Rendering Stream Control with Sound Mix dropdown works cleanly.
    win.ClickStreamControl();
    ImGui::NewFrame();
    win.RenderImGui();
    ImGui::Render();
    EXPECT_TRUE(win.IsStreamControlDialogOpen());

    ImGui::DestroyContext(ctx);
}

TEST(MainControlWindowTest, ColorCorrectionProfilesAndCubePersistence) {
    const std::filesystem::path test_dir = "test_cc_profiles_temp";
    std::filesystem::remove_all(test_dir);
    std::filesystem::create_directories(test_dir);
    const std::string cfg_path = (test_dir / "global_config.yaml").string();

    GlobalConfig global_cfg;
    UIConfig ui_cfg;
    LiveStateStore store;
    ProtocolParser parser(store);
    TcpConsumerClient client(parser, global_cfg.host, global_cfg.port);

    MainControlWindow win(cfg_path, global_cfg, ui_cfg, store, client);
    win.ClickColorCorrection();
    EXPECT_TRUE(win.IsColorCorrectionDialogOpen());
    EXPECT_EQ(win.GetSelectedColorProfileId(), -1);

    const int id1 = win.AddColorProfile("Arena Bright");
    EXPECT_EQ(id1, 1);
    EXPECT_EQ(win.GetSelectedColorProfileId(), 1);
    ASSERT_NE(win.GetSelectedColorProfile(), nullptr);
    EXPECT_EQ(win.GetSelectedColorProfile()->name, "Arena Bright");
    EXPECT_TRUE(std::filesystem::exists(test_dir / "colorprofiles" / "lut_1.cube"));

    const int id2 = win.AddColorProfile();
    EXPECT_EQ(id2, 2);
    EXPECT_EQ(win.GetSelectedColorProfileId(), 2);
    EXPECT_TRUE(win.SetSelectedColorProfileName("UV Boost"));
    EXPECT_EQ(win.GetSelectedColorProfile()->name, "UV Boost");

    // Load a custom .cube into profile 2 and verify it is stored in lut_2.cube
    const std::string custom_cube = (test_dir / "custom_in.cube").string();
    {
        std::ofstream fout(custom_cube);
        fout << "TITLE \"Custom\"\n"
             << "LUT_3D_SIZE 2\n"
             << "0.2 0.1 0.0\n"
             << "1.0 0.1 0.0\n"
             << "0.2 1.0 0.0\n"
             << "1.0 1.0 0.0\n"
             << "0.2 0.1 0.9\n"
             << "1.0 0.1 0.9\n"
             << "0.2 1.0 0.9\n"
             << "1.0 1.0 0.9\n";
    }
    std::string err;
    ASSERT_TRUE(win.LoadSelectedColorProfileCube(custom_cube, &err)) << err;
    EXPECT_EQ(win.GetActiveColorLut().GetSize(), 2);

    const std::string exported_cube = (test_dir / "exported.cube").string();
    ASSERT_TRUE(win.SaveSelectedColorProfileCube(exported_cube, &err)) << err;
    EXPECT_TRUE(std::filesystem::exists(exported_cube));

    // Verify GlobalConfig persisted color_profiles
    GlobalConfig reloaded;
    ASSERT_TRUE(ConfigSerializer::LoadGlobalConfig(cfg_path, reloaded));
    ASSERT_EQ(reloaded.color_profiles.size(), 2u);
    EXPECT_EQ(reloaded.color_profiles[0].id, 1);
    EXPECT_EQ(reloaded.color_profiles[0].name, "Arena Bright");
    EXPECT_EQ(reloaded.color_profiles[1].id, 2);
    EXPECT_EQ(reloaded.color_profiles[1].name, "UV Boost");

    // Delete profile 2 and verify lut_2.cube is removed and selection falls back to 1
    EXPECT_TRUE(win.DeleteSelectedColorProfile());
    EXPECT_FALSE(std::filesystem::exists(test_dir / "colorprofiles" / "lut_2.cube"));
    EXPECT_EQ(win.GetSelectedColorProfileId(), 1);
    EXPECT_EQ(win.GetActiveColorLut().GetSize(), 17);

    win.CloseColorCorrectionDialog();
    EXPECT_FALSE(win.IsColorCorrectionDialogOpen());
    std::filesystem::remove_all(test_dir);
}

TEST(MainControlWindowTest, StreamControlListsAndAssignsWindowSceneFeedElements) {
    GlobalConfig global_cfg;
    FeedConfig cam1;
    cam1.name = "Arena Cam 1";
    cam1.url = "rtsp://127.0.0.1:8554/cam1";
    FeedConfig cam2;
    cam2.name = "Arena Cam 2";
    cam2.url = "rtsp://127.0.0.1:8554/cam2";
    global_cfg.feeds = {cam1, cam2};

    UIConfig ui_cfg;
    SceneConfig scene1;
    scene1.id = 1;
    scene1.name = "Main Scene";

    ElementConfig top_feed;
    top_feed.type = "feed";
    top_feed.name = "Primary Feed";
    top_feed.feed_name = "Arena Cam 1";
    scene1.elements.push_back(top_feed);

    ElementConfig group;
    group.type = "group";
    ElementConfig nested_feed;
    nested_feed.type = "feed";
    nested_feed.feed_container_name = "PiP Container";
    group.elements.push_back(nested_feed);
    scene1.elements.push_back(group);

    ElementConfig text_el;
    text_el.type = "user_text";
    text_el.text = "Not a feed";
    scene1.elements.push_back(text_el);

    SceneConfig scene2;
    scene2.id = 2;
    scene2.name = "Alt Scene";
    ElementConfig alt_feed;
    alt_feed.type = "feed";
    scene2.elements.push_back(alt_feed);

    ui_cfg.scenes = {scene1, scene2};

    WindowConfig wcfg;
    wcfg.id = 1;
    wcfg.title = "Main Window";
    wcfg.scene_id = 1;
    wcfg.eligible_scene_ids = {1, 2};
    ui_cfg.windows.push_back(wcfg);

    LiveStateStore store;
    ProtocolParser parser(store);
    TcpConsumerClient client(parser, global_cfg.host, global_cfg.port);
    MainControlWindow win("test_ctrl_cfg.yaml", global_cfg, ui_cfg, store, client);

    int ui_changed_count = 0;
    win.SetCallbacks({
        .on_ui_config_changed = [&](const UIConfig&) { ++ui_changed_count; }
    });

    const auto feeds_s1 = win.GetWindowSceneFeedElements(0);
    ASSERT_EQ(feeds_s1.size(), 2u);
    EXPECT_EQ(feeds_s1[0].flat_index, 0);
    EXPECT_EQ(feeds_s1[0].label, "Primary Feed");
    EXPECT_EQ(feeds_s1[0].feed_name, "Arena Cam 1");
    EXPECT_EQ(feeds_s1[1].flat_index, 2);
    EXPECT_EQ(feeds_s1[1].label, "PiP Container");
    EXPECT_EQ(feeds_s1[1].feed_name, "");

    ASSERT_TRUE(win.SelectWindowFeedElementSource(0, 2, "Arena Cam 2"));
    EXPECT_EQ(ui_changed_count, 1);
    EXPECT_EQ(ui_cfg.scenes[0].elements[1].elements[0].feed_name, "Arena Cam 2");

    // Selecting non-feed index fails cleanly
    EXPECT_FALSE(win.SelectWindowFeedElementSource(0, 1, "Arena Cam 1"));

    // Switching to scene 2 updates the listed feed elements
    ASSERT_TRUE(win.SelectWindowScene(0, 2));
    const auto feeds_s2 = win.GetWindowSceneFeedElements(0);
    ASSERT_EQ(feeds_s2.size(), 1u);
    EXPECT_EQ(feeds_s2[0].label, "Feed #1");
    ASSERT_TRUE(win.SelectWindowFeedElementSource(0, 0, "Arena Cam 1"));
    EXPECT_EQ(ui_changed_count, 2);
    EXPECT_EQ(ui_cfg.scenes[1].elements[0].feed_name, "Arena Cam 1");
}

TEST(MainControlWindowTest, RestoresAndAppliesSavedSoundMixByName) {
    GlobalConfig global_cfg;
    FeedConfig cam1;
    cam1.name = "Cam 1";
    cam1.volume = 1.0f;
    global_cfg.feeds = {cam1};

    SoundMixConfig mix;
    mix.name = "Quiet Mix";
    mix.feed_volumes["Cam 1"] = 0.25f;
    global_cfg.sound_mixes = {mix};

    UIConfig ui_cfg;
    LiveStateStore store;
    ProtocolParser parser(store);
    TcpConsumerClient client(parser, global_cfg.host, global_cfg.port);
    AudioMixer mixer;
    mixer.EnsureStream("Cam 1");

    MainControlWindow win("test_ctrl_cfg.yaml", global_cfg, ui_cfg, store, client);
    win.SetAudioMixer(&mixer);

    std::string persisted_mix;
    win.SetCallbacks({
        .on_sound_mix_selected = [&](const SoundMixConfig& selected) {
            persisted_mix = selected.name;
        }
    });

    EXPECT_TRUE(win.SelectSoundMixByName("Quiet Mix"));
    EXPECT_EQ(win.GetSelectedSoundMixName(), "Quiet Mix");
    EXPECT_EQ(win.GetSoundMixDropdownText(), "Quiet Mix");
    EXPECT_EQ(persisted_mix, "Quiet Mix");
    EXPECT_FLOAT_EQ(global_cfg.feeds[0].volume, 0.25f);
    EXPECT_FALSE(win.SelectSoundMixByName("Missing Mix"));
}

TEST(MainControlWindowTest, StreamControlReplaySettingsAndFormatting) {
    GlobalConfig global_cfg;
    UIConfig ui_cfg;
    LiveStateStore store;
    ProtocolParser parser(store);
    TcpConsumerClient client(parser, global_cfg.host, global_cfg.port);
    const std::string cfg_path = "test_replay_ctrl_cfg.yaml";
    std::filesystem::remove(cfg_path);

    MainControlWindow win(cfg_path, global_cfg, ui_cfg, store, client);
    EXPECT_FALSE(win.IsReplayEnabled());
    EXPECT_EQ(
        win.GetReplayBufferSeconds(),
        GlobalConfig::kDefaultReplayBufferSeconds);

    EXPECT_EQ(MainControlWindow::FormatReplayBufferDuration(5), "0m 05s");
    EXPECT_EQ(MainControlWindow::FormatReplayBufferDuration(125), "2m 05s");
    EXPECT_EQ(MainControlWindow::FormatReplayBufferDuration(900), "15m 00s");
    EXPECT_EQ(MainControlWindow::FormatReplayBufferDuration(1200), "15m 00s");

    bool cb_enabled = false;
    int cb_seconds = 0;
    int cb_count = 0;
    win.SetCallbacks({
        .on_replay_settings_changed = [&](bool enabled, int buffer_seconds) {
            cb_enabled = enabled;
            cb_seconds = buffer_seconds;
            ++cb_count;
        }
    });

    win.SetReplayEnabled(true);
    EXPECT_TRUE(win.IsReplayEnabled());
    EXPECT_TRUE(global_cfg.replay_enabled);
    EXPECT_TRUE(cb_enabled);
    EXPECT_EQ(cb_count, 1);

    win.SetReplayBufferSeconds(425);
    EXPECT_EQ(win.GetReplayBufferSeconds(), 425);
    EXPECT_EQ(global_cfg.replay_buffer_seconds, 425);
    EXPECT_EQ(cb_seconds, 425);
    EXPECT_EQ(cb_count, 2);

    // Clamping upper bound to 15 minutes (900 seconds)
    win.SetReplayBufferSeconds(2000);
    EXPECT_EQ(win.GetReplayBufferSeconds(), 900);

    std::filesystem::remove(cfg_path);
}

TEST(MainControlWindowTest, StreamControlSpoutSectionListsEligibleWindows) {
    IMGUI_CHECKVERSION();
    ImGuiContext* ctx = ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(800.0f, 600.0f);
    unsigned char* pixels = nullptr;
    int width = 0;
    int height = 0;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);

    GlobalConfig global_cfg;
    UIConfig ui_cfg;
    WindowConfig w0;
    w0.id = 1;
    w0.title = "Main Window";
    w0.spout_support = SpoutSupport::kNone;

    WindowConfig w1;
    w1.id = 2;
    w1.title = "HUD Overlay";
    w1.spout_support = SpoutSupport::kTransparent;
    w1.spout_source_name = "";

    WindowConfig w2;
    w2.id = 3;
    w2.title = "Scoreboard";
    w2.spout_support = SpoutSupport::kOpaque;
    w2.spout_source_name = "CustomScoreboard";

    ui_cfg.windows = {w0, w1, w2};

    LiveStateStore store;
    ProtocolParser parser(store);
    TcpConsumerClient client(parser, global_cfg.host, global_cfg.port);
    MainControlWindow win(
        "test_spout_ctrl.yaml", global_cfg, ui_cfg, store, client);

    int callback_count = 0;
    win.SetCallbacks({
        .on_ui_config_changed = [&](const UIConfig&) { ++callback_count; }
    });

    const auto eligible = win.GetSpoutEligibleWindowIndices();
    EXPECT_EQ(eligible, (std::vector<size_t>{1, 2}));

    // Cannot enable Spout on a window with spout_support == kNone
    EXPECT_FALSE(win.SetWindowSpoutEnabled(0, true));
    EXPECT_FALSE(ui_cfg.windows[0].spout_enabled);
    EXPECT_EQ(callback_count, 0);

    // Enable Spout on eligible windows
    EXPECT_TRUE(win.SetWindowSpoutEnabled(1, true));
    EXPECT_TRUE(ui_cfg.windows[1].spout_enabled);
    EXPECT_EQ(callback_count, 1);

    EXPECT_TRUE(win.SetWindowSpoutEnabled(2, true));
    EXPECT_TRUE(ui_cfg.windows[2].spout_enabled);
    EXPECT_EQ(callback_count, 2);

    // Render Stream Control with Spout section
    win.ClickStreamControl();
    ImGui::NewFrame();
    win.RenderImGui();
    ImGui::Render();
    EXPECT_TRUE(win.IsStreamControlDialogOpen());

    ImGui::DestroyContext(ctx);
}

TEST(MainControlWindowTest, StreamControlVsyncAndTargetFps) {
    IMGUI_CHECKVERSION();
    ImGuiContext* ctx = ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(800.0f, 600.0f);
    unsigned char* pixels = nullptr;
    int width = 0;
    int height = 0;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);

    GlobalConfig global_cfg;
    UIConfig ui_cfg;
    LiveStateStore store;
    ProtocolParser parser(store);
    TcpConsumerClient client(parser, global_cfg.host, global_cfg.port);
    const std::string cfg_path = "test_vsync_ctrl_cfg.yaml";
    std::filesystem::remove(cfg_path);

    MainControlWindow win(cfg_path, global_cfg, ui_cfg, store, client);
    EXPECT_TRUE(win.IsVsyncEnabled());
    EXPECT_EQ(win.GetTargetFps(), GlobalConfig::kDefaultTargetFps);

    bool cb_vsync = true;
    int cb_fps = 0;
    int cb_count = 0;
    win.SetCallbacks({
        .on_render_settings_changed = [&](bool vsync_enabled, int target_fps) {
            cb_vsync = vsync_enabled;
            cb_fps = target_fps;
            ++cb_count;
        }
    });

    win.SetVsyncEnabled(false);
    EXPECT_FALSE(win.IsVsyncEnabled());
    EXPECT_FALSE(global_cfg.vsync_enabled);
    EXPECT_FALSE(cb_vsync);
    EXPECT_EQ(cb_fps, 60);
    EXPECT_EQ(cb_count, 1);

    win.SetTargetFps(120);
    EXPECT_EQ(win.GetTargetFps(), 120);
    EXPECT_EQ(global_cfg.target_fps, 120);
    EXPECT_EQ(cb_fps, 120);
    EXPECT_EQ(cb_count, 2);

    // Clamping bounds
    win.SetTargetFps(0);
    EXPECT_EQ(win.GetTargetFps(), GlobalConfig::kMinTargetFps);
    win.SetTargetFps(999);
    EXPECT_EQ(win.GetTargetFps(), GlobalConfig::kMaxTargetFps);

    win.ClickStreamControl();
    ImGui::NewFrame();
    win.RenderImGui();
    ImGui::Render();
    EXPECT_TRUE(win.IsStreamControlDialogOpen());

    std::filesystem::remove(cfg_path);
    ImGui::DestroyContext(ctx);
}
