#include <gtest/gtest.h>
#include "live_renderer/config/global_config.hpp"
#include "live_renderer/network/protocol_parser.hpp"
#include "live_renderer/network/tcp_consumer_client.hpp"
#include "live_renderer/state/live_state_store.hpp"
#include "live_renderer/state/mock_game_state.hpp"
#include "live_renderer/windows/main_control_window.hpp"
#include "live_renderer/windows/visualization_window.hpp"

using namespace live_renderer;

TEST(VisualizationWindowTest, CoordinateTransformation) {
    WindowConfig wcfg;
    wcfg.id = 1;
    wcfg.title = "Test Window";
    // 16:9 window: 1920x1080 -> unit_w = 1080 * 16 / 9 = 1920
    wcfg.rect = {0, 0, 1920, 1080};

    UIConfig ui;
    VisualizationWindow win(wcfg, ui);

    std::array<float, 4> rel_rect{0.25f, 0.50f, 0.50f, 0.25f};
    auto px_rect = win.RelativeToPixelRect(rel_rect);

    EXPECT_FLOAT_EQ(px_rect[0], 480.0f);
    EXPECT_FLOAT_EQ(px_rect[1], 540.0f);
    EXPECT_FLOAT_EQ(px_rect[2], 960.0f);
    EXPECT_FLOAT_EQ(px_rect[3], 270.0f);

    // Non-16:9 window: 1000x900 -> height 900, so unit_w = 900 * 16 / 9 = 1600
    WindowConfig wcfg2;
    wcfg2.rect = {0, 0, 1000, 900};
    VisualizationWindow win2(wcfg2, ui);
    auto px_rect2 = win2.RelativeToPixelRect({1.0f, 1.0f, 0.5f, 0.5f});
    EXPECT_FLOAT_EQ(px_rect2[0], 1600.0f);
    EXPECT_FLOAT_EQ(px_rect2[1], 900.0f);
    EXPECT_FLOAT_EQ(px_rect2[2], 800.0f);
    EXPECT_FLOAT_EQ(px_rect2[3], 450.0f);
}

TEST(VisualizationWindowTest, GeneratesTextAndTimerCommands) {
    WindowConfig wcfg;
    SceneConfig wcfg_scene;
    wcfg_scene.id = 1;
    wcfg.id = 1;
    wcfg.rect = {0, 0, 1280, 800};

    ElementConfig text_el;
    text_el.type = "user_text";
    text_el.text = "Arena: {center} - Game: {game_type}";
    text_el.rect = {0.1f, 0.05f, 0.8f, 0.1f};
    text_el.font_size = 20.0f;
    wcfg_scene.elements.push_back(text_el);

    ElementConfig timer_el;
    timer_el.type = "game_timer";
    timer_el.rect = {0.4f, 0.0f, 0.2f, 0.08f};
    timer_el.font_size = 32.0f;
    wcfg_scene.elements.push_back(timer_el);

    UIConfig ui;
    VisualizationWindow win(wcfg, ui);
    win.SetScene(wcfg_scene);

    auto state = MockGameState::CreateMockSM5State();
    auto batch = win.GenerateBatch(state, 100000);

    ASSERT_EQ(batch.commands.size(), 2u);
    EXPECT_EQ(batch.commands[0].type, RenderCommand::Type::Text);
    EXPECT_EQ(batch.commands[0].text, "Arena: Loveland - Game: SM5");
    EXPECT_FLOAT_EQ(batch.commands[0].font_size_px, 20.0f); // 20 at 800px height is 20px

    EXPECT_EQ(batch.commands[1].type, RenderCommand::Type::Text);
    EXPECT_FALSE(batch.commands[1].text.empty());
    EXPECT_FLOAT_EQ(batch.commands[1].font_size_px, 32.0f);
}

TEST(VisualizationWindowTest, GeneratesScorecardWithTemplateRows) {
    UIConfig ui;

    TemplateConfig header_tmpl;
    header_tmpl.id = 1;
    header_tmpl.type = "scorecard_header_row";
    ElementConfig h_text;
    h_text.type = "user_text";
    h_text.text = "ROSTER";
    h_text.rect = {0.0f, 0.0f, 1.0f, 1.0f};
    header_tmpl.elements.push_back(h_text);
    ui.templates.push_back(header_tmpl);

    TemplateConfig row_tmpl;
    row_tmpl.id = 2;
    row_tmpl.type = "scorecard_row";

    ElementConfig p_name;
    p_name.type = "player_name";
    p_name.rect = {0.0f, 0.0f, 0.5f, 1.0f};
    row_tmpl.elements.push_back(p_name);

    ElementConfig p_score;
    p_score.type = "player_score";
    p_score.rect = {0.5f, 0.0f, 0.5f, 1.0f};
    row_tmpl.elements.push_back(p_score);
    ui.templates.push_back(row_tmpl);

    WindowConfig wcfg;
    SceneConfig wcfg_scene;
    wcfg_scene.id = 1;
    wcfg.id = 1;
    wcfg.rect = {0, 0, 1000, 1000};

    ElementConfig sc_el;
    sc_el.type = "team_scorecard";
    sc_el.team_index = 0; // Fire team (0-indexed)
    sc_el.header_template_id = 1;
    sc_el.row_template_id = 2;
    sc_el.add_totals = true;
    sc_el.rect = {0.05f, 0.10f, 0.90f, 0.80f};
    wcfg_scene.elements.push_back(sc_el);

    VisualizationWindow win(wcfg, ui);
    win.SetScene(wcfg_scene);
    auto state = MockGameState::CreateMockSM5State();
    auto batch = win.GenerateBatch(state);

    // 1 header element + 5 players * 2 elements + 1 totals row
    // (score only, no "TOTALS" for name) = 12 commands
    ASSERT_EQ(batch.commands.size(), 12u);
    EXPECT_EQ(batch.commands[0].text, "ROSTER");

    // First player name
    EXPECT_EQ(batch.commands[1].text, "AlphaCommander");
    EXPECT_EQ(batch.commands[2].text, "8200");

    // Last player is dummy totals row with score only, no TOTALS text
    EXPECT_EQ(batch.commands[11].text, "24500");
}

TEST(VisualizationWindowTest, HighlightElementAppendsHighlightCommands) {
    WindowConfig wcfg;
    SceneConfig wcfg_scene;
    wcfg_scene.id = 1;
    wcfg.id = 1;
    wcfg.rect = {0, 0, 1000, 1000};

    ElementConfig text_el;
    text_el.type = "user_text";
    text_el.text = "Hello World";
    text_el.rect = {0.1f, 0.2f, 0.3f, 0.4f};
    wcfg_scene.elements.push_back(text_el);

    UIConfig ui;
    VisualizationWindow win(wcfg, ui);
    win.SetScene(wcfg_scene);
    auto state = MockGameState::CreateMockSM5State();

    // No highlight
    auto normal_batch = win.GenerateBatch(state, 0, -1);
    ASSERT_EQ(normal_batch.commands.size(), 1u);

    // Highlight element index 0 (4 borders + 1 corner handle = 5 extra
    // SolidQuad commands; no fill rectangle).
    auto highlight_batch = win.GenerateBatch(state, 0, 0);
    ASSERT_EQ(highlight_batch.commands.size(), 6u);
    EXPECT_EQ(highlight_batch.commands[0].type, RenderCommand::Type::Text);

    // Verify all 5 extra commands are solid quads with orange border color
    for (size_t i = 1; i <= 5; ++i) {
        EXPECT_EQ(
            highlight_batch.commands[i].type, RenderCommand::Type::SolidQuad);
        EXPECT_FLOAT_EQ(highlight_batch.commands[i].color_rgba[0], 1.0f);
        EXPECT_FLOAT_EQ(highlight_batch.commands[i].color_rgba[1], 0.55f);
        EXPECT_FLOAT_EQ(highlight_batch.commands[i].color_rgba[2], 0.0f);
        EXPECT_FLOAT_EQ(highlight_batch.commands[i].color_rgba[3], 1.0f);
    }

    // Verify none of the commands fill the element's interior rect
    const float unit_w = 1000.0f * 16.0f / 9.0f;
    for (size_t i = 1; i <= 5; ++i) {
        bool matches_full_rect =
            (highlight_batch.commands[i].pixel_rect[0] == 0.1f * unit_w &&
             highlight_batch.commands[i].pixel_rect[1] == 200.0f &&
             highlight_batch.commands[i].pixel_rect[2] == 0.3f * unit_w &&
             highlight_batch.commands[i].pixel_rect[3] == 400.0f);
        EXPECT_FALSE(matches_full_rect);
    }
}

TEST(VisualizationWindowTest, RespectsZPositionOrdering) {
    WindowConfig wcfg;
    SceneConfig wcfg_scene;
    wcfg_scene.id = 1;
    wcfg.id = 1;
    wcfg.rect = {0, 0, 1000, 1000};

    // First defined element has higher Z (should render second / on top)
    ElementConfig el_top;
    el_top.type = "user_text";
    el_top.text = "Top Text";
    el_top.z_position = 10;
    wcfg_scene.elements.push_back(el_top);

    // Second defined element has lower Z (should render first / underneath)
    ElementConfig el_bottom;
    el_bottom.type = "user_text";
    el_bottom.text = "Bottom Text";
    el_bottom.z_position = -1;
    wcfg_scene.elements.push_back(el_bottom);

    UIConfig ui;
    VisualizationWindow win(wcfg, ui);
    win.SetScene(wcfg_scene);
    auto state = MockGameState::CreateMockSM5State();

    auto batch = win.GenerateBatch(state, 0, -1);
    ASSERT_EQ(batch.commands.size(), 2u);
    EXPECT_EQ(batch.commands[0].text, "Bottom Text");
    EXPECT_EQ(batch.commands[1].text, "Top Text");
}

TEST(VisualizationWindowTest, EventScrollerPropertiesAndTilt) {
    WindowConfig wcfg;
    SceneConfig wcfg_scene;
    wcfg_scene.id = 1;
    wcfg.id = 1;
    wcfg.rect = {0, 0, 1000, 800};

    ElementConfig scroller;
    scroller.type = "event_scroller";
    scroller.rect = {0.1f, 0.2f, 0.8f, 0.6f};
    scroller.font = "roboto";
    scroller.font_size = 24.0f;
    scroller.alignment = "center";
    scroller.tilt = 15.0f;
    wcfg_scene.elements.push_back(scroller);

    UIConfig ui;
    VisualizationWindow win(wcfg, ui);
    win.SetScene(wcfg_scene);

    GameStateSnapshot state;
    state.in_session = false;
    state.event_scroller = {
        {1000, "Alpha zapped Beta"},
        {2000, "Beta destroyed Base"}
    };

    auto batch = win.GenerateBatch(state, 0, -1);
    ASSERT_EQ(batch.commands.size(), 2u);

    for (const auto& cmd : batch.commands) {
        EXPECT_EQ(cmd.type, RenderCommand::Type::Text);
        EXPECT_EQ(cmd.font, "roboto");
        EXPECT_FLOAT_EQ(cmd.font_size_px, 24.0f);
        EXPECT_EQ(cmd.alignment, "center");
        EXPECT_FLOAT_EQ(cmd.tilt_deg, 15.0f);
        EXPECT_TRUE(cmd.clip_to_container);
        const float unit_w = 800.0f * 16.0f / 9.0f;
        EXPECT_FLOAT_EQ(cmd.container_rect[0], 0.1f * unit_w);
        EXPECT_FLOAT_EQ(cmd.container_rect[1], 160.0f);
        EXPECT_FLOAT_EQ(cmd.container_rect[2], 0.8f * unit_w);
        EXPECT_FLOAT_EQ(cmd.container_rect[3], 480.0f);
    }
}

TEST(VisualizationWindowTest, EventScrollerScrollsSmoothlyByDefault) {
    WindowConfig wcfg;
    SceneConfig wcfg_scene;
    wcfg_scene.id = 1;
    wcfg.id = 1;
    wcfg.rect = {0, 0, 1000, 800};

    ElementConfig scroller;
    scroller.type = "event_scroller";
    scroller.rect = {0.1f, 0.2f, 0.8f, 0.6f};
    scroller.font_size = 20.0f;
    // Default ElementConfig::change_animation is "none", yet event_scroller
    // must still scroll smoothly when new events arrive.
    wcfg_scene.elements.push_back(scroller);

    UIConfig ui;
    VisualizationWindow win(wcfg, ui);
    win.SetScene(wcfg_scene);

    GameStateSnapshot state;
    state.in_session = true;
    state.event_scroller = {{1000, "Event 1"}};

    auto batch1 = win.GenerateBatch(state, 1000, -1);
    ASSERT_EQ(batch1.commands.size(), 1u);
    const float y_initial = batch1.commands[0].pixel_rect[1];

    // Add a new event at t=2000ms: Event 1 should still be at y_initial at t=2000
    state.event_scroller.push_back({2000, "Event 2"});
    auto batch2 = win.GenerateBatch(state, 2000, -1);
    ASSERT_GE(batch2.commands.size(), 1u);
    EXPECT_FLOAT_EQ(batch2.commands[0].pixel_rect[1], y_initial);

    // Mid-animation at t=2250ms: Event 1 has scrolled partway up
    auto batch_mid = win.GenerateBatch(state, 2250, -1);
    ASSERT_EQ(batch_mid.commands.size(), 2u);
    EXPECT_LT(batch_mid.commands[0].pixel_rect[1], y_initial);
    EXPECT_GT(batch_mid.commands[1].pixel_rect[1], y_initial);

    // At t=2500ms: animation complete, Event 2 now sits at y_initial
    auto batch_end = win.GenerateBatch(state, 2500, -1);
    ASSERT_EQ(batch_end.commands.size(), 2u);
    EXPECT_FLOAT_EQ(batch_end.commands[1].pixel_rect[1], y_initial);
}

TEST(VisualizationWindowTest, RendersTemplateElementsAndPlayerRoleDirectly) {
    WindowConfig wcfg;
    SceneConfig wcfg_scene;
    wcfg_scene.id = 1;
    wcfg.id = 99;
    wcfg.title = "Template Window";
    wcfg.rect = {0, 0, 800, 200};

    ElementConfig role_el;
    role_el.type = "player_role";
    role_el.rect = {0.05f, 0.1f, 0.2f, 0.8f};
    wcfg_scene.elements.push_back(role_el);

    ElementConfig name_el;
    name_el.type = "player_name";
    name_el.rect = {0.3f, 0.1f, 0.6f, 0.8f};
    wcfg_scene.elements.push_back(name_el);

    UIConfig ui;
    VisualizationWindow win(wcfg, ui);
    win.SetScene(wcfg_scene);

    auto state = MockGameState::CreateMockSM5State();
    auto batch = win.GenerateBatch(state, 0, -1);

    ASSERT_GE(batch.commands.size(), 2u);
    EXPECT_EQ(batch.commands[0].type, RenderCommand::Type::TexturedQuad);
    EXPECT_EQ(batch.commands[0].texture_asset, "assets/sm5/commander.png");

    EXPECT_EQ(batch.commands[1].type, RenderCommand::Type::Text);
    EXPECT_EQ(batch.commands[1].text, "AlphaCommander");
}

TEST(VisualizationWindowTest, AnimatesListOrderChanges) {
    WindowConfig wcfg;
    SceneConfig wcfg_scene;
    wcfg_scene.id = 1;
    wcfg.id = 5;
    wcfg.title = "Scorecard Animation";
    wcfg.rect = {0, 0, 800, 600};

    ElementConfig sc;
    sc.type = "team_scorecard";
    sc.team_index = 0;
    sc.rect = {0.1f, 0.1f, 0.8f, 0.8f};
    sc.change_animation = "linear";
    sc.animation_duration = 1.0f;
    wcfg_scene.elements.push_back(sc);

    UIConfig ui;
    VisualizationWindow win(wcfg, ui);
    win.SetScene(wcfg_scene);

    // Initial state: team 1 players rankings: 11, 12, 13, 14, 15
    auto state1 = MockGameState::CreateMockSM5State();
    auto batch1 = win.GenerateBatch(state1, 0, -1);

    float y11_initial = -1.0f;
    float y12_initial = -1.0f;
    for (const auto& cmd : batch1.commands) {
        if (cmd.text == "AlphaCommander") y11_initial = cmd.pixel_rect[1];
        if (cmd.text == "FireHeavy") y12_initial = cmd.pixel_rect[1];
    }
    ASSERT_GT(y11_initial, 0.0f);
    ASSERT_GT(y12_initial, y11_initial);

    // Swap rankings: player 12 is first, player 11 is second at t = 1000
    auto state2 = state1;
    state2.player_rankings_by_team[1] = {12, 11, 13, 14, 15};
    win.GenerateBatch(state2, 1000, -1);

    // Halfway through animation (t = 1500, elapsed = 500ms out of 1000ms)
    auto batch2 = win.GenerateBatch(state2, 1500, -1);
    float y11_mid = -1.0f;
    float y12_mid = -1.0f;
    for (const auto& cmd : batch2.commands) {
        if (cmd.text == "AlphaCommander") y11_mid = cmd.pixel_rect[1];
        if (cmd.text == "FireHeavy") y12_mid = cmd.pixel_rect[1];
    }
    float expected_mid = (y11_initial + y12_initial) * 0.5f;
    EXPECT_NEAR(y11_mid, expected_mid, 1.0f);
    EXPECT_NEAR(y12_mid, expected_mid, 1.0f);

    // End of animation (t = 2000, elapsed = 1000ms)
    auto batch3 = win.GenerateBatch(state2, 2000, -1);
    float y11_final = -1.0f;
    float y12_final = -1.0f;
    for (const auto& cmd : batch3.commands) {
        if (cmd.text == "AlphaCommander") y11_final = cmd.pixel_rect[1];
        if (cmd.text == "FireHeavy") y12_final = cmd.pixel_rect[1];
    }
    EXPECT_FLOAT_EQ(y11_final, y12_initial);
    EXPECT_FLOAT_EQ(y12_final, y11_initial);
}

TEST(VisualizationWindowTest, DefaultFontInheritanceAndOverride) {
    WindowConfig wcfg;
    SceneConfig wcfg_scene;
    wcfg_scene.id = 1;
    wcfg.id = 1;
    wcfg.rect = {0, 0, 1280, 800};

    ElementConfig text_default;
    text_default.type = "user_text";
    text_default.text = "Inherited Font Text";
    text_default.font = "default";
    text_default.rect = {0.1f, 0.1f, 0.8f, 0.1f};
    wcfg_scene.elements.push_back(text_default);

    ElementConfig text_override;
    text_override.type = "user_text";
    text_override.text = "Overridden Font Text";
    text_override.font = "Consolas";
    text_override.rect = {0.1f, 0.3f, 0.8f, 0.1f};
    wcfg_scene.elements.push_back(text_override);

    UIConfig ui;
    ui.default_font = "Verdana";
    VisualizationWindow win(wcfg, ui);
    win.SetScene(wcfg_scene);

    auto state = MockGameState::CreateMockSM5State();
    auto batch = win.GenerateBatch(state, 1000);

    ASSERT_EQ(batch.commands.size(), 2u);
    EXPECT_EQ(batch.commands[0].font, "Verdana");
    EXPECT_EQ(batch.commands[1].font, "Consolas");
}

TEST(VisualizationWindowTest, GameScorecardsVerticalListLayout) {
    WindowConfig wcfg;
    SceneConfig wcfg_scene;
    wcfg_scene.id = 1;
    wcfg.id = 1;
    wcfg.rect = {0, 0, 1280, 800};

    ElementConfig game_sc;
    game_sc.type = "game_scorecard";
    game_sc.orientation = "vertical";
    game_sc.rect = {0.1f, 0.1f, 0.8f, 0.8f};
    game_sc.vertical_spacing = 10.0f;
    wcfg_scene.elements.push_back(game_sc);

    UIConfig ui;
    VisualizationWindow win(wcfg, ui);
    win.SetScene(wcfg_scene);

    auto state = MockGameState::CreateMockSM5State();
    auto batch = win.GenerateBatch(state, 1000);

    float min_team1_y = 9999.0f;
    float max_team1_y = -9999.0f;
    float min_team2_y = 9999.0f;

    for (const auto& cmd : batch.commands) {
        if (cmd.text == "AlphaCommander" || cmd.text == "FireHeavy") {
            min_team1_y = std::min(min_team1_y, cmd.pixel_rect[1]);
            max_team1_y = std::max(max_team1_y, cmd.pixel_rect[1]);
        }
        if (cmd.text == "BravoScout" || cmd.text == "EarthAmmo") {
            min_team2_y = std::min(min_team2_y, cmd.pixel_rect[1]);
        }
    }

    EXPECT_GT(min_team2_y, max_team1_y);
}

TEST(VisualizationWindowTest, ImportantGameMessagesRendering) {
    WindowConfig wcfg;
    SceneConfig wcfg_scene;
    wcfg_scene.id = 1;
    wcfg.id = 1;
    wcfg.rect = {0, 0, 1000, 1000};

    ElementConfig msgs;
    msgs.type = "important_game_messages";
    msgs.rect = {0.1f, 0.2f, 0.8f, 0.4f};
    msgs.lines = 3;
    msgs.display_time = 4.0f;
    msgs.fadeout_time = 1.0f;
    wcfg_scene.elements.push_back(msgs);

    UIConfig ui;
    VisualizationWindow win(wcfg, ui);
    win.SetScene(wcfg_scene);

    GameStateSnapshot state;
    state.in_session = true;
    state.important_events = {
        {10, 1000, "Commander activates nuke"},
        {11, 1000, "Medic eliminated"}
    };

    auto batch = win.GenerateBatch(state, 1000);
    bool found_msg = false;
    for (const auto& cmd : batch.commands) {
        if (cmd.text.find("Commander activates nuke") != std::string::npos) {
            found_msg = true;
            EXPECT_NEAR(cmd.opacity, 1.0f, 0.05f);
            EXPECT_GE(cmd.pixel_rect[1], 200.0f);
        }
    }
    EXPECT_TRUE(found_msg);

    // At t=5500: nuke activation stays at opacity 1.0, normal message fades
    auto fade_batch = win.GenerateBatch(state, 5500);
    bool found_nuke_active = false;
    bool found_fading = false;
    for (const auto& cmd : fade_batch.commands) {
        if (cmd.text.find("Commander activates nuke") != std::string::npos) {
            found_nuke_active = true;
            EXPECT_NEAR(cmd.opacity, 1.0f, 0.05f);
        }
        if (cmd.text.find("Medic eliminated") != std::string::npos) {
            found_fading = true;
            EXPECT_LT(cmd.opacity, 0.8f);
            EXPECT_GT(cmd.opacity, 0.2f);
        }
    }
    EXPECT_TRUE(found_nuke_active);
    EXPECT_TRUE(found_fading);
}

TEST(VisualizationWindowTest, RendersNukeDefenseImportantMessagesRichText) {
    WindowConfig wcfg;
    SceneConfig wcfg_scene;
    wcfg_scene.id = 1;
    wcfg.id = 1;
    wcfg.rect = {0, 0, 1000, 1000};

    ElementConfig msgs;
    msgs.type = "important_game_messages";
    msgs.rect = {0.1f, 0.2f, 0.8f, 0.4f};
    msgs.lines = 4;
    msgs.display_time = 4.0f;
    msgs.fadeout_time = 1.0f;
    wcfg_scene.elements.push_back(msgs);

    UIConfig ui;
    VisualizationWindow win(wcfg, ui);
    win.SetScene(wcfg_scene);

    GameStateSnapshot state;
    state.in_session = true;
    state.important_events = {
        {1, 10000, "<font color=\"#ff0000\">Alpha</font> detonates nuke"},
        {2, 10000, "Commander <font color=\"#ff0000\">Alpha</font> defends nuke against <font color=\"#0000ff\">Bravo</font>"},
        {3, 10000, "<font color=\"#ff0000\">Mate</font> defends <font color=\"#ff0000\">Alpha</font>'s nuke against <font color=\"#0000ff\">Bravo</font>"},
        {4, 10000, "<font color=\"#0000ff\">Friend</font> prevents <font color=\"#0000ff\">Bravo</font> from stopping <font color=\"#ff0000\">Alpha</font>'s nuke"}
    };

    auto batch = win.GenerateBatch(state, 10000);
    std::string combined;
    bool has_red_alpha = false;
    bool has_blue_bravo = false;
    for (const auto& cmd : batch.commands) {
        combined += cmd.text;
        if (cmd.text == "Alpha" && cmd.hex_color == "#ff0000") {
            has_red_alpha = true;
        }
        if (cmd.text == "Bravo" && cmd.hex_color == "#0000ff") {
            has_blue_bravo = true;
        }
    }
    EXPECT_NE(combined.find("Alpha detonates nuke"), std::string::npos);
    EXPECT_NE(combined.find("Commander Alpha defends nuke against Bravo"), std::string::npos);
    EXPECT_NE(combined.find("Mate defends Alpha's nuke against Bravo"), std::string::npos);
    EXPECT_NE(combined.find("Friend prevents Bravo from stopping Alpha's nuke"), std::string::npos);
    EXPECT_TRUE(has_red_alpha);
    EXPECT_TRUE(has_blue_bravo);
}

TEST(VisualizationWindowTest, SeparateTeamAndPlayerRankingsAnimation) {
    WindowConfig wcfg;
    SceneConfig wcfg_scene;
    wcfg_scene.id = 1;
    wcfg.id = 1;
    wcfg.rect = {0, 0, 1000, 800};

    ElementConfig sc;
    sc.type = "game_scorecard";
    sc.rect = {0.1f, 0.1f, 0.8f, 0.8f};
    sc.orientation = "horizontal";
    // Team animation is linear 1.0s, but player ranking animation is none!
    sc.team_change_animation = "linear";
    sc.team_animation_duration = 1.0f;
    sc.player_change_animation = "none";
    wcfg_scene.elements.push_back(sc);

    UIConfig ui;
    VisualizationWindow win(wcfg, ui);
    win.SetScene(wcfg_scene);

    auto state1 = MockGameState::CreateMockSM5State();
    auto batch1 = win.GenerateBatch(state1, 0, -1);

    // Swap players in team 1 at t=1000
    auto state2 = state1;
    state2.player_rankings_by_team[1] = {12, 11, 13, 14, 15};
    // Swap teams order: team 2 first, team 1 second
    state2.team_rankings = {2, 1};

    // At t=1500 (halfway for teams):
    auto batch2 = win.GenerateBatch(state2, 1500, -1);

    // With player_change_animation as "none", player 12 snaps immediately
    float y11_p2 = -1.0f;
    float y12_p2 = -1.0f;
    for (const auto& cmd : batch2.commands) {
        if (cmd.text == "AlphaCommander") y11_p2 = cmd.pixel_rect[1];
        if (cmd.text == "FireHeavy") y12_p2 = cmd.pixel_rect[1];
    }
    // Player 12 is top player, so y12 < y11 immediately without waiting 1.0s
    EXPECT_LT(y12_p2, y11_p2);
}

TEST(VisualizationWindowTest, UserImageWithFitModeAndOpacity) {
    WindowConfig wcfg;
    SceneConfig wcfg_scene;
    wcfg_scene.id = 1;
    wcfg.id = 8;
    wcfg.title = "Image Window";
    wcfg.rect = {0, 0, 1600, 900};

    ElementConfig img;
    img.type = "user_image";
    img.rect = {0.1f, 0.2f, 0.4f, 0.3f};
    img.image_file = "assets/ball.png";
    img.opacity = 0.75f;
    img.fit = "crop";
    img.zoom = 1.8f;
    img.zoom_anchor_x = 0.2f;
    img.zoom_anchor_y = 0.9f;
    wcfg_scene.elements.push_back(img);

    UIConfig ui;
    VisualizationWindow win(wcfg, ui);
    win.SetScene(wcfg_scene);

    auto state = MockGameState::CreateMockSM5State();
    auto batch = win.GenerateBatch(state, 0, -1);

    ASSERT_EQ(batch.commands.size(), 1u);
    EXPECT_EQ(batch.commands[0].type, RenderCommand::Type::TexturedQuad);
    EXPECT_EQ(batch.commands[0].texture_asset, "assets/ball.png");
    EXPECT_FLOAT_EQ(batch.commands[0].opacity, 0.75f);
    EXPECT_EQ(batch.commands[0].fit, "crop");
    EXPECT_FLOAT_EQ(batch.commands[0].zoom, 1.8f);
    EXPECT_FLOAT_EQ(batch.commands[0].zoom_anchor_x, 0.2f);
    EXPECT_FLOAT_EQ(batch.commands[0].zoom_anchor_y, 0.9f);
    EXPECT_EQ(batch.commands[0].aliasing, "trilinear");
    EXPECT_FALSE(batch.commands[0].is_movie);

    wcfg_scene.elements[0].aliasing = "nearest";
    VisualizationWindow nearest_win(wcfg, ui);
    nearest_win.SetScene(wcfg_scene);
    auto nearest_batch = nearest_win.GenerateBatch(state, 0, -1);
    ASSERT_EQ(nearest_batch.commands.size(), 1u);
    EXPECT_EQ(nearest_batch.commands[0].aliasing, "nearest");
}

TEST(VisualizationWindowTest, MovieComponentGeneratesMovieCommand) {
    WindowConfig wcfg;
    SceneConfig wcfg_scene;
    wcfg_scene.id = 1;
    wcfg.id = 9;
    wcfg.title = "Movie Window";
    wcfg.rect = {0, 0, 1600, 900};

    ElementConfig movie;
    movie.type = "movie";
    movie.rect = {0.2f, 0.2f, 0.5f, 0.5f};
    movie.movie_file = "assets/intro.gif";
    movie.opacity = 0.9f;
    movie.fit = "scale";
    movie.playback_speed = 1.25f;
    wcfg_scene.elements.push_back(movie);

    UIConfig ui;
    VisualizationWindow win(wcfg, ui);
    win.SetScene(wcfg_scene);

    auto state = MockGameState::CreateMockSM5State();
    auto batch = win.GenerateBatch(state, 0, -1);

    ASSERT_EQ(batch.commands.size(), 1u);
    EXPECT_EQ(batch.commands[0].type, RenderCommand::Type::TexturedQuad);
    EXPECT_EQ(batch.commands[0].texture_asset, "assets/intro.gif");
    EXPECT_FLOAT_EQ(batch.commands[0].opacity, 0.9f);
    EXPECT_EQ(batch.commands[0].fit, "scale");
    EXPECT_TRUE(batch.commands[0].is_movie);
    EXPECT_FLOAT_EQ(batch.commands[0].playback_speed, 1.25f);
}

TEST(VisualizationWindowTest, ImageAndMovieTintTeamColorInScorecard) {
    UIConfig ui;

    // Header template with image and movie tinted by team color
    TemplateConfig header_tmpl;
    header_tmpl.id = 1;
    header_tmpl.type = "scorecard_header_row";

    ElementConfig h_img;
    h_img.type = "user_image";
    h_img.image_file = "assets/badge.png";
    h_img.tint_team_color = 1.0f;
    h_img.rect = {0.0f, 0.0f, 0.2f, 1.0f};
    header_tmpl.elements.push_back(h_img);

    ElementConfig h_movie;
    h_movie.type = "movie";
    h_movie.movie_file = "assets/fire.gif";
    h_movie.tint_team_color = 0.5f;
    h_movie.rect = {0.2f, 0.0f, 0.2f, 1.0f};
    header_tmpl.elements.push_back(h_movie);

    ui.templates.push_back(header_tmpl);

    WindowConfig wcfg;
    SceneConfig wcfg_scene;
    wcfg_scene.id = 1;
    wcfg.id = 1;
    wcfg.rect = {0, 0, 1280, 800};

    ElementConfig sc;
    sc.type = "team_scorecard";
    sc.team_index = 0; // Team index 0 is Fire (#FF5000: 1.0, 80/255=0.3137, 0.0)
    sc.header_template_id = 1;
    sc.rect = {0.0f, 0.0f, 1.0f, 1.0f};
    wcfg_scene.elements.push_back(sc);

    VisualizationWindow win(wcfg, ui);
    win.SetScene(wcfg_scene);
    auto state = MockGameState::CreateMockSM5State();
    auto batch = win.GenerateBatch(state);

    ASSERT_GE(batch.commands.size(), 2u);

    // Command 0 is h_img tinted with 100% Fire team color (#FF5000)
    EXPECT_EQ(batch.commands[0].type, RenderCommand::Type::TexturedQuad);
    EXPECT_EQ(batch.commands[0].texture_asset, "assets/badge.png");
    EXPECT_FLOAT_EQ(batch.commands[0].color_rgba[0], 1.0f);
    EXPECT_NEAR(batch.commands[0].color_rgba[1], 80.0f / 255.0f, 0.01f);
    EXPECT_FLOAT_EQ(batch.commands[0].color_rgba[2], 0.0f);

    // Command 1 is h_movie tinted with 50% Fire team color
    EXPECT_EQ(batch.commands[1].type, RenderCommand::Type::TexturedQuad);
    EXPECT_EQ(batch.commands[1].texture_asset, "assets/fire.gif");
    EXPECT_TRUE(batch.commands[1].is_movie);
    EXPECT_FLOAT_EQ(batch.commands[1].color_rgba[0], 1.0f);
    EXPECT_NEAR(
        batch.commands[1].color_rgba[1],
        1.0f + 0.5f * (80.0f / 255.0f - 1.0f),
        0.01f);
    EXPECT_FLOAT_EQ(batch.commands[1].color_rgba[2], 0.5f);
}

TEST(VisualizationWindowTest, TopLevelImageWithTeamTint) {
    WindowConfig wcfg;
    SceneConfig wcfg_scene;
    wcfg_scene.id = 1;
    wcfg.id = 1;
    wcfg.rect = {0, 0, 1280, 800};

    ElementConfig img;
    img.type = "user_image";
    img.image_file = "assets/emblem.png";
    img.team_index = 0;
    img.tint_team_color = 1.0f;
    img.rect = {0.1f, 0.1f, 0.3f, 0.3f};
    wcfg_scene.elements.push_back(img);

    UIConfig ui;
    VisualizationWindow win(wcfg, ui);
    win.SetScene(wcfg_scene);
    auto state = MockGameState::CreateMockSM5State();
    auto batch = win.GenerateBatch(state);

    ASSERT_EQ(batch.commands.size(), 1u);
    EXPECT_EQ(batch.commands[0].type, RenderCommand::Type::TexturedQuad);
    EXPECT_EQ(batch.commands[0].texture_asset, "assets/emblem.png");
    EXPECT_FLOAT_EQ(batch.commands[0].color_rgba[0], 1.0f);
    EXPECT_NEAR(batch.commands[0].color_rgba[1], 80.0f / 255.0f, 0.01f);
    EXPECT_FLOAT_EQ(batch.commands[0].color_rgba[2], 0.0f);
}

TEST(VisualizationWindowTest,
     ScorecardTemplateElementsScaleWithContainerWidthAndIgnoreHeight) {
    UIConfig ui;

    TemplateConfig header_tmpl;
    header_tmpl.id = 1;
    header_tmpl.type = "scorecard_header_row";
    header_tmpl.aspect_ratio = {16.0f, 1.0f};
    ElementConfig h_text;
    h_text.type = "user_text";
    h_text.text = "ROSTER";
    h_text.rect = {0.05f, 0.0f, 0.40f, 1.0f};
    header_tmpl.elements.push_back(h_text);
    ui.templates.push_back(header_tmpl);

    TemplateConfig row_tmpl;
    row_tmpl.id = 2;
    row_tmpl.type = "scorecard_row";
    row_tmpl.aspect_ratio = {16.0f, 1.0f};

    ElementConfig p_name;
    p_name.type = "player_name";
    p_name.rect = {0.05f, 0.0f, 0.30f, 1.0f};
    row_tmpl.elements.push_back(p_name);

    ElementConfig p_score;
    p_score.type = "player_score";
    p_score.rect = {0.40f, 0.0f, 0.20f, 1.0f};
    row_tmpl.elements.push_back(p_score);
    ui.templates.push_back(row_tmpl);

    // First window with container width = 0.50f, height = 0.40f
    SceneConfig s1;
    s1.id = 1;
    WindowConfig wcfg1;
    wcfg1.id = 1;
    wcfg1.rect = {0, 0, 1600, 900};
    wcfg1.scene_id = 1;
    ElementConfig sc1;
    sc1.type = "team_scorecard";
    sc1.team_index = 0;
    sc1.header_template_id = 1;
    sc1.row_template_id = 2;
    sc1.rect = {0.10f, 0.10f, 0.50f, 0.40f};
    s1.elements.push_back(sc1);

    // Second window with same width = 0.50f, different height = 0.75f
    SceneConfig s2;
    s2.id = 2;
    WindowConfig wcfg2;
    wcfg2.id = 2;
    wcfg2.rect = {0, 0, 1600, 900};
    wcfg2.scene_id = 2;
    ElementConfig sc2;
    sc2.type = "team_scorecard";
    sc2.team_index = 0;
    sc2.header_template_id = 1;
    sc2.row_template_id = 2;
    sc2.rect = {0.10f, 0.10f, 0.50f, 0.75f};
    s2.elements.push_back(sc2);

    // Third window with wider container width = 0.85f
    SceneConfig s3 = s2;
    s3.id = 3;
    s3.elements[0].rect[2] = 0.85f;
    WindowConfig wcfg3 = wcfg2;
    wcfg3.id = 3;
    wcfg3.scene_id = 3;

    ui.scenes = {s1, s2, s3};
    VisualizationWindow win1(wcfg1, ui);
    VisualizationWindow win2(wcfg2, ui);
    VisualizationWindow win3(wcfg3, ui);

    auto state = MockGameState::CreateMockSM5State();
    auto batch1 = win1.GenerateBatch(state);
    auto batch2 = win2.GenerateBatch(state);
    auto batch3 = win3.GenerateBatch(state);

    ASSERT_EQ(batch1.commands.size(), batch2.commands.size());
    ASSERT_EQ(batch1.commands.size(), batch3.commands.size());
    ASSERT_FALSE(batch1.commands.empty());

    const float win_h = 900.0f;
    const float unit_w = win_h * 16.0f / 9.0f;  // 1600.0f
    const float sc1_w = sc1.rect[2] * unit_w;
    const float sc3_w = 0.85f * unit_w;

    // Container height change (win1 vs win2) has no effect on element rects
    EXPECT_FLOAT_EQ(batch1.commands[0].pixel_rect[0], batch2.commands[0].pixel_rect[0]);
    EXPECT_FLOAT_EQ(batch1.commands[0].pixel_rect[2], batch2.commands[0].pixel_rect[2]);
    EXPECT_FLOAT_EQ(batch1.commands[0].pixel_rect[3], batch2.commands[0].pixel_rect[3]);
    EXPECT_FLOAT_EQ(batch1.commands[1].pixel_rect[0], batch2.commands[1].pixel_rect[0]);
    EXPECT_FLOAT_EQ(batch1.commands[1].pixel_rect[2], batch2.commands[1].pixel_rect[2]);

    // Container width drives template width and height via aspect ratio
    EXPECT_FLOAT_EQ(batch1.commands[0].pixel_rect[0], 0.10f * unit_w + h_text.rect[0] * sc1_w);
    EXPECT_FLOAT_EQ(batch1.commands[0].pixel_rect[2], h_text.rect[2] * sc1_w);
    EXPECT_FLOAT_EQ(batch3.commands[0].pixel_rect[0], 0.10f * unit_w + h_text.rect[0] * sc3_w);
    EXPECT_FLOAT_EQ(batch3.commands[0].pixel_rect[2], h_text.rect[2] * sc3_w);
    EXPECT_FLOAT_EQ(batch3.commands[0].pixel_rect[3], sc3_w / 16.0f);
    EXPECT_FLOAT_EQ(batch3.commands[1].pixel_rect[0], 0.10f * unit_w + p_name.rect[0] * sc3_w);
    EXPECT_FLOAT_EQ(batch3.commands[1].pixel_rect[2], p_name.rect[2] * sc3_w);
}

TEST(VisualizationWindowTest, RendersTeamScorecardBackgroundUnderneath) {
    UIConfig ui;
    WindowConfig wcfg;
    SceneConfig wcfg_scene;
    wcfg_scene.id = 1;
    wcfg.id = 1;
    wcfg.rect = {0, 0, 1600, 800};

    ElementConfig sc;
    sc.type = "team_scorecard";
    sc.team_index = 0;
    sc.rect = {0.1f, 0.1f, 0.5f, 0.8f};
    sc.background.enabled = true;
    sc.background.color = "#FF0000";
    sc.background.image_file = "assets/bg.png";
    sc.background.movie_file = "assets/bg.mp4";
    sc.background.fit = "crop";
    sc.background.zoom = 1.5f;
    sc.background.zoom_anchor_x = 0.3f;
    sc.background.zoom_anchor_y = 0.7f;
    sc.background.playback_speed = 1.2f;
    sc.background.tint_team_color = 0.5f;
    sc.background.opacity = 0.8f;
    sc.background.corner_radius = 16.0f;
    wcfg_scene.elements.push_back(sc);

    VisualizationWindow win(wcfg, ui);
    win.SetScene(wcfg_scene);
    auto state = MockGameState::CreateMockSM5State();
    auto batch = win.GenerateBatch(state);

    // Commands should start with background commands immediately underneath:
    // 1. Solid quad with color #FF0000 and 0.8 opacity
    ASSERT_GE(batch.commands.size(), 3u);
    EXPECT_EQ(batch.commands[0].type, RenderCommand::Type::SolidQuad);
    EXPECT_FLOAT_EQ(batch.commands[0].color_rgba[0], 1.0f);
    EXPECT_FLOAT_EQ(batch.commands[0].color_rgba[1], 0.0f);
    EXPECT_FLOAT_EQ(batch.commands[0].color_rgba[2], 0.0f);
    EXPECT_FLOAT_EQ(batch.commands[0].color_rgba[3], 0.8f);
    EXPECT_FLOAT_EQ(batch.commands[0].corner_radius, 16.0f);

    // 2. Video quad
    EXPECT_EQ(batch.commands[1].type, RenderCommand::Type::TexturedQuad);
    EXPECT_TRUE(batch.commands[1].is_movie);
    EXPECT_EQ(batch.commands[1].texture_asset, "assets/bg.mp4");
    EXPECT_EQ(batch.commands[1].fit, "crop");
    EXPECT_FLOAT_EQ(batch.commands[1].zoom, 1.5f);
    EXPECT_FLOAT_EQ(batch.commands[1].zoom_anchor_x, 0.3f);
    EXPECT_FLOAT_EQ(batch.commands[1].zoom_anchor_y, 0.7f);
    EXPECT_FLOAT_EQ(batch.commands[1].playback_speed, 1.2f);
    EXPECT_FLOAT_EQ(batch.commands[1].opacity, 0.8f);
    EXPECT_FLOAT_EQ(batch.commands[1].corner_radius, 16.0f);

    // 3. Image quad
    EXPECT_EQ(batch.commands[2].type, RenderCommand::Type::TexturedQuad);
    EXPECT_FALSE(batch.commands[2].is_movie);
    EXPECT_EQ(batch.commands[2].texture_asset, "assets/bg.png");
    EXPECT_EQ(batch.commands[2].fit, "crop");
    EXPECT_FLOAT_EQ(batch.commands[2].zoom, 1.5f);
    EXPECT_FLOAT_EQ(batch.commands[2].zoom_anchor_x, 0.3f);
    EXPECT_FLOAT_EQ(batch.commands[2].zoom_anchor_y, 0.7f);
    EXPECT_FLOAT_EQ(batch.commands[2].opacity, 0.8f);
    EXPECT_FLOAT_EQ(batch.commands[2].corner_radius, 16.0f);
}

TEST(VisualizationWindowTest, RendersGameScorecardBackgroundOnceUnderneath) {
    UIConfig ui;
    WindowConfig wcfg;
    SceneConfig wcfg_scene;
    wcfg_scene.id = 1;
    wcfg.id = 2;
    wcfg.rect = {0, 0, 1600, 800};

    ElementConfig gsc;
    gsc.type = "game_scorecard";
    gsc.rect = {0.05f, 0.05f, 0.9f, 0.9f};
    gsc.background.enabled = true;
    gsc.background.color = "#0000FF";
    gsc.background.opacity = 1.0f;
    gsc.background.corner_radius = 10.0f;
    wcfg_scene.elements.push_back(gsc);

    VisualizationWindow win(wcfg, ui);
    win.SetScene(wcfg_scene);
    auto state = MockGameState::CreateMockSM5State();
    auto batch = win.GenerateBatch(state);

    ASSERT_GE(batch.commands.size(), 1u);
    EXPECT_EQ(batch.commands[0].type, RenderCommand::Type::SolidQuad);
    EXPECT_FLOAT_EQ(batch.commands[0].color_rgba[0], 0.0f);
    EXPECT_FLOAT_EQ(batch.commands[0].color_rgba[1], 0.0f);
    EXPECT_FLOAT_EQ(batch.commands[0].color_rgba[2], 1.0f);
    EXPECT_FLOAT_EQ(batch.commands[0].corner_radius, 10.0f);
}

TEST(VisualizationWindowTest, GameScorecardRendersBothOuterAndTeamBackgrounds) {
    UIConfig ui;
    WindowConfig wcfg;
    SceneConfig wcfg_scene;
    wcfg_scene.id = 1;
    wcfg.id = 2;
    wcfg.rect = {0, 0, 1600, 800};

    ElementConfig gsc;
    gsc.type = "game_scorecard";
    gsc.rect = {0.05f, 0.05f, 0.9f, 0.9f};
    gsc.background.enabled = true;
    gsc.background.color = "#0000FF";
    gsc.background.opacity = 1.0f;
    gsc.background.corner_radius = 10.0f;

    gsc.team_background.enabled = true;
    gsc.team_background.color = "#00FF00";
    gsc.team_background.opacity = 0.8f;
    gsc.team_background.tint_team_color = 0.5f;
    gsc.team_background.corner_radius = 4.0f;
    wcfg_scene.elements.push_back(gsc);

    VisualizationWindow win(wcfg, ui);
    win.SetScene(wcfg_scene);
    auto state = MockGameState::CreateMockSM5State();
    auto batch = win.GenerateBatch(state);

    ASSERT_GE(batch.commands.size(), 3u);
    // Command 0 is outer game scorecard background
    EXPECT_EQ(batch.commands[0].type, RenderCommand::Type::SolidQuad);
    EXPECT_FLOAT_EQ(batch.commands[0].color_rgba[0], 0.0f);
    EXPECT_FLOAT_EQ(batch.commands[0].color_rgba[1], 0.0f);
    EXPECT_FLOAT_EQ(batch.commands[0].color_rgba[2], 1.0f);
    EXPECT_FLOAT_EQ(batch.commands[0].corner_radius, 10.0f);

    // Command 1 is the first team's team background
    EXPECT_EQ(batch.commands[1].type, RenderCommand::Type::SolidQuad);
    EXPECT_FLOAT_EQ(batch.commands[1].corner_radius, 4.0f);
    EXPECT_FLOAT_EQ(batch.commands[1].color_rgba[3], 0.8f);
}

TEST(VisualizationWindowTest, DisabledBackgroundProducesNoCommands) {
    UIConfig ui;
    WindowConfig wcfg;
    SceneConfig wcfg_scene;
    wcfg_scene.id = 1;
    wcfg.id = 2;
    wcfg.rect = {0, 0, 1600, 800};

    ElementConfig sc;
    sc.type = "team_scorecard";
    sc.rect = {0.05f, 0.05f, 0.4f, 0.8f};
    sc.team_index = 0;
    sc.background.enabled = false;
    sc.background.color = "#FF0000";
    sc.background.image_file = "assets/bg.png";
    sc.background.movie_file = "assets/bg.mp4";
    wcfg_scene.elements.push_back(sc);

    VisualizationWindow win(wcfg, ui);
    win.SetScene(wcfg_scene);
    auto state = MockGameState::CreateMockSM5State();
    auto batch = win.GenerateBatch(state);

    for (const auto& cmd : batch.commands) {
        if (cmd.type == RenderCommand::Type::SolidQuad) {
            const bool is_bg =
                (std::abs(cmd.color_rgba[0] - 1.0f) < 0.01f &&
                 std::abs(cmd.color_rgba[1] - 0.0f) < 0.01f &&
                 std::abs(cmd.color_rgba[2] - 0.0f) < 0.01f);
            EXPECT_FALSE(is_bg);
        }
    }
}

TEST(VisualizationWindowTest, OnlyOneTotalsRowPerActiveTeam) {
    UIConfig ui;
    WindowConfig wcfg;
    SceneConfig wcfg_scene;
    wcfg_scene.id = 1;
    wcfg.id = 3;
    wcfg.rect = {0, 0, 1600, 800};

    ElementConfig gsc;
    gsc.type = "game_scorecard";
    gsc.rect = {0.05f, 0.05f, 0.9f, 0.9f};
    gsc.add_totals = true;
    wcfg_scene.elements.push_back(gsc);

    VisualizationWindow win(wcfg, ui);
    win.SetScene(wcfg_scene);
    auto state = MockGameState::CreateMockSM5State();

    // Add Neutral team with 0 players and a dummy player
    TeamSnapshot t3;
    t3.id = 3;
    t3.name = "Neutral";
    t3.rgb = "#808080";
    t3.dummy_player_id = 103;
    t3.player_ids = {};
    state.teams[3] = t3;

    PlayerSnapshot d3;
    d3.id = 103;
    d3.team_id = 3;
    d3.is_dummy = true;
    d3.score = 0;
    state.players[103] = d3;

    auto batch = win.GenerateBatch(state);

    // Count how many score commands correspond to dummy player scores:
    // Fire dummy (101) score is 24500, Earth dummy (102) score is 21800.
    int fire_totals_count = 0;
    int earth_totals_count = 0;
    int neutral_totals_count = 0;
    for (const auto& cmd : batch.commands) {
        if (cmd.text == "24500") ++fire_totals_count;
        if (cmd.text == "21800") ++earth_totals_count;
        if (cmd.text == "0" && cmd.hex_color == "#808080") {
            ++neutral_totals_count;
        }
    }

    EXPECT_EQ(fire_totals_count, 1);
    EXPECT_EQ(earth_totals_count, 1);
    EXPECT_EQ(neutral_totals_count, 0);
}

TEST(VisualizationWindowTest, TeamRosterRendersPlayerProfileTemplate) {
    UIConfig ui;

    TemplateConfig tmpl;
    tmpl.id = 10;
    tmpl.name = "Custom Player Profile";
    tmpl.type = "player_profile";
    tmpl.aspect_ratio = {1.0f, 1.0f};

    ElementConfig name_el;
    name_el.type = "player_name";
    name_el.rect = {0.0f, 0.0f, 1.0f, 0.3f};
    tmpl.elements.push_back(name_el);

    ElementConfig pic_el;
    pic_el.type = "player_profile_picture";
    pic_el.rect = {0.0f, 0.3f, 1.0f, 0.7f};
    tmpl.elements.push_back(pic_el);

    ui.templates.push_back(tmpl);

    WindowConfig wcfg;
    SceneConfig wcfg_scene;
    wcfg_scene.id = 1;
    wcfg.id = 4;
    wcfg.rect = {0, 0, 1600, 800};

    ElementConfig roster;
    roster.type = "team_roster";
    roster.rect = {0.1f, 0.1f, 0.3f, 0.8f};
    roster.team_index = 0;
    roster.player_profile_template_id = 10;
    wcfg_scene.elements.push_back(roster);

    VisualizationWindow win(wcfg, ui);
    win.SetScene(wcfg_scene);
    auto state = MockGameState::CreateMockSM5State();
    auto batch = win.GenerateBatch(state);

    bool has_alpha = false;
    bool has_fire_heavy = false;
    int profile_pic_count = 0;
    for (const auto& cmd : batch.commands) {
        if (cmd.text.find("Alpha") != std::string::npos) {
            has_alpha = true;
        }
        if (cmd.text.find("FireHeavy") != std::string::npos) {
            has_fire_heavy = true;
        }
        if (cmd.type == RenderCommand::Type::TexturedQuad &&
            cmd.texture_asset == kDefaultProfilePictureAsset) {
            ++profile_pic_count;
        }
    }

    EXPECT_TRUE(has_alpha);
    EXPECT_TRUE(has_fire_heavy);
    EXPECT_GE(profile_pic_count, 5);
}

TEST(VisualizationWindowTest, PlayerProfilePictureUsesPictureUrl) {
    UIConfig ui;
    TemplateConfig tmpl;
    tmpl.id = 11;
    tmpl.type = "player_profile";
    tmpl.aspect_ratio = {8.0f, 9.0f};

    ElementConfig pic_el;
    pic_el.type = "player_profile_picture";
    pic_el.rect = {0.0f, 0.0f, 1.0f, 1.0f};
    tmpl.elements.push_back(pic_el);
    ui.templates.push_back(tmpl);

    WindowConfig wcfg;
    SceneConfig wcfg_scene;
    wcfg_scene.id = 1;
    wcfg.id = 5;
    wcfg.rect = {0, 0, 1600, 800};

    ElementConfig roster;
    roster.type = "team_roster";
    roster.rect = {0.1f, 0.1f, 0.3f, 0.8f};
    roster.team_index = 0;
    roster.player_profile_template_id = 11;
    wcfg_scene.elements.push_back(roster);

    VisualizationWindow win(wcfg, ui);
    win.SetScene(wcfg_scene);
    auto state = MockGameState::CreateMockSM5State();
    ASSERT_TRUE(state.players.contains(11));
    state.players[11].picture_url = "https://example.com/custom_avatar.png";

    auto batch = win.GenerateBatch(state);
    bool found_custom_pic = false;
    for (const auto& cmd : batch.commands) {
        if (cmd.type == RenderCommand::Type::TexturedQuad &&
            cmd.texture_asset == "https://example.com/custom_avatar.png") {
            found_custom_pic = true;
            break;
        }
    }
    EXPECT_TRUE(found_custom_pic);
}

TEST(VisualizationWindowTest, VisualizesTemplateExtentsRectangle) {
    WindowConfig wcfg;
    wcfg.id = -1000;
    wcfg.rect = {0, 0, 800, 450};
    UIConfig ui;

    TemplateConfig preview_tmpl;
    preview_tmpl.id = 1;
    preview_tmpl.type = "scorecard_row";
    preview_tmpl.aspect_ratio = {16.0f, 9.0f};

    VisualizationWindow win(wcfg, ui);
    win.SetPreviewTemplate(preview_tmpl);
    auto state = MockGameState::CreateMockSM5State();
    auto batch = win.GenerateBatch(state);

    // Template fills the preview window (x=1.0 -> right, y=1.0 -> bottom)
    const auto full_px = win.RelativeToPixelRect({0.25f, 0.50f, 0.50f, 0.25f});
    EXPECT_FLOAT_EQ(full_px[0], 200.0f);
    EXPECT_FLOAT_EQ(full_px[1], 225.0f);
    EXPECT_FLOAT_EQ(full_px[2], 400.0f);
    EXPECT_FLOAT_EQ(full_px[3], 112.5f);

    // Verify 4 cyan border commands are appended spanning 800x450
    ASSERT_GE(batch.commands.size(), 4u);
    size_t cyan_count = 0;
    for (const auto& cmd : batch.commands) {
        if (cmd.type == RenderCommand::Type::SolidQuad &&
            cmd.color_rgba[0] == 0.0f &&
            cmd.color_rgba[1] == 0.85f &&
            cmd.color_rgba[2] == 1.0f) {
            ++cyan_count;
        }
    }
    EXPECT_EQ(cyan_count, 4u);
}

TEST(VisualizationWindowTest, RosterUsesTemplateExtentsInHorizontalList) {
    UIConfig ui;
    TemplateConfig tmpl;
    tmpl.id = 10;
    tmpl.name = "Profile Extent Test";
    tmpl.type = "player_profile";
    tmpl.aspect_ratio = {8.0f, 9.0f};

    ElementConfig p_name;
    p_name.type = "player_name";
    p_name.rect = {0.0f, 0.0f, 1.0f, 0.5f};
    tmpl.elements.push_back(p_name);
    ui.templates.push_back(tmpl);

    WindowConfig wcfg;
    SceneConfig wcfg_scene;
    wcfg_scene.id = 1;
    wcfg.id = 5;
    wcfg.rect = {0, 0, 1600, 900};

    ElementConfig roster;
    roster.type = "team_roster";
    roster.orientation = "horizontal";
    roster.rect = {0.0f, 0.0f, 1.0f, 0.20f};
    roster.team_index = 0;
    roster.player_profile_template_id = 10;
    wcfg_scene.elements.push_back(roster);

    VisualizationWindow win(wcfg, ui);
    win.SetScene(wcfg_scene);
    auto state = MockGameState::CreateMockSM5State();
    auto batch = win.GenerateBatch(state);

    const float win_h = 900.0f;
    const float expected_card_h = 0.20f * win_h;
    const float expected_card_w = expected_card_h * (8.0f / 9.0f);

    // Collect all player name text commands
    std::vector<RenderCommand> names;
    for (const auto& cmd : batch.commands) {
        if (cmd.type == RenderCommand::Type::Text &&
            !cmd.text.empty() && cmd.text != "ROSTER") {
            names.push_back(cmd);
        }
    }

    ASSERT_GE(names.size(), 2u);
    // In horizontal list, distance between element 0 and 1 is card_w
    const float dx = names[1].pixel_rect[0] - names[0].pixel_rect[0];
    EXPECT_NEAR(dx, expected_card_w, 0.5f);
    EXPECT_NEAR(names[0].pixel_rect[2], expected_card_w, 0.5f);
}

TEST(VisualizationWindowTest, RosterAppliesAlignmentInHorizontalList) {
    UIConfig ui;
    TemplateConfig tmpl;
    tmpl.id = 10;
    tmpl.type = "player_profile";
    tmpl.aspect_ratio = {8.0f, 9.0f};

    ElementConfig p_name;
    p_name.type = "player_name";
    p_name.rect = {0.0f, 0.0f, 1.0f, 1.0f};
    tmpl.elements.push_back(p_name);
    ui.templates.push_back(tmpl);

    WindowConfig wcfg;
    SceneConfig wcfg_scene;
    wcfg_scene.id = 1;
    wcfg.id = 6;
    wcfg.rect = {0, 0, 1600, 900};

    ElementConfig roster_left;
    roster_left.type = "team_roster";
    roster_left.orientation = "horizontal";
    roster_left.alignment = "left";
    roster_left.rect = {0.0f, 0.0f, 1.0f, 0.20f};
    roster_left.team_index = 0;
    roster_left.player_profile_template_id = 10;
    wcfg_scene.elements = {roster_left};

    VisualizationWindow win_left(wcfg, ui);
    win_left.SetScene(wcfg_scene);
    auto state = MockGameState::CreateMockSM5State();
    auto batch_left = win_left.GenerateBatch(state);

    ElementConfig roster_center = roster_left;
    roster_center.alignment = "center";
    wcfg_scene.elements = {roster_center};
    VisualizationWindow win_center(wcfg, ui);
    win_center.SetScene(wcfg_scene);
    auto batch_center = win_center.GenerateBatch(state);

    ASSERT_FALSE(batch_left.commands.empty());
    ASSERT_FALSE(batch_center.commands.empty());
    // Center aligned starts further right than left aligned
    EXPECT_GT(
        batch_center.commands[0].pixel_rect[0],
        batch_left.commands[0].pixel_rect[0]);
}

TEST(VisualizationWindowTest, ScorecardRowsUseTemplateExtents) {
    UIConfig ui;

    TemplateConfig row_tmpl;
    row_tmpl.id = 2;
    row_tmpl.type = "scorecard_row";
    row_tmpl.aspect_ratio = {0.8f * 16.0f, 0.06f * 9.0f};

    ElementConfig p_name;
    p_name.type = "player_name";
    p_name.rect = {0.0f, 0.0f, 0.5f, 1.0f};
    row_tmpl.elements.push_back(p_name);
    ui.templates.push_back(row_tmpl);

    WindowConfig wcfg;
    SceneConfig wcfg_scene;
    wcfg_scene.id = 1;
    wcfg.id = 7;
    wcfg.rect = {0, 0, 1600, 900};

    ElementConfig sc;
    sc.type = "team_scorecard";
    sc.team_index = 0;
    sc.row_template_id = 2;
    sc.rect = {0.0f, 0.0f, 0.8f, 1.0f};
    wcfg_scene.elements.push_back(sc);

    VisualizationWindow win(wcfg, ui);
    win.SetScene(wcfg_scene);
    auto state = MockGameState::CreateMockSM5State();
    auto batch = win.GenerateBatch(state);

    const float win_h = 900.0f;
    const float unit_w = win_h * 16.0f / 9.0f;
    const float expected_row_w = 0.8f * unit_w;
    const float expected_row_h = 0.06f * win_h;

    ASSERT_GE(batch.commands.size(), 2u);
    // Verify row element dimensions reflect template extents
    EXPECT_NEAR(
        batch.commands[0].pixel_rect[2], expected_row_w * 0.5f, 0.5f);
    EXPECT_NEAR(
        batch.commands[0].pixel_rect[3], expected_row_h, 0.5f);
    const float dy =
        batch.commands[1].pixel_rect[1] - batch.commands[0].pixel_rect[1];
    EXPECT_GE(dy, expected_row_h);
}

TEST(VisualizationWindowTest, TemplateFontSizeIsRelativeToTemplateHeightInPreviewAndContainers) {
    UIConfig ui;

    TemplateConfig row_tmpl;
    row_tmpl.id = 1;
    row_tmpl.type = "scorecard_row";
    row_tmpl.aspect_ratio = {10.0f, 1.0f};
    ElementConfig row_name;
    row_name.type = "player_name";
    row_name.rect = {0.0f, 0.0f, 1.0f, 1.0f};
    row_name.font_size = 200.0f;
    row_tmpl.elements.push_back(row_name);
    ui.templates.push_back(row_tmpl);

    TemplateConfig prof_tmpl;
    prof_tmpl.id = 2;
    prof_tmpl.type = "player_profile";
    prof_tmpl.aspect_ratio = {1.0f, 2.0f};
    ElementConfig prof_name;
    prof_name.type = "player_name";
    prof_name.rect = {0.0f, 0.0f, 1.0f, 0.5f};
    prof_name.font_size = 80.0f;
    prof_tmpl.elements.push_back(prof_name);
    ui.templates.push_back(prof_tmpl);

    auto state = MockGameState::CreateMockSM5State();

    // 1. Template preview window for row_tmpl (800x80 -> template height = 80px)
    WindowConfig preview_cfg;
    preview_cfg.id = -1000;
    preview_cfg.rect = {0, 0, 800, 80};
    VisualizationWindow preview_win(preview_cfg, ui);
    preview_win.SetPreviewTemplate(row_tmpl);
    auto preview_batch = preview_win.GenerateBatch(state);
    ASSERT_FALSE(preview_batch.commands.empty());
    const float preview_row_ratio =
        preview_batch.commands[0].font_size_px / 80.0f;
    EXPECT_NEAR(preview_row_ratio, 200.0f / 800.0f, 0.0001f);

    // 2. Actual UI window with team_scorecard container width = 0.5 * 1600 = 800px
    //    -> row_height = 800 / 10 = 80px, and another with width = 400px -> 40px
    WindowConfig wcfg;
    SceneConfig wcfg_scene;
    wcfg_scene.id = 1;
    wcfg.id = 1;
    wcfg.rect = {0, 0, 1600, 900};
    ElementConfig sc;
    sc.type = "team_scorecard";
    sc.team_index = 0;
    sc.row_template_id = 1;
    sc.rect = {0.0f, 0.0f, 0.5f, 1.0f};
    wcfg_scene.elements.push_back(sc);
    VisualizationWindow win(wcfg, ui);
    win.SetScene(wcfg_scene);
    auto batch = win.GenerateBatch(state);
    ASSERT_FALSE(batch.commands.empty());
    EXPECT_NEAR(batch.commands[0].font_size_px / 80.0f, preview_row_ratio, 0.0001f);

    wcfg_scene.elements[0].rect[2] = 0.25f;  // container width = 400px -> row_h = 40px
    VisualizationWindow win_small(wcfg, ui);
    win_small.SetScene(wcfg_scene);
    auto batch_small = win_small.GenerateBatch(state);
    ASSERT_FALSE(batch_small.commands.empty());
    EXPECT_NEAR(
        batch_small.commands[0].font_size_px / 40.0f, preview_row_ratio, 0.0001f);

    // 3. Player profile template in team_roster (horizontal, height = 0.3 * 900 = 270px)
    wcfg_scene.elements.clear();
    ElementConfig roster;
    roster.type = "team_roster";
    roster.orientation = "horizontal";
    roster.team_index = 0;
    roster.player_profile_template_id = 2;
    roster.rect = {0.0f, 0.0f, 1.0f, 0.3f};
    wcfg_scene.elements.push_back(roster);
    VisualizationWindow roster_win(wcfg, ui);
    roster_win.SetScene(wcfg_scene);
    auto roster_batch = roster_win.GenerateBatch(state);
    ASSERT_FALSE(roster_batch.commands.empty());
    EXPECT_NEAR(
        roster_batch.commands[0].font_size_px / 270.0f,
        80.0f / 800.0f,
        0.0001f);
}

TEST(VisualizationWindowTest, ComputesPaddingAndExtentsRects) {
    WindowConfig wcfg;
    SceneConfig wcfg_scene;
    wcfg_scene.id = 1;
    wcfg.id = 10;
    wcfg.rect = {0, 0, 1600, 900};
    UIConfig ui;

    ElementConfig el;
    el.type = "user_text";
    el.rect = {0.1f, 0.2f, 0.3f, 0.4f};
    el.padding = {0.01f, 0.02f, 0.03f, 0.04f};
    el.margin = {0.05f, 0.06f, 0.07f, 0.08f};
    wcfg_scene.elements.push_back(el);

    VisualizationWindow win(wcfg, ui);
    win.SetScene(wcfg_scene);
    const float win_h = 900.0f;
    const float unit_w = win_h * 16.0f / 9.0f;  // 1600.0f

    const auto content_px = win.RelativeToPixelRect(el.rect);
    EXPECT_NEAR(content_px[0], 0.1f * unit_w, 0.01f);
    EXPECT_NEAR(content_px[1], 0.2f * win_h, 0.01f);
    EXPECT_NEAR(content_px[2], 0.3f * unit_w, 0.01f);
    EXPECT_NEAR(content_px[3], 0.4f * win_h, 0.01f);

    const auto pad_px = win.ComputePaddingPixelRect(el, content_px);
    EXPECT_NEAR(pad_px[0], (0.1f - 0.01f) * unit_w, 0.01f);
    EXPECT_NEAR(pad_px[1], (0.2f - 0.03f) * win_h, 0.01f);
    EXPECT_NEAR(pad_px[2], (0.3f + 0.01f + 0.02f) * unit_w, 0.01f);
    EXPECT_NEAR(pad_px[3], (0.4f + 0.03f + 0.04f) * win_h, 0.01f);

    const auto ext_px = win.ComputeExtentsPixelRect(el, content_px);
    EXPECT_NEAR(ext_px[0], (0.1f - 0.01f - 0.05f) * unit_w, 0.01f);
    EXPECT_NEAR(ext_px[1], (0.2f - 0.03f - 0.07f) * win_h, 0.01f);
    EXPECT_NEAR(ext_px[2], (0.3f + 0.03f + 0.11f) * unit_w, 0.01f);
    EXPECT_NEAR(ext_px[3], (0.4f + 0.07f + 0.15f) * win_h, 0.01f);
}

TEST(VisualizationWindowTest, BackgroundRendersInPaddingAreaNotMarginArea) {
    WindowConfig wcfg;
    SceneConfig wcfg_scene;
    wcfg_scene.id = 1;
    wcfg.id = 11;
    wcfg.rect = {0, 0, 1600, 900};
    UIConfig ui;

    ElementConfig el;
    el.type = "user_text";
    el.text = "Padded Element";
    el.rect = {0.2f, 0.2f, 0.4f, 0.2f};
    el.padding = {0.02f, 0.02f, 0.01f, 0.01f};
    el.margin = {0.05f, 0.05f, 0.03f, 0.03f};
    el.background.enabled = true;
    el.background.color = "#334455";
    wcfg_scene.elements.push_back(el);

    VisualizationWindow win(wcfg, ui);
    win.SetScene(wcfg_scene);
    auto state = MockGameState::CreateMockSM5State();
    auto batch = win.GenerateBatch(state);

    const auto content_px = win.RelativeToPixelRect(el.rect);
    const auto pad_px = win.ComputePaddingPixelRect(el, content_px);
    const auto ext_px = win.ComputeExtentsPixelRect(el, content_px);

    ASSERT_GE(batch.commands.size(), 2u);
    EXPECT_EQ(batch.commands[0].type, RenderCommand::Type::SolidQuad);
    // Background matches padding area exactly
    EXPECT_NEAR(batch.commands[0].pixel_rect[0], pad_px[0], 0.1f);
    EXPECT_NEAR(batch.commands[0].pixel_rect[1], pad_px[1], 0.1f);
    EXPECT_NEAR(batch.commands[0].pixel_rect[2], pad_px[2], 0.1f);
    EXPECT_NEAR(batch.commands[0].pixel_rect[3], pad_px[3], 0.1f);

    // Background does NOT match margin area
    EXPECT_NE(batch.commands[0].pixel_rect[0], ext_px[0]);
    EXPECT_NE(batch.commands[0].pixel_rect[2], ext_px[2]);

    // Content text matches content rect
    EXPECT_EQ(batch.commands[1].type, RenderCommand::Type::Text);
    EXPECT_NEAR(batch.commands[1].pixel_rect[0], content_px[0], 0.1f);
    EXPECT_NEAR(batch.commands[1].pixel_rect[1], content_px[1], 0.1f);
    EXPECT_NEAR(batch.commands[1].pixel_rect[2], content_px[2], 0.1f);
    EXPECT_NEAR(batch.commands[1].pixel_rect[3], content_px[3], 0.1f);
}

TEST(VisualizationWindowTest, SelectionHighlightOutlinesTotalExtents) {
    WindowConfig wcfg;
    SceneConfig wcfg_scene;
    wcfg_scene.id = 1;
    wcfg.id = 12;
    wcfg.rect = {0, 0, 1600, 900};
    UIConfig ui;

    ElementConfig el;
    el.type = "user_text";
    el.text = "Selected Element";
    el.rect = {0.2f, 0.2f, 0.4f, 0.2f};
    el.padding = {0.02f, 0.02f, 0.01f, 0.01f};
    el.margin = {0.05f, 0.05f, 0.03f, 0.03f};
    wcfg_scene.elements.push_back(el);

    VisualizationWindow win(wcfg, ui);
    win.SetScene(wcfg_scene);
    auto state = MockGameState::CreateMockSM5State();
    auto batch = win.GenerateBatch(state, 0, 0);

    const auto content_px = win.RelativeToPixelRect(el.rect);
    const auto ext_px = win.ComputeExtentsPixelRect(el, content_px);

    ASSERT_GE(batch.commands.size(), 5u);
    const auto& top_border = batch.commands[batch.commands.size() - 5];
    EXPECT_NEAR(top_border.pixel_rect[0], ext_px[0] - 2.0f, 0.1f);
    EXPECT_NEAR(top_border.pixel_rect[1], ext_px[1] - 2.0f, 0.1f);
    EXPECT_NEAR(top_border.pixel_rect[2], ext_px[2] + 4.0f, 0.1f);
}

TEST(VisualizationWindowTest, PlayerProfileEliminationImageOnlyWhenEliminated) {
    UIConfig ui;

    TemplateConfig tmpl;
    tmpl.id = 50;
    tmpl.name = "ElimTestProfile";
    tmpl.type = "player_profile";
    tmpl.aspect_ratio = {1.0f, 1.0f};

    ElementConfig elim_el;
    elim_el.type = "elimination_image";
    elim_el.image_file = "assets/custom_x.png";
    elim_el.rect = {0.0f, 0.0f, 1.0f, 1.0f};
    tmpl.elements.push_back(elim_el);

    ui.templates.push_back(tmpl);

    WindowConfig wcfg;
    SceneConfig wcfg_scene;
    wcfg_scene.id = 1;
    wcfg.id = 50;
    wcfg.rect = {0, 0, 1600, 800};

    ElementConfig roster;
    roster.type = "team_roster";
    roster.rect = {0.1f, 0.1f, 0.4f, 0.8f};
    roster.team_index = 0;
    roster.player_profile_template_id = 50;
    wcfg_scene.elements.push_back(roster);

    VisualizationWindow win(wcfg, ui);
    win.SetScene(wcfg_scene);

    // Active players (lives > 0)
    auto state = MockGameState::CreateMockSM5State();
    for (auto& [pid, p] : state.players) {
        p.lives = 10;
        p.state = 0; // Up
    }

    auto batch_up = win.GenerateBatch(state, 1000);
    bool has_elim_img_up = false;
    for (const auto& cmd : batch_up.commands) {
        if (cmd.type == RenderCommand::Type::TexturedQuad &&
            cmd.texture_asset == "assets/custom_x.png") {
            has_elim_img_up = true;
        }
    }
    EXPECT_FALSE(has_elim_img_up);

    // Eliminate player 11 (lives = 0, state = 4)
    state.players[11].lives = 0;
    state.players[11].state = 4;

    auto batch_elim = win.GenerateBatch(state, 1000);
    bool has_elim_img_elim = false;
    for (const auto& cmd : batch_elim.commands) {
        if (cmd.type == RenderCommand::Type::TexturedQuad &&
            cmd.texture_asset == "assets/custom_x.png") {
            has_elim_img_elim = true;
        }
    }
    EXPECT_TRUE(has_elim_img_elim);
}

TEST(VisualizationWindowTest, PlayerProfileDimWhileDownHierarchical) {
    UIConfig ui;

    TemplateConfig tmpl;
    tmpl.id = 51;
    tmpl.name = "DimTestProfile";
    tmpl.type = "player_profile";
    tmpl.aspect_ratio = {1.0f, 1.0f};
    tmpl.dim_while_down = 0.5f;

    ElementConfig pic_el;
    pic_el.type = "user_image";
    pic_el.image_file = "assets/ball.png";
    pic_el.rect = {0.0f, 0.0f, 0.5f, 0.5f};
    pic_el.dim_while_down = 0.5f; // Hierarchical: 0.5 * 0.5 = 0.25 brightness
    tmpl.elements.push_back(pic_el);

    ui.templates.push_back(tmpl);

    WindowConfig wcfg;
    SceneConfig wcfg_scene;
    wcfg_scene.id = 1;
    wcfg.id = 51;
    wcfg.rect = {0, 0, 1600, 800};

    ElementConfig roster;
    roster.type = "team_roster";
    roster.rect = {0.1f, 0.1f, 0.4f, 0.8f};
    roster.team_index = 0;
    roster.player_profile_template_id = 51;
    wcfg_scene.elements.push_back(roster);

    VisualizationWindow win(wcfg, ui);
    win.SetScene(wcfg_scene);

    // All players Up: brightness = 1.0
    auto state = MockGameState::CreateMockSM5State();
    for (int pid : {11, 12, 13, 14, 15}) {
        state.players[pid].lives = 10;
        state.players[pid].hitpoints = 1;
        state.players[pid].state = 0; // Up
    }

    auto batch_up = win.GenerateBatch(state, 1000);
    int up_count = 0;
    for (const auto& cmd : batch_up.commands) {
        if (cmd.type == RenderCommand::Type::TexturedQuad &&
            cmd.texture_asset == "assets/ball.png") {
            EXPECT_FLOAT_EQ(cmd.color_rgba[0], 1.0f);
            EXPECT_FLOAT_EQ(cmd.color_rgba[1], 1.0f);
            EXPECT_FLOAT_EQ(cmd.color_rgba[2], 1.0f);
            ++up_count;
        }
    }
    EXPECT_GT(up_count, 0);

    // Player 11 Down (state = 3): brightness = (1 - 0.5) * (1 - 0.5) = 0.25
    state.players[11].state = 3; // Down
    auto batch_down = win.GenerateBatch(state, 1000);
    bool found_dimmed_quad = false;
    for (const auto& cmd : batch_down.commands) {
        if (cmd.type == RenderCommand::Type::TexturedQuad &&
            cmd.texture_asset == "assets/ball.png") {
            if (std::abs(cmd.color_rgba[0] - 0.25f) < 0.01f) {
                found_dimmed_quad = true;
            }
        }
    }
    EXPECT_TRUE(found_dimmed_quad);
}

TEST(VisualizationWindowTest, PlayerProfileShakeOnDownHierarchical) {
    UIConfig ui;

    TemplateConfig tmpl;
    tmpl.id = 52;
    tmpl.name = "ShakeTestProfile";
    tmpl.type = "player_profile";
    tmpl.aspect_ratio = {1.0f, 1.0f};
    tmpl.shake_on_down.duration = 1.0f;
    tmpl.shake_on_down.strength = 10.0f;

    ElementConfig pic_el;
    pic_el.type = "user_image";
    pic_el.image_file = "assets/ball.png";
    pic_el.rect = {0.0f, 0.0f, 0.5f, 0.5f};
    pic_el.shake_on_down.duration = 1.0f;
    pic_el.shake_on_down.strength = 5.0f;
    tmpl.elements.push_back(pic_el);

    ui.templates.push_back(tmpl);

    WindowConfig wcfg;
    SceneConfig wcfg_scene;
    wcfg_scene.id = 1;
    wcfg.id = 52;
    wcfg.rect = {0, 0, 1600, 800};

    ElementConfig roster;
    roster.type = "team_roster";
    roster.rect = {0.1f, 0.1f, 0.4f, 0.8f};
    roster.team_index = 0;
    roster.player_profile_template_id = 52;
    wcfg_scene.elements.push_back(roster);

    VisualizationWindow win(wcfg, ui);
    win.SetScene(wcfg_scene);

    // Player Up: no shake translation
    auto state = MockGameState::CreateMockSM5State();
    for (int pid : {11, 12, 13, 14, 15}) {
        state.players[pid].lives = 10;
        state.players[pid].hitpoints = 1;
        state.players[pid].state = 0; // Up
    }

    auto batch_up = win.GenerateBatch(state, 1000);
    float base_x = 0.0f;
    for (const auto& cmd : batch_up.commands) {
        if (cmd.type == RenderCommand::Type::TexturedQuad &&
            cmd.texture_asset == "assets/ball.png") {
            base_x = cmd.pixel_rect[0];
            break;
        }
    }

    // Player Down (state = 2 / Resettable): triggers shake
    state.players[11].state = 2;
    auto batch_down = win.GenerateBatch(state, 1100);
    for (const auto& cmd : batch_down.commands) {
        if (cmd.type == RenderCommand::Type::TexturedQuad &&
            cmd.texture_asset == "assets/ball.png") {
            // Max combined shake is 10.0 + 5.0 = 15.0 px
            EXPECT_LE(std::abs(cmd.pixel_rect[0] - base_x), 15.01f);
        }
    }
}

TEST(VisualizationWindowTest, ScorecardRowRendersPlayerProfilePicture) {
    UIConfig ui;
    TemplateConfig row_tmpl;
    row_tmpl.id = 10;
    row_tmpl.type = "scorecard_row";
    row_tmpl.aspect_ratio = {16.0f, 1.0f};

    ElementConfig pic_el;
    pic_el.type = "player_profile_picture";
    pic_el.rect = {0.0f, 0.0f, 0.1f, 1.0f};
    pic_el.fit = "crop";
    row_tmpl.elements.push_back(pic_el);
    ui.templates.push_back(row_tmpl);

    WindowConfig wcfg;
    SceneConfig wcfg_scene;
    wcfg_scene.id = 1;
    wcfg.id = 1;
    wcfg.rect = {0, 0, 1000, 1000};
    ElementConfig sc_el;
    sc_el.type = "team_scorecard";
    sc_el.team_index = 0;
    sc_el.row_template_id = 10;
    sc_el.add_totals = true;
    sc_el.rect = {0.0f, 0.0f, 0.5f, 0.5f};
    wcfg_scene.elements.push_back(sc_el);

    GameStateSnapshot state;
    TeamSnapshot team;
    team.id = 1;
    team.rgb = "#ff0000";
    team.dummy_player_id = 99;
    team.player_ids = {1, 2};
    state.teams[1] = team;
    state.team_rankings = {1};
    state.player_rankings_by_team[1] = {1, 2};

    PlayerSnapshot p1;
    p1.id = 1;
    p1.name = "Alpha";
    p1.team_id = 1;
    p1.picture_url = "https://example.com/alpha.png";
    state.players[1] = p1;

    PlayerSnapshot p2;
    p2.id = 2;
    p2.name = "Bravo";
    p2.team_id = 1;
    p2.picture_url = "";
    state.players[2] = p2;

    PlayerSnapshot dummy;
    dummy.id = 99;
    dummy.is_dummy = true;
    dummy.team_id = 1;
    state.players[99] = dummy;

    VisualizationWindow win(wcfg, ui);
    win.SetScene(wcfg_scene);
    auto batch = win.GenerateBatch(state);

    std::vector<std::string> pics;
    for (const auto& cmd : batch.commands) {
        if (cmd.type == RenderCommand::Type::TexturedQuad) {
            pics.push_back(cmd.texture_asset);
            EXPECT_EQ(cmd.fit, "crop");
        }
    }
    // 2 real players get pictures (alpha.png and default); dummy totals row is skipped.
    ASSERT_EQ(pics.size(), 2u);
    EXPECT_EQ(pics[0], "https://example.com/alpha.png");
    EXPECT_EQ(pics[1], "assets/default_player.png");
}

TEST(VisualizationWindowTest, ScorecardRowRendersTeamLogo) {
    UIConfig ui;
    TemplateConfig row_tmpl;
    row_tmpl.id = 11;
    row_tmpl.type = "scorecard_row";
    row_tmpl.aspect_ratio = {16.0f, 1.0f};

    ElementConfig logo_el;
    logo_el.type = "team_logo";
    logo_el.rect = {0.0f, 0.0f, 0.1f, 1.0f};
    logo_el.fit = "scale";
    logo_el.image_file = "assets/custom_fallback.png";
    row_tmpl.elements.push_back(logo_el);
    ui.templates.push_back(row_tmpl);

    WindowConfig wcfg;
    SceneConfig wcfg_scene;
    wcfg_scene.id = 1;
    wcfg.id = 2;
    wcfg.rect = {0, 0, 1000, 1000};
    ElementConfig sc_el;
    sc_el.type = "team_scorecard";
    sc_el.team_index = 0;
    sc_el.row_template_id = 11;
    sc_el.add_totals = true;
    sc_el.rect = {0.0f, 0.0f, 0.5f, 0.5f};
    wcfg_scene.elements.push_back(sc_el);

    GameStateSnapshot state;
    TeamSnapshot team;
    team.id = 1;
    team.rgb = "#ff0000";
    team.dummy_player_id = 99;
    team.player_ids = {1, 2};
    state.teams[1] = team;
    state.team_rankings = {1};
    state.player_rankings_by_team[1] = {1, 2};

    PlayerSnapshot p1;
    p1.id = 1;
    p1.name = "Alpha";
    p1.team_id = 1;
    p1.team_logo_url = "https://example.com/team_alpha.png";
    state.players[1] = p1;

    PlayerSnapshot p2;
    p2.id = 2;
    p2.name = "Bravo";
    p2.team_id = 1;
    p2.team_logo_url = "";
    state.players[2] = p2;

    PlayerSnapshot dummy;
    dummy.id = 99;
    dummy.is_dummy = true;
    dummy.team_id = 1;
    state.players[99] = dummy;

    VisualizationWindow win(wcfg, ui);
    win.SetScene(wcfg_scene);
    auto batch = win.GenerateBatch(state);

    std::vector<std::string> logos;
    for (const auto& cmd : batch.commands) {
        if (cmd.type == RenderCommand::Type::TexturedQuad) {
            logos.push_back(cmd.texture_asset);
            EXPECT_EQ(cmd.fit, "scale");
        }
    }
    ASSERT_EQ(logos.size(), 2u);
    EXPECT_EQ(logos[0], "https://example.com/team_alpha.png");
    EXPECT_EQ(logos[1], "assets/custom_fallback.png");
}

TEST(VisualizationWindowTest, ScorecardRowRespectsZPositionAndOpacity) {
    UIConfig ui;
    TemplateConfig row_tmpl;
    row_tmpl.id = 12;
    row_tmpl.type = "scorecard_row";
    row_tmpl.aspect_ratio = {16.0f, 1.0f};

    // Place player_profile_picture (z=1, opacity=1.0) BEFORE team_logo (z=0, opacity=0.4)
    ElementConfig pic_el;
    pic_el.type = "player_profile_picture";
    pic_el.rect = {0.0f, 0.0f, 0.1f, 1.0f};
    pic_el.z_position = 1;
    pic_el.opacity = 1.0f;
    row_tmpl.elements.push_back(pic_el);

    ElementConfig logo_el;
    logo_el.type = "team_logo";
    logo_el.rect = {0.0f, 0.0f, 0.1f, 1.0f};
    logo_el.z_position = 0;
    logo_el.opacity = 0.4f;
    row_tmpl.elements.push_back(logo_el);
    ui.templates.push_back(row_tmpl);

    WindowConfig wcfg;
    SceneConfig wcfg_scene;
    wcfg_scene.id = 1;
    wcfg.id = 3;
    wcfg.rect = {0, 0, 1000, 1000};
    ElementConfig sc_el;
    sc_el.type = "team_scorecard";
    sc_el.team_index = 0;
    sc_el.row_template_id = 12;
    sc_el.rect = {0.0f, 0.0f, 0.5f, 0.5f};
    wcfg_scene.elements.push_back(sc_el);

    GameStateSnapshot state;
    TeamSnapshot team;
    team.id = 1;
    team.rgb = "#ff0000";
    team.player_ids = {1};
    state.teams[1] = team;
    state.team_rankings = {1};
    state.player_rankings_by_team[1] = {1};

    PlayerSnapshot p1;
    p1.id = 1;
    p1.name = "Alpha";
    p1.team_id = 1;
    p1.picture_url = "https://example.com/alpha.png";
    p1.team_logo_url = "https://example.com/team_alpha.png";
    state.players[1] = p1;

    VisualizationWindow win(wcfg, ui);
    win.SetScene(wcfg_scene);
    auto batch = win.GenerateBatch(state);

    std::vector<RenderCommand> quads;
    for (const auto& cmd : batch.commands) {
        if (cmd.type == RenderCommand::Type::TexturedQuad) {
            quads.push_back(cmd);
        }
    }
    // team_logo (z=0, opacity=0.4) must render first, then player_profile_picture (z=1, opacity=1.0)
    ASSERT_EQ(quads.size(), 2u);
    EXPECT_EQ(quads[0].texture_asset, "https://example.com/team_alpha.png");
    EXPECT_FLOAT_EQ(quads[0].opacity, 0.4f);
    EXPECT_EQ(quads[1].texture_asset, "https://example.com/alpha.png");
    EXPECT_FLOAT_EQ(quads[1].opacity, 1.0f);
}

TEST(VisualizationWindowTest, PlayerProfileRespectsZPositionAndOpacity) {
    UIConfig ui;
    TemplateConfig prof_tmpl;
    prof_tmpl.id = 13;
    prof_tmpl.type = "player_profile";
    prof_tmpl.aspect_ratio = {1.0f, 1.0f};

    ElementConfig pic_el;
    pic_el.type = "player_profile_picture";
    pic_el.rect = {0.0f, 0.0f, 1.0f, 1.0f};
    pic_el.z_position = 1;
    pic_el.opacity = 1.0f;
    prof_tmpl.elements.push_back(pic_el);

    ElementConfig logo_el;
    logo_el.type = "team_logo";
    logo_el.rect = {0.0f, 0.0f, 1.0f, 1.0f};
    logo_el.z_position = 0;
    logo_el.opacity = 0.4f;
    prof_tmpl.elements.push_back(logo_el);
    ui.templates.push_back(prof_tmpl);

    WindowConfig wcfg;
    SceneConfig wcfg_scene;
    wcfg_scene.id = 1;
    wcfg.id = 4;
    wcfg.rect = {0, 0, 1000, 1000};
    ElementConfig roster;
    roster.type = "team_roster";
    roster.team_index = 0;
    roster.player_profile_template_id = 13;
    roster.rect = {0.0f, 0.0f, 0.5f, 0.5f};
    wcfg_scene.elements.push_back(roster);

    GameStateSnapshot state;
    TeamSnapshot team;
    team.id = 1;
    team.rgb = "#ff0000";
    team.player_ids = {1};
    state.teams[1] = team;
    state.team_rankings = {1};
    state.player_rankings_by_team[1] = {1};

    PlayerSnapshot p1;
    p1.id = 1;
    p1.name = "Alpha";
    p1.team_id = 1;
    p1.picture_url = "https://example.com/alpha.png";
    p1.team_logo_url = "https://example.com/team_alpha.png";
    state.players[1] = p1;

    VisualizationWindow win(wcfg, ui);
    win.SetScene(wcfg_scene);
    auto batch = win.GenerateBatch(state);

    std::vector<RenderCommand> quads;
    for (const auto& cmd : batch.commands) {
        if (cmd.type == RenderCommand::Type::TexturedQuad) {
            quads.push_back(cmd);
        }
    }
    ASSERT_EQ(quads.size(), 2u);
    EXPECT_EQ(quads[0].texture_asset, "https://example.com/team_alpha.png");
    EXPECT_FLOAT_EQ(quads[0].opacity, 0.4f);
    EXPECT_EQ(quads[1].texture_asset, "https://example.com/alpha.png");
    EXPECT_FLOAT_EQ(quads[1].opacity, 1.0f);
}

TEST(VisualizationWindowTest, TopLevelTeamLogoResolvesSelectedTeam) {
    UIConfig ui;
    WindowConfig wcfg;
    SceneConfig wcfg_scene;
    wcfg_scene.id = 1;
    wcfg.id = 80;
    wcfg.rect = {0, 0, 1000, 1000};

    ElementConfig logo0;
    logo0.type = "team_logo";
    logo0.team_index = 0;
    logo0.rect = {0.0f, 0.0f, 0.2f, 0.2f};
    logo0.fit = "scale";
    logo0.opacity = 0.75f;
    logo0.tint_team_color = 0.5f;
    wcfg_scene.elements.push_back(logo0);

    ElementConfig logo1;
    logo1.type = "team_logo";
    logo1.team_index = 1;
    logo1.rect = {0.3f, 0.0f, 0.2f, 0.2f};
    wcfg_scene.elements.push_back(logo1);

    ElementConfig logo_default;
    logo_default.type = "team_logo";
    logo_default.team_index = -1;
    logo_default.rect = {0.6f, 0.0f, 0.2f, 0.2f};
    wcfg_scene.elements.push_back(logo_default);

    ElementConfig logo_missing;
    logo_missing.type = "team_logo";
    logo_missing.team_index = 2;  // out of range -> fallback image_file
    logo_missing.image_file = "assets/custom_team_fallback.png";
    logo_missing.rect = {0.8f, 0.0f, 0.2f, 0.2f};
    wcfg_scene.elements.push_back(logo_missing);

    GameStateSnapshot state;
    state.teams[1] = TeamSnapshot{1, "Red", "#ff0000", 100, 0, {11}};
    state.teams[2] = TeamSnapshot{2, "Blue", "#0000ff", 200, 0, {21}};

    PlayerSnapshot p1;
    p1.id = 11;
    p1.name = "Alpha";
    p1.team_id = 1;
    p1.team_logo_url = "https://example.com/red_logo.png";
    state.players[11] = p1;

    PlayerSnapshot p2;
    p2.id = 21;
    p2.name = "Beta";
    p2.team_id = 2;
    p2.team_logo_url = "https://example.com/blue_logo.png";
    state.players[21] = p2;

    VisualizationWindow win(wcfg, ui);
    win.SetScene(wcfg_scene);
    auto batch = win.GenerateBatch(state);
    ASSERT_EQ(batch.commands.size(), 4u);

    // team_index 0 -> Red team logo + tint
    EXPECT_EQ(batch.commands[0].texture_asset, "https://example.com/red_logo.png");
    EXPECT_EQ(batch.commands[0].fit, "scale");
    EXPECT_FLOAT_EQ(batch.commands[0].opacity, 0.75f);
    EXPECT_FLOAT_EQ(batch.commands[0].color_rgba[0], 1.0f);
    EXPECT_FLOAT_EQ(batch.commands[0].color_rgba[1], 0.5f);
    EXPECT_FLOAT_EQ(batch.commands[0].color_rgba[2], 0.5f);

    // team_index 1 -> Blue team logo
    EXPECT_EQ(batch.commands[1].texture_asset, "https://example.com/blue_logo.png");

    // team_index -1 -> defaults to first team (Red), matching team_scorecard
    EXPECT_EQ(batch.commands[2].texture_asset, "https://example.com/red_logo.png");

    // team_index 2 (out of range) -> falls back to configured image_file
    EXPECT_EQ(batch.commands[3].texture_asset, "assets/custom_team_fallback.png");
}

TEST(VisualizationWindowTest, FeedElementEmitsFeedRenderCommand) {
    UIConfig ui;
    WindowConfig wcfg;
    SceneConfig wcfg_scene;
    wcfg_scene.id = 1;
    wcfg.id = 1;
    wcfg.rect = {0, 0, 1000, 1000};

    ElementConfig feed_el;
    feed_el.type = "feed";
    feed_el.feed_name = "Cam 1";
    feed_el.feed_container_name = "ArenaView";
    feed_el.fit = "scale";
    feed_el.opacity = 0.9f;
    feed_el.rect = {0.1f, 0.2f, 0.5f, 0.4f};
    wcfg_scene.elements.push_back(feed_el);

    GameStateSnapshot state;
    VisualizationWindow win(wcfg, ui);
    win.SetScene(wcfg_scene);
    auto batch = win.GenerateBatch(state);

    ASSERT_EQ(batch.commands.size(), 1u);
    const auto& cmd = batch.commands[0];
    EXPECT_EQ(cmd.type, RenderCommand::Type::TexturedQuad);
    EXPECT_TRUE(cmd.is_feed);
    EXPECT_EQ(cmd.texture_asset, "Cam 1");
    EXPECT_EQ(cmd.fit, "scale");
    EXPECT_FLOAT_EQ(cmd.opacity, 0.9f);
}

TEST(VisualizationWindowTest, ElementBorderEmitsCommandBetweenPaddingAndMargin) {
    UIConfig ui;
    WindowConfig wcfg;
    SceneConfig wcfg_scene;
    wcfg_scene.id = 1;
    wcfg.id = 1;
    // unit_w = 1000 * 16 / 9, ref_h = 1000
    wcfg.rect = {0, 0, 1600, 1000};

    ElementConfig el;
    el.type = "user_text";
    el.text = "Test";
    el.rect = {0.1f, 0.2f, 0.3f, 0.2f};
    el.padding = {0.01f, 0.02f, 0.03f, 0.04f};
    el.margin = {0.05f, 0.05f, 0.05f, 0.05f};
    el.border.color = "#ff0000";
    el.border.thickness = 0.01f;
    el.border.hardness = 0.35f;
    el.border.roundness = 0.02f;
    wcfg_scene.elements.push_back(el);

    GameStateSnapshot state;
    VisualizationWindow win(wcfg, ui);
    win.SetScene(wcfg_scene);
    auto batch = win.GenerateBatch(state);

    const RenderCommand* border_cmd = nullptr;
    for (const auto& cmd : batch.commands) {
        if (cmd.type == RenderCommand::Type::Border) {
            border_cmd = &cmd;
            break;
        }
    }
    ASSERT_NE(border_cmd, nullptr);

    const float unit_w = 1000.0f * 16.0f / 9.0f;
    const float expected_x = 0.1f * unit_w - 0.01f * unit_w;
    const float expected_y = 0.2f * 1000.0f - 0.03f * 1000.0f;
    const float expected_w = 0.3f * unit_w + (0.01f + 0.02f) * unit_w;
    const float expected_h = 0.2f * 1000.0f + (0.03f + 0.04f) * 1000.0f;

    EXPECT_NEAR(border_cmd->pixel_rect[0], expected_x, 0.1f);
    EXPECT_NEAR(border_cmd->pixel_rect[1], expected_y, 0.1f);
    EXPECT_NEAR(border_cmd->pixel_rect[2], expected_w, 0.1f);
    EXPECT_NEAR(border_cmd->pixel_rect[3], expected_h, 0.1f);
    EXPECT_FLOAT_EQ(border_cmd->border_thickness_px, 10.0f);
    EXPECT_FLOAT_EQ(border_cmd->border_hardness, 0.35f);
    EXPECT_FLOAT_EQ(border_cmd->corner_radius, 20.0f);
    EXPECT_FLOAT_EQ(border_cmd->color_rgba[0], 1.0f);
    EXPECT_FLOAT_EQ(border_cmd->color_rgba[1], 0.0f);
    EXPECT_FLOAT_EQ(border_cmd->color_rgba[2], 0.0f);
    EXPECT_FLOAT_EQ(border_cmd->color_rgba[3], 1.0f);
}

TEST(VisualizationWindowTest, FeedWithoutSelectionStillEmitsCommandAndClipsToBorder) {
    UIConfig ui;
    WindowConfig wcfg;
    SceneConfig wcfg_scene;
    wcfg_scene.id = 1;
    wcfg.id = 1;
    wcfg.rect = {0, 0, 1600, 1000};

    ElementConfig feed_el;
    feed_el.type = "feed";
    feed_el.feed_name = "";
    feed_el.rect = {0.1f, 0.1f, 0.4f, 0.4f};
    feed_el.background.enabled = true;
    feed_el.background.color = "#224466";
    feed_el.background.corner_radius = 0.0f;
    feed_el.border.thickness = 0.01f;
    feed_el.border.roundness = 0.03f;
    wcfg_scene.elements.push_back(feed_el);

    GameStateSnapshot state;
    VisualizationWindow win(wcfg, ui);
    win.SetScene(wcfg_scene);
    auto batch = win.GenerateBatch(state);

    ASSERT_EQ(batch.commands.size(), 3u);
    EXPECT_EQ(batch.commands[0].type, RenderCommand::Type::SolidQuad);
    EXPECT_FLOAT_EQ(batch.commands[0].corner_radius, 30.0f);

    EXPECT_EQ(batch.commands[1].type, RenderCommand::Type::TexturedQuad);
    EXPECT_TRUE(batch.commands[1].is_feed);
    EXPECT_TRUE(batch.commands[1].texture_asset.empty());
    EXPECT_FLOAT_EQ(batch.commands[1].corner_radius, 30.0f);

    EXPECT_EQ(batch.commands[2].type, RenderCommand::Type::Border);
    EXPECT_FLOAT_EQ(batch.commands[2].corner_radius, 30.0f);
}

TEST(VisualizationWindowTest, TeamIndexIsZeroBasedAndStableAcrossRankings) {
    UIConfig ui;
    TemplateConfig row_tmpl;
    row_tmpl.id = 1;
    row_tmpl.type = "scorecard_row";
    row_tmpl.aspect_ratio = {16.0f, 0.9f};
    ElementConfig p_name;
    p_name.type = "player_name";
    p_name.rect = {0.0f, 0.0f, 1.0f, 1.0f};
    row_tmpl.elements.push_back(p_name);
    ui.templates.push_back(row_tmpl);

    auto state = MockGameState::CreateMockSM5State();
    // Flip rankings so Earth (team_id=2) is ranked #1 and Fire (team_id=1) is #2.
    state.team_rankings = {2, 1};

    auto render_for_index = [&](int idx) {
        WindowConfig wcfg;
    SceneConfig wcfg_scene;
    wcfg_scene.id = 1;
        wcfg.id = 1;
        wcfg.rect = {0, 0, 1000, 1000};
        ElementConfig sc;
        sc.type = "team_scorecard";
        sc.team_index = idx;
        sc.row_template_id = 1;
        sc.rect = {0.0f, 0.0f, 1.0f, 1.0f};
        wcfg_scene.elements.push_back(sc);
        VisualizationWindow win(wcfg, ui);
    win.SetScene(wcfg_scene);
        return win.GenerateBatch(state);
    };

    // Index 0 always selects Fire (team_id=1, first player AlphaCommander)
    auto batch0 = render_for_index(0);
    ASSERT_FALSE(batch0.commands.empty());
    EXPECT_EQ(batch0.commands[0].text, "AlphaCommander");

    // Index 1 always selects Earth (team_id=2, first player TerraCommander)
    auto batch1 = render_for_index(1);
    ASSERT_FALSE(batch1.commands.empty());
    EXPECT_EQ(batch1.commands[0].text, "TerraCommander");

    // Out-of-range index 2 renders nothing
    auto batch2 = render_for_index(2);
    EXPECT_TRUE(batch2.commands.empty());
}

TEST(VisualizationWindowTest, TemplateRendersBackgroundBorderPaddingAndMargin) {
    UIConfig ui;
    TemplateConfig row_tmpl;
    row_tmpl.id = 1;
    row_tmpl.type = "scorecard_row";
    row_tmpl.aspect_ratio = {1600.0f, 90.0f}; // 1600x90 on 1600x900
    row_tmpl.padding = {0.1f, 0.1f, 0.1f, 0.1f};
    row_tmpl.margin = {0.0f, 0.0f, 0.1f, 0.1f};
    row_tmpl.background.enabled = true;
    row_tmpl.background.color = "#112233";
    row_tmpl.border.color = "#ff0000";
    row_tmpl.border.thickness = 0.01f;

    ElementConfig p_name;
    p_name.type = "player_name";
    p_name.rect = {0.0f, 0.0f, 1.0f, 1.0f};
    row_tmpl.elements.push_back(p_name);
    ui.templates.push_back(row_tmpl);

    WindowConfig wcfg;
    SceneConfig wcfg_scene;
    wcfg_scene.id = 1;
    wcfg.id = 1;
    wcfg.rect = {0, 0, 1600, 900};

    ElementConfig sc;
    sc.type = "team_scorecard";
    sc.team_index = 0;
    sc.row_template_id = 1;
    sc.rect = {0.0f, 0.0f, 1.0f, 1.0f};
    wcfg_scene.elements.push_back(sc);

    VisualizationWindow win(wcfg, ui);
    win.SetScene(wcfg_scene);
    auto state = MockGameState::CreateMockSM5State();
    auto batch = win.GenerateBatch(state);

    // 5 players * (1 bg SolidQuad + 1 text + 1 border) = 15 commands
    ASSERT_EQ(batch.commands.size(), 15u);
    EXPECT_EQ(batch.commands[0].type, RenderCommand::Type::SolidQuad);
    EXPECT_EQ(batch.commands[1].type, RenderCommand::Type::Text);
    EXPECT_EQ(batch.commands[2].type, RenderCommand::Type::Border);

    // Row height = 0.1 * 900 = 90px; margin.up = 0.1 * 90 = 9px;
    // padding.up = 0.1 * 90 = 9px => bg starts at y = 9 - 9 = 0, h = 90 + 18 = 108
    EXPECT_FLOAT_EQ(batch.commands[0].pixel_rect[1], 0.0f);
    EXPECT_FLOAT_EQ(batch.commands[0].pixel_rect[3], 108.0f);
    EXPECT_FLOAT_EQ(batch.commands[1].pixel_rect[1], 9.0f);
    EXPECT_FLOAT_EQ(batch.commands[2].pixel_rect[1], 0.0f);
    EXPECT_FLOAT_EQ(batch.commands[2].pixel_rect[3], 108.0f);
}

TEST(VisualizationWindowTest, ScorecardRowTemplateSolidBackgroundTintsTeamColor) {
    UIConfig ui;
    TemplateConfig row_tmpl;
    row_tmpl.id = 1;
    row_tmpl.type = "scorecard_row";
    row_tmpl.aspect_ratio = {16.0f, 1.8f};
    row_tmpl.background.enabled = true;
    row_tmpl.background.color = "#ffffff";
    row_tmpl.background.tint_team_color = 1.0f;

    ElementConfig p_name;
    p_name.type = "player_name";
    p_name.rect = {0.0f, 0.0f, 1.0f, 1.0f};
    row_tmpl.elements.push_back(p_name);
    ui.templates.push_back(row_tmpl);

    WindowConfig wcfg;
    SceneConfig wcfg_scene;
    wcfg_scene.id = 1;
    wcfg.id = 1;
    wcfg.rect = {0, 0, 1600, 900};

    ElementConfig sc;
    sc.type = "team_scorecard";
    sc.team_index = 0; // Fire team (#FF5000)
    sc.row_template_id = 1;
    sc.rect = {0.0f, 0.0f, 1.0f, 1.0f};
    wcfg_scene.elements.push_back(sc);

    VisualizationWindow win(wcfg, ui);
    win.SetScene(wcfg_scene);
    auto state = MockGameState::CreateMockSM5State();
    auto batch = win.GenerateBatch(state);

    ASSERT_GE(batch.commands.size(), 2u);
    EXPECT_EQ(batch.commands[0].type, RenderCommand::Type::SolidQuad);
    EXPECT_FLOAT_EQ(batch.commands[0].color_rgba[0], 1.0f);
    EXPECT_NEAR(batch.commands[0].color_rgba[1], 80.0f / 255.0f, 0.01f);
    EXPECT_FLOAT_EQ(batch.commands[0].color_rgba[2], 0.0f);
}

TEST(VisualizationWindowTest, PlayerProfileCircleCounterAndDimWhileDown) {
    UIConfig ui;
    TemplateConfig prof_tmpl;
    prof_tmpl.id = 7;
    prof_tmpl.type = "player_profile";
    prof_tmpl.aspect_ratio = {1.0f, 1.0f};
    prof_tmpl.dim_while_down = 0.5f;

    ElementConfig sp_el;
    sp_el.type = "player_special_points";
    sp_el.render_mode = "circle";
    sp_el.rect = {0.0f, 0.0f, 0.8f, 0.4f};
    sp_el.font_size = 18.0f;
    prof_tmpl.elements.push_back(sp_el);
    ui.templates.push_back(prof_tmpl);

    WindowConfig wcfg;
    SceneConfig wcfg_scene;
    wcfg_scene.id = 1;
    wcfg.id = 1;
    wcfg.rect = {0, 0, 1600, 900};

    ElementConfig roster;
    roster.type = "team_roster";
    roster.team_index = 0;
    roster.player_profile_template_id = 7;
    roster.rect = {0.0f, 0.0f, 1.0f, 1.0f};
    wcfg_scene.elements.push_back(roster);

    GameStateSnapshot state;
    TeamSnapshot team;
    team.id = 1;
    team.rgb = "#ff0000";
    team.player_ids = {1};
    state.teams[1] = team;
    state.team_rankings = {1};
    state.player_rankings_by_team[1] = {1};

    PlayerSnapshot p;
    p.id = 1;
    p.name = "Alpha";
    p.team_id = 1;
    p.role = "Commander";
    p.lives = 10;
    p.special_points = 45;
    p.state = 3; // Down -> dim_while_down 0.5 applies
    state.players[1] = p;

    VisualizationWindow win(wcfg, ui);
    win.SetScene(wcfg_scene);
    auto batch = win.GenerateBatch(state);

    // 3 Arcs + 1 TexturedQuad + 1 Text = 5 commands
    ASSERT_EQ(batch.commands.size(), 5u);
    EXPECT_EQ(batch.commands[0].type, RenderCommand::Type::Arc);
    // Green (#4caf50 -> g=175/255) dimmed by 50%
    EXPECT_NEAR(batch.commands[0].color_rgba[1], (175.0f / 255.0f) * 0.5f, 0.02f);
    EXPECT_EQ(batch.commands[3].type, RenderCommand::Type::TexturedQuad);
    EXPECT_NEAR(batch.commands[3].color_rgba[0], 0.5f, 0.01f);
    EXPECT_EQ(batch.commands[4].type, RenderCommand::Type::Text);
    EXPECT_EQ(batch.commands[4].text, "45/99");
    EXPECT_EQ(batch.commands[4].hex_color, "#265828");
}

TEST(VisualizationWindowTest, TextBorderGlobalDefaultAndPerElementOverride) {
    UIConfig ui;
    ui.text_border_alpha = 0.6f;
    ui.text_border_size = 1.2f;

    WindowConfig wcfg;
    SceneConfig wcfg_scene;
    wcfg_scene.id = 1;
    wcfg.id = 1;
    wcfg.title = "TextBorder";
    wcfg.rect = {0, 0, 1280, 720};

    ElementConfig el_inherited;
    el_inherited.type = "user_text";
    el_inherited.text = "Inherited";
    wcfg_scene.elements.push_back(el_inherited);

    ElementConfig el_override;
    el_override.type = "user_text";
    el_override.text = "Overridden";
    el_override.text_border_alpha = 0.25f;
    el_override.text_border_size = 0.0f;
    wcfg_scene.elements.push_back(el_override);

    ElementConfig el_timer;
    el_timer.type = "game_timer";
    wcfg_scene.elements.push_back(el_timer);

    GameStateSnapshot state;
    VisualizationWindow win(wcfg, ui);
    win.SetScene(wcfg_scene);
    auto batch = win.GenerateBatch(state);

    ASSERT_EQ(batch.commands.size(), 3u);
    EXPECT_FLOAT_EQ(batch.commands[0].outline_alpha, 0.6f);
    EXPECT_FLOAT_EQ(batch.commands[0].outline_size_px, 1.2f);
    EXPECT_FLOAT_EQ(batch.commands[1].outline_alpha, 0.25f);
    EXPECT_FLOAT_EQ(batch.commands[1].outline_size_px, 0.0f);
    EXPECT_FLOAT_EQ(batch.commands[2].outline_alpha, 0.6f);
    EXPECT_FLOAT_EQ(batch.commands[2].outline_size_px, 1.2f);
}

TEST(VisualizationWindowTest, TeamPointDiffElementBehavior) {
    UIConfig ui;
    WindowConfig wcfg;
    SceneConfig wcfg_scene;
    wcfg_scene.id = 1;
    wcfg.id = 1;
    wcfg.rect = {0, 0, 1280, 720};

    ElementConfig diff_el;
    diff_el.type = "team_point_diff";
    diff_el.rect = {0.4f, 0.05f, 0.2f, 0.1f};
    wcfg_scene.elements.push_back(diff_el);

    VisualizationWindow win(wcfg, ui);
    win.SetScene(wcfg_scene);

    GameStateSnapshot state;
    state.teams[1] = TeamSnapshot{1, "Red", "#ff0000", 5000, 0, {}};
    state.teams[2] = TeamSnapshot{2, "Blue", "#0000ff", 5000, 0, {}};

    // Tied (diff == 0) -> nothing shown
    auto tied_batch = win.GenerateBatch(state);
    EXPECT_TRUE(tied_batch.commands.empty());

    // Team 2 ahead -> shows "1500" in Blue (#0000ff)
    state.teams[2].score = 6500;
    auto blue_batch = win.GenerateBatch(state);
    ASSERT_EQ(blue_batch.commands.size(), 1u);
    EXPECT_EQ(blue_batch.commands[0].type, RenderCommand::Type::Text);
    EXPECT_EQ(blue_batch.commands[0].text, "1500");
    EXPECT_EQ(blue_batch.commands[0].hex_color, "#0000ff");

    // Team 1 ahead with custom text pattern -> shows "+500" in Red (#ff0000)
    wcfg_scene.elements[0].text = "+{team_point_diff}";
    VisualizationWindow custom_win(wcfg, ui);
    custom_win.SetScene(wcfg_scene);
    state.teams[1].score = 7000;
    auto red_batch = custom_win.GenerateBatch(state);
    ASSERT_EQ(red_batch.commands.size(), 1u);
    EXPECT_EQ(red_batch.commands[0].text, "+500");
    EXPECT_EQ(red_batch.commands[0].hex_color, "#ff0000");

    // Tied with custom text pattern -> still nothing shown
    state.teams[2].score = 7000;
    auto custom_tied_batch = custom_win.GenerateBatch(state);
    EXPECT_TRUE(custom_tied_batch.commands.empty());
}

TEST(VisualizationWindowTest, TeamScorecardRowShakeOnDownOnlyAffectsDownPlayer) {
    UIConfig ui;
    TemplateConfig row_tmpl;
    row_tmpl.id = 70;
    row_tmpl.type = "scorecard_row";
    row_tmpl.aspect_ratio = {16.0f, 1.0f};
    row_tmpl.background.enabled = true;
    row_tmpl.background.color = "#111111";

    ElementConfig name_el;
    name_el.type = "player_name";
    name_el.rect = {0.0f, 0.0f, 0.5f, 1.0f};
    row_tmpl.elements.push_back(name_el);

    ElementConfig score_el;
    score_el.type = "player_score";
    score_el.rect = {0.5f, 0.0f, 0.5f, 1.0f};
    row_tmpl.elements.push_back(score_el);
    ui.templates.push_back(row_tmpl);

    WindowConfig wcfg;
    SceneConfig wcfg_scene;
    wcfg_scene.id = 1;
    wcfg.id = 70;
    wcfg.rect = {0, 0, 1600, 800};

    ElementConfig sc_el;
    sc_el.type = "team_scorecard";
    sc_el.team_index = 0;
    sc_el.row_template_id = 70;
    sc_el.rect = {0.1f, 0.1f, 0.5f, 0.5f};
    sc_el.shake_on_down.duration = 1.0f;
    sc_el.shake_on_down.strength = 12.0f;
    wcfg_scene.elements.push_back(sc_el);

    VisualizationWindow win(wcfg, ui);
    win.SetScene(wcfg_scene);
    GameStateSnapshot state;
    state.teams[1] = TeamSnapshot{1, "Red", "#ff0000", 5000, 0, {1, 2}};
    state.team_rankings = {1};
    state.player_rankings_by_team[1] = {1, 2};

    PlayerSnapshot p1;
    p1.id = 1;
    p1.name = "Alpha";
    p1.team_id = 1;
    p1.lives = 5;
    p1.hitpoints = 1;
    p1.state = 0;  // Up
    p1.score = 3000;
    state.players[1] = p1;

    PlayerSnapshot p2;
    p2.id = 2;
    p2.name = "Bravo";
    p2.team_id = 1;
    p2.lives = 5;
    p2.hitpoints = 1;
    p2.state = 0;  // Up initially
    p2.score = 2000;
    state.players[2] = p2;

    auto batch_up = win.GenerateBatch(state, 1000);
    float alpha_x_up = 0.0f;
    float bravo_x_up = 0.0f;
    float bravo_score_x_up = 0.0f;
    for (const auto& cmd : batch_up.commands) {
        if (cmd.type == RenderCommand::Type::Text) {
            if (cmd.text == "Alpha") alpha_x_up = cmd.pixel_rect[0];
            if (cmd.text == "Bravo") bravo_x_up = cmd.pixel_rect[0];
            if (cmd.text == "2000") bravo_score_x_up = cmd.pixel_rect[0];
        }
    }

    // Player 2 goes down (state = 3); Player 1 stays up
    state.players[2].state = 3;
    bool moved = false;
    for (int64_t t : {1050, 1100, 1150, 1200}) {
        auto batch_down = win.GenerateBatch(state, t);
        float alpha_x_down = 0.0f;
        float bravo_x_down = 0.0f;
        float bravo_score_x_down = 0.0f;
        for (const auto& cmd : batch_down.commands) {
            if (cmd.type == RenderCommand::Type::Text) {
                if (cmd.text == "Alpha") alpha_x_down = cmd.pixel_rect[0];
                if (cmd.text == "Bravo") bravo_x_down = cmd.pixel_rect[0];
                if (cmd.text == "2000") bravo_score_x_down = cmd.pixel_rect[0];
            }
        }
        // Up player's row never moves
        EXPECT_FLOAT_EQ(alpha_x_down, alpha_x_up);
        // Whole row moves together for down player
        EXPECT_NEAR(
            bravo_score_x_down - bravo_score_x_up,
            bravo_x_down - bravo_x_up,
            0.01f);
        EXPECT_LE(std::abs(bravo_x_down - bravo_x_up), 12.01f);
        if (std::abs(bravo_x_down - bravo_x_up) > 0.01f) {
            moved = true;
        }
    }
    EXPECT_TRUE(moved);
}

TEST(VisualizationWindowTest, ScorecardRowElementShakeOnDownShakesOnlyElement) {
    UIConfig ui;
    TemplateConfig row_tmpl;
    row_tmpl.id = 71;
    row_tmpl.type = "scorecard_row";
    row_tmpl.aspect_ratio = {16.0f, 1.0f};

    ElementConfig name_el;
    name_el.type = "player_name";
    name_el.rect = {0.0f, 0.0f, 0.5f, 1.0f};
    name_el.shake_on_down.duration = 1.0f;
    name_el.shake_on_down.strength = 8.0f;
    row_tmpl.elements.push_back(name_el);

    ElementConfig score_el;
    score_el.type = "player_score";
    score_el.rect = {0.5f, 0.0f, 0.5f, 1.0f};
    row_tmpl.elements.push_back(score_el);
    ui.templates.push_back(row_tmpl);

    WindowConfig wcfg;
    SceneConfig wcfg_scene;
    wcfg_scene.id = 1;
    wcfg.id = 71;
    wcfg.rect = {0, 0, 1600, 800};

    ElementConfig sc_el;
    sc_el.type = "team_scorecard";
    sc_el.team_index = 0;
    sc_el.row_template_id = 71;
    sc_el.rect = {0.1f, 0.1f, 0.5f, 0.5f};
    wcfg_scene.elements.push_back(sc_el);

    VisualizationWindow win(wcfg, ui);
    win.SetScene(wcfg_scene);
    GameStateSnapshot state;
    state.teams[1] = TeamSnapshot{1, "Red", "#ff0000", 3000, 0, {1}};
    state.team_rankings = {1};
    state.player_rankings_by_team[1] = {1};

    PlayerSnapshot p1;
    p1.id = 1;
    p1.name = "Alpha";
    p1.team_id = 1;
    p1.lives = 5;
    p1.hitpoints = 1;
    p1.state = 0;
    p1.score = 3000;
    state.players[1] = p1;

    auto batch_up = win.GenerateBatch(state, 1000);
    float name_x_up = 0.0f;
    float score_x_up = 0.0f;
    for (const auto& cmd : batch_up.commands) {
        if (cmd.type == RenderCommand::Type::Text) {
            if (cmd.text == "Alpha") name_x_up = cmd.pixel_rect[0];
            if (cmd.text == "3000") score_x_up = cmd.pixel_rect[0];
        }
    }

    state.players[1].state = 2;  // Resettable / Down
    bool name_moved = false;
    for (int64_t t : {1050, 1100, 1150, 1200}) {
        auto batch_down = win.GenerateBatch(state, t);
        float name_x_down = 0.0f;
        float score_x_down = 0.0f;
        for (const auto& cmd : batch_down.commands) {
            if (cmd.type == RenderCommand::Type::Text) {
                if (cmd.text == "Alpha") name_x_down = cmd.pixel_rect[0];
                if (cmd.text == "3000") score_x_down = cmd.pixel_rect[0];
            }
        }
        EXPECT_FLOAT_EQ(score_x_down, score_x_up);
        EXPECT_LE(std::abs(name_x_down - name_x_up), 8.01f);
        if (std::abs(name_x_down - name_x_up) > 0.01f) {
            name_moved = true;
        }
    }
    EXPECT_TRUE(name_moved);
}

TEST(VisualizationWindowTest, StandalonePlayerElementShakesOnDown) {
    UIConfig ui;
    WindowConfig wcfg;
    SceneConfig wcfg_scene;
    wcfg_scene.id = 1;
    wcfg.id = 72;
    wcfg.rect = {0, 0, 1600, 800};

    ElementConfig el;
    el.type = "player_name";
    el.rect = {0.2f, 0.2f, 0.2f, 0.1f};
    el.shake_on_down.duration = 1.0f;
    el.shake_on_down.strength = 10.0f;
    wcfg_scene.elements.push_back(el);

    VisualizationWindow win(wcfg, ui);
    win.SetScene(wcfg_scene);
    GameStateSnapshot state;
    state.teams[1] = TeamSnapshot{1, "Red", "#ff0000", 1000, 0, {1}};
    PlayerSnapshot p1;
    p1.id = 1;
    p1.name = "Alpha";
    p1.team_id = 1;
    p1.lives = 5;
    p1.hitpoints = 1;
    p1.state = 0;
    state.players[1] = p1;

    auto batch_up = win.GenerateBatch(state, 1000);
    ASSERT_EQ(batch_up.commands.size(), 1u);
    const float base_x = batch_up.commands[0].pixel_rect[0];

    state.players[1].state = 3;
    bool moved = false;
    for (int64_t t : {1050, 1100, 1150, 1200}) {
        auto batch_down = win.GenerateBatch(state, t);
        ASSERT_EQ(batch_down.commands.size(), 1u);
        const float dx = std::abs(batch_down.commands[0].pixel_rect[0] - base_x);
        EXPECT_LE(dx, 10.01f);
        if (dx > 0.01f) {
            moved = true;
        }
    }
    EXPECT_TRUE(moved);
}

TEST(VisualizationWindowTest, ResupplyDownDoesNotShakeButStillDims) {
    UIConfig ui;
    TemplateConfig prof_tmpl;
    prof_tmpl.id = 73;
    prof_tmpl.type = "player_profile";
    prof_tmpl.dim_while_down = 0.5f;
    prof_tmpl.shake_on_down.duration = 1.0f;
    prof_tmpl.shake_on_down.strength = 10.0f;

    ElementConfig name_el;
    name_el.type = "player_name";
    name_el.rect = {0.0f, 0.0f, 1.0f, 0.5f};
    name_el.color = "#ffffff";
    name_el.shake_on_down.duration = 1.0f;
    name_el.shake_on_down.strength = 8.0f;
    prof_tmpl.elements.push_back(name_el);
    ui.templates.push_back(prof_tmpl);

    WindowConfig wcfg;
    SceneConfig wcfg_scene;
    wcfg_scene.id = 1;
    wcfg.id = 73;
    wcfg.rect = {0, 0, 1600, 800};

    ElementConfig roster;
    roster.type = "team_roster";
    roster.rect = {0.1f, 0.1f, 0.4f, 0.4f};
    roster.team_index = 0;
    roster.player_profile_template_id = 73;
    roster.shake_on_down.duration = 1.0f;
    roster.shake_on_down.strength = 12.0f;
    wcfg_scene.elements.push_back(roster);

    VisualizationWindow win(wcfg, ui);
    win.SetScene(wcfg_scene);
    GameStateSnapshot state;
    state.teams[1] = TeamSnapshot{1, "Red", "#ff0000", 1000, 0, {1}};
    PlayerSnapshot p1;
    p1.id = 1;
    p1.name = "Alpha";
    p1.team_id = 1;
    p1.lives = 5;
    p1.hitpoints = 3;
    p1.state = 0;
    state.players[1] = p1;

    auto batch_up = win.GenerateBatch(state, 1000);
    ASSERT_EQ(batch_up.commands.size(), 1u);
    const float base_x = batch_up.commands[0].pixel_rect[0];
    const float base_y = batch_up.commands[0].pixel_rect[1];

    // Down due to resupply: should dim (#808080), but NOT shake
    state.players[1].state = 3;
    state.players[1].hitpoints = 0;
    state.players[1].down_by_resupply = true;
    for (int64_t t : {1050, 1100, 1150, 1200}) {
        auto batch_resup = win.GenerateBatch(state, t);
        ASSERT_EQ(batch_resup.commands.size(), 1u);
        EXPECT_FLOAT_EQ(batch_resup.commands[0].pixel_rect[0], base_x);
        EXPECT_FLOAT_EQ(batch_resup.commands[0].pixel_rect[1], base_y);
        EXPECT_EQ(batch_resup.commands[0].hex_color, "#400000");
    }

    // Down due to zap/missile/nuke (down_by_resupply = false): should shake
    state.players[1].down_by_resupply = false;
    bool moved = false;
    for (int64_t t : {1250, 1300, 1350, 1400}) {
        auto batch_down = win.GenerateBatch(state, t);
        ASSERT_EQ(batch_down.commands.size(), 1u);
        const float dx =
            std::abs(batch_down.commands[0].pixel_rect[0] - base_x);
        if (dx > 0.01f) {
            moved = true;
        }
    }
    EXPECT_TRUE(moved);
}

TEST(VisualizationWindowTest, ScorecardRowSingleHpResupplyThenNukeShakesOnlyOnNuke) {
    UIConfig ui_cfg;
    TemplateConfig row_tmpl;
    row_tmpl.id = 20;
    row_tmpl.name = "ScoreRow";
    row_tmpl.shake_on_down.duration = 1.0f;
    row_tmpl.shake_on_down.strength = 12.0f;

    ElementConfig name_el;
    name_el.type = "player_name";
    name_el.rect = {0.0f, 0.0f, 1.0f, 1.0f};
    name_el.font_size = 18.0f;
    row_tmpl.elements.push_back(name_el);
    ui_cfg.templates.push_back(row_tmpl);

    WindowConfig vis_cfg;
    SceneConfig vis_scene;
    vis_scene.id = 1;
    vis_cfg.id = 1;
    vis_cfg.rect = {0, 0, 1920, 1080};
    ElementConfig sc_el;
    sc_el.type = "team_scorecard";
    sc_el.team_index = 0;
    sc_el.row_template_id = 20;
    sc_el.rect = {0.0f, 0.0f, 0.3f, 0.4f};
    vis_scene.elements.push_back(sc_el);

    VisualizationWindow win(vis_cfg, ui_cfg);
    win.SetScene(vis_scene);

    LiveStateStore store;
    ProtocolParser parser(store);
    EXPECT_TRUE(parser.ParseLine("15\t0\t1\tRed\t#ff0000\t99\r\n"));
    EXPECT_TRUE(parser.ParseLine("16\t0\t1\tScout1\t#P1\t1\tscout\r\n"));
    EXPECT_TRUE(parser.ParseLine("4\t0\t1\t15\r\n"));
    EXPECT_TRUE(parser.ParseLine("7\t0\t1\t1\r\n"));
    EXPECT_TRUE(parser.ParseLine("9\t0\t1\t0\t0\r\n"));

    auto batch_up = win.GenerateBatch(store.GetSnapshot(), 1000);
    ASSERT_EQ(batch_up.commands.size(), 1u);
    const float base_x = batch_up.commands[0].pixel_rect[0];
    const float base_y = batch_up.commands[0].pixel_rect[1];

    // 1. Down by resupply -> no shake
    EXPECT_TRUE(parser.ParseLine("9\t1100\t1\t3\t1\r\n"));
    for (int64_t t : {1150, 1200, 1250}) {
        auto b = win.GenerateBatch(store.GetSnapshot(), t);
        ASSERT_EQ(b.commands.size(), 1u);
        EXPECT_FLOAT_EQ(b.commands[0].pixel_rect[0], base_x);
        EXPECT_FLOAT_EQ(b.commands[0].pixel_rect[1], base_y);
    }

    // 2. Back up (state 0, no type 7 emitted for 1-HP scout) -> still no shake
    EXPECT_TRUE(parser.ParseLine("9\t2000\t1\t0\t0\r\n"));
    for (int64_t t : {2050, 2100, 2150}) {
        auto b = win.GenerateBatch(store.GetSnapshot(), t);
        ASSERT_EQ(b.commands.size(), 1u);
        EXPECT_FLOAT_EQ(b.commands[0].pixel_rect[0], base_x);
        EXPECT_FLOAT_EQ(b.commands[0].pixel_rect[1], base_y);
    }

    // 3. Down by nuke (state 3, down_by_resupply=0) -> must shake
    EXPECT_TRUE(parser.ParseLine("4\t3000\t1\t12\r\n"));
    EXPECT_TRUE(parser.ParseLine("9\t3003\t1\t3\t0\r\n"));
    bool moved = false;
    for (int64_t t : {3050, 3100, 3150, 3200}) {
        auto b = win.GenerateBatch(store.GetSnapshot(), t);
        ASSERT_EQ(b.commands.size(), 1u);
        if (std::abs(b.commands[0].pixel_rect[0] - base_x) > 0.01f) {
            moved = true;
        }
    }
    EXPECT_TRUE(moved);
}

TEST(VisualizationWindowTest, PlayerNameAndTeamElementsRenderTeamTintedBorders) {
    UIConfig ui_cfg;

    TemplateConfig row_tmpl;
    row_tmpl.id = 30;
    row_tmpl.name = "BorderedRow";
    ElementConfig row_name;
    row_name.type = "player_name";
    row_name.rect = {0.0f, 0.0f, 1.0f, 1.0f};
    row_name.font_size = 18.0f;
    row_name.border.color = "#ffffff";
    row_name.border.thickness = 0.01f;
    row_name.border.tint_team_color = 1.0f;
    row_tmpl.elements.push_back(row_name);
    ui_cfg.templates.push_back(row_tmpl);

    TemplateConfig prof_tmpl;
    prof_tmpl.id = 31;
    prof_tmpl.name = "BorderedProfile";
    ElementConfig prof_name;
    prof_name.type = "player_name";
    prof_name.rect = {0.0f, 0.0f, 1.0f, 1.0f};
    prof_name.font_size = 18.0f;
    prof_name.border.color = "#ffffff";
    prof_name.border.thickness = 0.015f;
    prof_name.border.tint_team_color = 1.0f;
    prof_tmpl.elements.push_back(prof_name);
    ui_cfg.templates.push_back(prof_tmpl);

    WindowConfig wcfg;
    SceneConfig wcfg_scene;
    wcfg_scene.id = 1;
    wcfg.id = 1;
    wcfg.rect = {0, 0, 1920, 1080};

    ElementConfig sc_el;
    sc_el.type = "team_scorecard";
    sc_el.team_index = 0;
    sc_el.row_template_id = 30;
    sc_el.rect = {0.0f, 0.0f, 0.3f, 0.4f};
    wcfg_scene.elements.push_back(sc_el);

    ElementConfig roster_el;
    roster_el.type = "team_roster";
    roster_el.team_index = 0;
    roster_el.player_profile_template_id = 31;
    roster_el.rect = {0.4f, 0.0f, 0.3f, 0.4f};
    wcfg_scene.elements.push_back(roster_el);

    ElementConfig top_text;
    top_text.type = "user_text";
    top_text.text = "Team Banner";
    top_text.team_index = 0;
    top_text.rect = {0.0f, 0.5f, 0.3f, 0.1f};
    top_text.border.color = "#ffffff";
    top_text.border.thickness = 0.02f;
    top_text.border.tint_team_color = 1.0f;
    wcfg_scene.elements.push_back(top_text);

    VisualizationWindow win(wcfg, ui_cfg);
    win.SetScene(wcfg_scene);
    GameStateSnapshot state;
    state.teams[1] = TeamSnapshot{1, "Blue", "#0000ff", 1000, 0, {1}};
    PlayerSnapshot p1;
    p1.id = 1;
    p1.name = "Ace";
    p1.team_id = 1;
    p1.lives = 5;
    p1.hitpoints = 1;
    p1.state = 0;
    state.players[1] = p1;

    auto batch = win.GenerateBatch(state, 1000);
    int border_count = 0;
    for (const auto& cmd : batch.commands) {
        if (cmd.type == RenderCommand::Type::Border) {
            ++border_count;
            EXPECT_NEAR(cmd.color_rgba[0], 0.0f, 0.01f);
            EXPECT_NEAR(cmd.color_rgba[1], 0.0f, 0.01f);
            EXPECT_NEAR(cmd.color_rgba[2], 1.0f, 0.01f);
        }
    }
    EXPECT_EQ(border_count, 3);
}

TEST(VisualizationWindowTest, PlayerNameBackgroundRendersInScorecardRow) {
    UIConfig ui_cfg;
    TemplateConfig row_tmpl;
    row_tmpl.id = 40;
    row_tmpl.name = "BgRow";
    ElementConfig row_name;
    row_name.type = "player_name";
    row_name.rect = {0.0f, 0.0f, 1.0f, 1.0f};
    row_name.font_size = 18.0f;
    row_name.background.enabled = true;
    row_name.background.color = "#ffffff";
    row_name.background.tint_team_color = 1.0f;
    row_tmpl.elements.push_back(row_name);
    ui_cfg.templates.push_back(row_tmpl);

    WindowConfig wcfg;
    SceneConfig wcfg_scene;
    wcfg_scene.id = 1;
    wcfg.id = 1;
    wcfg.rect = {0, 0, 1920, 1080};
    ElementConfig sc_el;
    sc_el.type = "team_scorecard";
    sc_el.team_index = 0;
    sc_el.row_template_id = 40;
    sc_el.rect = {0.0f, 0.0f, 0.3f, 0.4f};
    wcfg_scene.elements.push_back(sc_el);

    VisualizationWindow win(wcfg, ui_cfg);
    win.SetScene(wcfg_scene);
    GameStateSnapshot state;
    state.teams[1] = TeamSnapshot{1, "Green", "#00ff00", 1000, 0, {1}};
    PlayerSnapshot p1;
    p1.id = 1;
    p1.name = "Ace";
    p1.team_id = 1;
    p1.lives = 5;
    p1.hitpoints = 1;
    p1.state = 0;
    state.players[1] = p1;

    auto batch = win.GenerateBatch(state, 1000);
    bool found_bg = false;
    for (const auto& cmd : batch.commands) {
        if (cmd.type == RenderCommand::Type::SolidQuad) {
            found_bg = true;
            EXPECT_NEAR(cmd.color_rgba[0], 0.0f, 0.01f);
            EXPECT_NEAR(cmd.color_rgba[1], 1.0f, 0.01f);
            EXPECT_NEAR(cmd.color_rgba[2], 0.0f, 0.01f);
        }
    }
    EXPECT_TRUE(found_bg);
}

TEST(VisualizationWindowTest, PlayerProfileSupportsUserTextAndUserImage) {
    UIConfig ui_cfg;
    TemplateConfig prof_tmpl;
    prof_tmpl.id = 50;
    prof_tmpl.name = "CustomProfile";

    ElementConfig ut;
    ut.type = "user_text";
    ut.text = "{name}: {score}";
    ut.rect = {0.0f, 0.0f, 1.0f, 0.5f};
    ut.font_size = 18.0f;
    prof_tmpl.elements.push_back(ut);

    ElementConfig ui_img;
    ui_img.type = "user_image";
    ui_img.image_file = "assets/ball.png";
    ui_img.rect = {0.0f, 0.5f, 1.0f, 0.5f};
    prof_tmpl.elements.push_back(ui_img);
    ui_cfg.templates.push_back(prof_tmpl);

    WindowConfig wcfg;
    SceneConfig wcfg_scene;
    wcfg_scene.id = 1;
    wcfg.id = 1;
    wcfg.rect = {0, 0, 1920, 1080};
    ElementConfig roster_el;
    roster_el.type = "team_roster";
    roster_el.team_index = 0;
    roster_el.player_profile_template_id = 50;
    roster_el.rect = {0.0f, 0.0f, 0.4f, 0.5f};
    wcfg_scene.elements.push_back(roster_el);

    VisualizationWindow win(wcfg, ui_cfg);
    win.SetScene(wcfg_scene);
    GameStateSnapshot state;
    state.teams[1] = TeamSnapshot{1, "Red", "#ff0000", 1000, 0, {1}};
    PlayerSnapshot p1;
    p1.id = 1;
    p1.name = "Ace";
    p1.score = 4200;
    p1.team_id = 1;
    p1.lives = 5;
    p1.hitpoints = 1;
    p1.state = 0;
    state.players[1] = p1;

    auto batch = win.GenerateBatch(state, 1000);
    bool found_text = false;
    bool found_img = false;
    for (const auto& cmd : batch.commands) {
        if (cmd.type == RenderCommand::Type::Text && cmd.text == "Ace: 4200") {
            found_text = true;
        } else if (cmd.type == RenderCommand::Type::TexturedQuad &&
                   cmd.texture_asset == "assets/ball.png") {
            found_img = true;
        }
    }
    EXPECT_TRUE(found_text);
    EXPECT_TRUE(found_img);
}

TEST(VisualizationWindowTest, TeamScorecardAndRosterSortByRoleInSm5) {
    UIConfig ui_cfg;

    TemplateConfig row_tmpl;
    row_tmpl.id = 60;
    row_tmpl.name = "RoleRow";
    row_tmpl.type = "scorecard_row";
    row_tmpl.aspect_ratio = {8.0f, 1.0f};
    ElementConfig row_name;
    row_name.type = "player_name";
    row_name.rect = {0.0f, 0.0f, 1.0f, 1.0f};
    row_tmpl.elements.push_back(row_name);
    ui_cfg.templates.push_back(row_tmpl);

    TemplateConfig prof_tmpl;
    prof_tmpl.id = 61;
    prof_tmpl.name = "RoleProfile";
    prof_tmpl.type = "player_profile";
    prof_tmpl.aspect_ratio = {4.0f, 1.0f};
    ElementConfig prof_name;
    prof_name.type = "player_name";
    prof_name.rect = {0.0f, 0.0f, 1.0f, 1.0f};
    prof_tmpl.elements.push_back(prof_name);
    ui_cfg.templates.push_back(prof_tmpl);

    WindowConfig wcfg;
    SceneConfig wcfg_scene;
    wcfg_scene.id = 1;
    wcfg.id = 1;
    wcfg.rect = {0, 0, 1920, 1080};

    ElementConfig sc_el;
    sc_el.type = "team_scorecard";
    sc_el.team_index = 0;
    sc_el.sort_order = "role";
    sc_el.row_template_id = 60;
    sc_el.rect = {0.0f, 0.0f, 0.4f, 0.8f};
    wcfg_scene.elements.push_back(sc_el);

    ElementConfig roster_el;
    roster_el.type = "team_roster";
    roster_el.team_index = 0;
    roster_el.sort_order = "role";
    roster_el.player_profile_template_id = 61;
    roster_el.rect = {0.5f, 0.0f, 0.4f, 0.8f};
    wcfg_scene.elements.push_back(roster_el);

    VisualizationWindow win(wcfg, ui_cfg);
    win.SetScene(wcfg_scene);

    GameStateSnapshot state;
    state.game_type = "SM5";
    TeamSnapshot team;
    team.id = 1;
    team.name = "Fire";
    team.rgb = "#FF5000";
    // Roster order: Medic, ScoutA, Ammo, Heavy, ScoutB, Commander
    team.player_ids = {15, 19, 12, 18, 11, 14};
    state.teams[1] = team;

    auto make_player = [](
                           int id,
                           const std::string& name,
                           const std::string& role,
                           int score) {
        PlayerSnapshot p;
        p.id = id;
        p.name = name;
        p.team_id = 1;
        p.role = role;
        p.score = score;
        p.lives = 10;
        p.hitpoints = 1;
        return p;
    };
    state.players[15] = make_player(15, "Med", "medic", 9000);
    state.players[19] = make_player(19, "ScoutA", "scout", 1000);
    state.players[12] = make_player(12, "Am", "ammo", 8000);
    state.players[18] = make_player(18, "Hvy", "heavy", 2000);
    state.players[11] = make_player(11, "ScoutB", "scout", 7000);
    state.players[14] = make_player(14, "Cmd", "commander", 3000);

    const auto batch = win.GenerateBatch(state, 1000);
    std::vector<std::string> scorecard_names;
    std::vector<std::string> roster_names;
    for (const auto& cmd : batch.commands) {
        if (cmd.type != RenderCommand::Type::Text) continue;
        if (cmd.pixel_rect[0] < 960.0f) {
            scorecard_names.push_back(cmd.text);
        } else {
            roster_names.push_back(cmd.text);
        }
    }

    const std::vector<std::string> expected{
        "Cmd", "Hvy", "ScoutA", "ScoutB", "Am", "Med"};
    EXPECT_EQ(scorecard_names, expected);
    EXPECT_EQ(roster_names, expected);
}

TEST(VisualizationWindowTest, TeamNameSelectsTeamAndAppliesTeamContext) {
    UIConfig ui;
    WindowConfig wcfg;
    SceneConfig wcfg_scene;
    wcfg_scene.id = 1;
    wcfg.id = 81;
    wcfg.rect = {0, 0, 1000, 1000};

    // 1. team_index 0 with default text and default tint (100% team color)
    ElementConfig name0;
    name0.type = "team_name";
    name0.team_index = 0;
    name0.rect = {0.0f, 0.0f, 0.3f, 0.1f};
    wcfg_scene.elements.push_back(name0);

    // 2. team_index 1 with custom user_text pattern, 50% tint, tinted background & border
    ElementConfig name1;
    name1.type = "team_name";
    name1.team_index = 1;
    name1.text = "Team: {team_name}";
    name1.text_tint_team_color = 0.5f;
    name1.background.enabled = true;
    name1.background.color = "#ffffff";
    name1.background.tint_team_color = 1.0f;
    name1.border.color = "#ffffff";
    name1.border.thickness = 0.01f;
    name1.border.tint_team_color = 1.0f;
    name1.rect = {0.0f, 0.2f, 0.3f, 0.1f};
    wcfg_scene.elements.push_back(name1);

    // 3. team_index -1 (defaults to first team) with 0.0 tint -> white
    ElementConfig name_default;
    name_default.type = "team_name";
    name_default.team_index = -1;
    name_default.text_tint_team_color = 0.0f;
    name_default.rect = {0.0f, 0.4f, 0.3f, 0.1f};
    wcfg_scene.elements.push_back(name_default);

    // 4. Out-of-range team_index -> emits nothing
    ElementConfig name_missing;
    name_missing.type = "team_name";
    name_missing.team_index = 3;
    name_missing.rect = {0.0f, 0.6f, 0.3f, 0.1f};
    wcfg_scene.elements.push_back(name_missing);

    GameStateSnapshot state;
    state.teams[1] = TeamSnapshot{1, "Fire", "#ff0000", 100, 0, {11}};
    state.teams[2] = TeamSnapshot{2, "BlueVest", "#0000ff", 200, 0, {21}};

    PlayerSnapshot p1;
    p1.id = 11;
    p1.name = "Alpha";
    p1.team_id = 1;
    // No competition team_name -> falls back to TeamSnapshot::name ("Fire")
    state.players[11] = p1;

    PlayerSnapshot p2;
    p2.id = 21;
    p2.name = "Beta";
    p2.team_id = 2;
    p2.team_name = "Baden's Buddies";
    state.players[21] = p2;

    VisualizationWindow win(wcfg, ui);
    win.SetScene(wcfg_scene);
    const auto batch = win.GenerateBatch(state);

    // Elements produce:
    // #0: Text ("Fire", #ff0000)
    // #1: SolidQuad (bg #ff00ff->#0000ff) + Text ("Team: Baden's Buddies", #8080ff) + Border (#0000ff)
    // #2: Text ("Fire", #ffffff)
    // #3: nothing
    ASSERT_EQ(batch.commands.size(), 5u);

    EXPECT_EQ(batch.commands[0].type, RenderCommand::Type::Text);
    EXPECT_EQ(batch.commands[0].text, "Fire");
    EXPECT_EQ(batch.commands[0].hex_color, "#ff0000");

    EXPECT_EQ(batch.commands[1].type, RenderCommand::Type::SolidQuad);
    EXPECT_FLOAT_EQ(batch.commands[1].color_rgba[0], 0.0f);
    EXPECT_FLOAT_EQ(batch.commands[1].color_rgba[1], 0.0f);
    EXPECT_FLOAT_EQ(batch.commands[1].color_rgba[2], 1.0f);

    EXPECT_EQ(batch.commands[2].type, RenderCommand::Type::Text);
    EXPECT_EQ(batch.commands[2].text, "Team: Baden's Buddies");
    EXPECT_EQ(batch.commands[2].hex_color, "#8080ff");

    EXPECT_EQ(batch.commands[3].type, RenderCommand::Type::Border);
    EXPECT_FLOAT_EQ(batch.commands[3].color_rgba[0], 0.0f);
    EXPECT_FLOAT_EQ(batch.commands[3].color_rgba[1], 0.0f);
    EXPECT_FLOAT_EQ(batch.commands[3].color_rgba[2], 1.0f);

    EXPECT_EQ(batch.commands[4].type, RenderCommand::Type::Text);
    EXPECT_EQ(batch.commands[4].text, "Fire");
    EXPECT_EQ(batch.commands[4].hex_color, "#ffffff");
}

TEST(VisualizationWindowTest, TeamNameInScorecardHeaderUsesTeamContext) {
    UIConfig ui;
    TemplateConfig header_tmpl;
    header_tmpl.id = 20;
    header_tmpl.type = "scorecard_header_row";
    header_tmpl.aspect_ratio = {8.0f, 1.0f};
    ElementConfig hdr_team;
    hdr_team.type = "team_name";
    hdr_team.text = "<b>{team_name}</b>";
    hdr_team.rect = {0.0f, 0.0f, 1.0f, 1.0f};
    header_tmpl.elements.push_back(hdr_team);
    ui.templates.push_back(header_tmpl);

    WindowConfig wcfg;
    SceneConfig wcfg_scene;
    wcfg_scene.id = 1;
    wcfg.id = 82;
    wcfg.rect = {0, 0, 800, 600};
    ElementConfig sc;
    sc.type = "team_scorecard";
    sc.team_index = 1;
    sc.header_template_id = 20;
    sc.rect = {0.0f, 0.0f, 1.0f, 1.0f};
    wcfg_scene.elements.push_back(sc);

    GameStateSnapshot state;
    state.teams[1] = TeamSnapshot{1, "Red", "#ff0000", 100, 0, {11}};
    state.teams[2] = TeamSnapshot{2, "Green", "#00ff00", 200, 0, {21}};
    state.players[11] = {11, "P1", "#101", 1, "commander", 100, 10, 10, 0, 0, 1, 0, false};
    state.players[21] = {21, "P2", "#201", 2, "commander", 200, 10, 10, 0, 0, 1, 0, false};

    VisualizationWindow win(wcfg, ui);
    win.SetScene(wcfg_scene);
    const auto batch = win.GenerateBatch(state);
    ASSERT_EQ(batch.commands.size(), 3u);
    EXPECT_EQ(batch.commands[0].type, RenderCommand::Type::Text);
    EXPECT_EQ(batch.commands[0].text, "Green");
    EXPECT_TRUE(batch.commands[0].bold);
    EXPECT_EQ(batch.commands[0].hex_color, "#00ff00");
    EXPECT_EQ(batch.commands[1].text, "P2");
    EXPECT_EQ(batch.commands[2].text, "200");
}

TEST(VisualizationWindowTest, PlayerHudDowntimeBarRendersProgressAndStates) {
    UIConfig ui;
    TemplateConfig hud_tmpl;
    hud_tmpl.id = 30;
    hud_tmpl.name = "Player HUD";
    hud_tmpl.type = "player_hud";
    hud_tmpl.aspect_ratio = {16.0f, 9.0f};

    ElementConfig bar;
    bar.type = "player_hud_downtime_bar";
    bar.rect = {0.30f, 0.14f, 0.40f, 0.03f};
    bar.opacity = 0.8f;
    bar.aliasing = "bilinear";
    bar.background.enabled = true;
    bar.background.color = "#000000";
    hud_tmpl.elements.push_back(bar);
    ui.templates.push_back(hud_tmpl);

    WindowConfig wcfg;
    SceneConfig wcfg_scene;
    wcfg_scene.id = 1;
    wcfg.id = 90;
    wcfg.rect = {0, 0, 1000, 500};
    wcfg_scene.elements = hud_tmpl.elements;
    VisualizationWindow win(wcfg, ui);
    win.SetScene(wcfg_scene);

    GameStateSnapshot state;
    state.in_session = true;
    state.game_start_time_local_ms = 1000;
    state.teams[1] = TeamSnapshot{1, "Fire", "#FF5000", 0, 0, {11}};

    PlayerSnapshot player{
        11, "Ace", "#101", 1, "scout", 0, 10, 20, 0, 15, 1, 0, false};
    player.downtime_duration_ms = 8000;

    // 1. Player is UP -> downtime bar (and its background) must not render
    RenderBatch batch_up;
    win.RenderPlayerHud(
        hud_tmpl, player, {0.0f, 0.0f, 1000.0f, 500.0f}, state, 2000, batch_up);
    EXPECT_TRUE(batch_up.commands.empty());

    // 2. Player is down by resupply -> downtime bar MUST render (without shake)
    player.state = 3;
    player.hitpoints = 0;
    player.down_by_resupply = true;
    player.downtime_start_ms = 1000;
    RenderBatch batch_resup;
    win.RenderPlayerHud(
        hud_tmpl,
        player,
        {0.0f, 0.0f, 1000.0f, 500.0f},
        state,
        2000,
        batch_resup);
    ASSERT_EQ(batch_resup.commands.size(), 2u);  // background + full quad
    EXPECT_EQ(
        batch_resup.commands[1].texture_asset, kDefaultDowntimeFullAsset);

    // Verify shake on down stays suppressed during resupply even while bar shows
    TemplateConfig hud_shake_tmpl = hud_tmpl;
    hud_shake_tmpl.elements[0].shake_on_down.duration = 2.0f;
    hud_shake_tmpl.elements[0].shake_on_down.strength = 20.0f;
    RenderBatch batch_resup_no_shake;
    win.RenderPlayerHud(
        hud_shake_tmpl,
        player,
        {0.0f, 0.0f, 1000.0f, 500.0f},
        state,
        2000,
        batch_resup_no_shake);
    ASSERT_EQ(batch_resup_no_shake.commands.size(), 2u);
    EXPECT_FLOAT_EQ(batch_resup_no_shake.commands[1].pixel_rect[0], 300.0f);
    EXPECT_FLOAT_EQ(batch_resup_no_shake.commands[1].pixel_rect[1], 70.0f);

    // 3. Player just went down (0% elapsed at t = 1000 + 1000) -> full bar only
    player.down_by_resupply = false;
    RenderBatch batch_start;
    win.RenderPlayerHud(
        hud_tmpl,
        player,
        {0.0f, 0.0f, 1000.0f, 500.0f},
        state,
        2000,
        batch_start);
    ASSERT_EQ(batch_start.commands.size(), 2u);  // background + full quad
    const auto& start_quad = batch_start.commands[1];
    EXPECT_EQ(start_quad.type, RenderCommand::Type::TexturedQuad);
    EXPECT_EQ(start_quad.texture_asset, kDefaultDowntimeFullAsset);
    EXPECT_FLOAT_EQ(start_quad.pixel_rect[0], 300.0f);
    EXPECT_FLOAT_EQ(start_quad.pixel_rect[1], 70.0f);
    EXPECT_FLOAT_EQ(start_quad.pixel_rect[2], 400.0f);
    EXPECT_FLOAT_EQ(start_quad.pixel_rect[3], 15.0f);
    EXPECT_FLOAT_EQ(start_quad.uv_rect[0], 0.0f);
    EXPECT_FLOAT_EQ(start_quad.uv_rect[2], 1.0f);
    EXPECT_FLOAT_EQ(start_quad.opacity, 0.8f);
    EXPECT_EQ(start_quad.aliasing, "bilinear");

    // 4. 30% elapsed (2400ms of 8000ms -> current_time_ms = 1000 + 3400 = 4400)
    RenderBatch batch_30;
    win.RenderPlayerHud(
        hud_tmpl,
        player,
        {0.0f, 0.0f, 1000.0f, 500.0f},
        state,
        4400,
        batch_30);
    ASSERT_EQ(batch_30.commands.size(), 3u);  // bg + empty(left 30%) + full(right 70%)
    const auto& empty_30 = batch_30.commands[1];
    const auto& full_30 = batch_30.commands[2];
    EXPECT_EQ(empty_30.texture_asset, kDefaultDowntimeEmptyAsset);
    EXPECT_FLOAT_EQ(empty_30.pixel_rect[0], 300.0f);
    EXPECT_FLOAT_EQ(empty_30.pixel_rect[2], 120.0f);
    EXPECT_FLOAT_EQ(empty_30.uv_rect[0], 0.0f);
    EXPECT_FLOAT_EQ(empty_30.uv_rect[2], 0.3f);

    EXPECT_EQ(full_30.texture_asset, kDefaultDowntimeFullAsset);
    EXPECT_FLOAT_EQ(full_30.pixel_rect[0], 420.0f);
    EXPECT_FLOAT_EQ(full_30.pixel_rect[2], 280.0f);
    EXPECT_FLOAT_EQ(full_30.uv_rect[0], 0.3f);
    EXPECT_FLOAT_EQ(full_30.uv_rect[2], 1.0f);

    // 5. Resettable phase at 75% elapsed (6000ms -> current_time_ms = 8000)
    player.state = 2;
    RenderBatch batch_75;
    win.RenderPlayerHud(
        hud_tmpl,
        player,
        {0.0f, 0.0f, 1000.0f, 500.0f},
        state,
        8000,
        batch_75);
    ASSERT_EQ(batch_75.commands.size(), 3u);
    EXPECT_NEAR(batch_75.commands[1].pixel_rect[2], 300.0f, 0.01f);
    EXPECT_NEAR(batch_75.commands[1].uv_rect[2], 0.75f, 0.001f);
    EXPECT_NEAR(batch_75.commands[2].pixel_rect[0], 600.0f, 0.01f);
    EXPECT_NEAR(batch_75.commands[2].pixel_rect[2], 100.0f, 0.01f);

    // 6. Downtime expired (>= 8000ms elapsed) -> hidden
    RenderBatch batch_done;
    win.RenderPlayerHud(
        hud_tmpl,
        player,
        {0.0f, 0.0f, 1000.0f, 500.0f},
        state,
        10000,
        batch_done);
    EXPECT_TRUE(batch_done.commands.empty());

    // 7. Eliminated player -> hidden
    player.lives = 0;
    player.state = 4;
    RenderBatch batch_dead;
    win.RenderPlayerHud(
        hud_tmpl,
        player,
        {0.0f, 0.0f, 1000.0f, 500.0f},
        state,
        4400,
        batch_dead);
    EXPECT_TRUE(batch_dead.commands.empty());

    // 8. Template preview mode renders downtime bar for focus/down player
    win.SetPreviewTemplate(hud_tmpl);
    player.lives = 10;
    player.state = 3;
    state.players[11] = player;
    state.focus_player_ids = {11};
    const auto preview_batch = win.GenerateBatch(state, 4400);
    bool saw_empty = false;
    bool saw_full = false;
    for (const auto& cmd : preview_batch.commands) {
        if (cmd.type == RenderCommand::Type::TexturedQuad) {
            if (cmd.texture_asset == kDefaultDowntimeEmptyAsset) saw_empty = true;
            if (cmd.texture_asset == kDefaultDowntimeFullAsset) saw_full = true;
        }
    }
    EXPECT_TRUE(saw_empty);
    EXPECT_TRUE(saw_full);
}

TEST(
    VisualizationWindowTest,
    TopLevelPlayerHudElementResolvesFeedOrFocusPlayerContext) {
    UIConfig ui;
    TemplateConfig hud_tmpl;
    hud_tmpl.id = 40;
    hud_tmpl.name = "GoPro HUD";
    hud_tmpl.type = "player_hud";
    hud_tmpl.aspect_ratio = {16.0f, 9.0f};

    ElementConfig bar;
    bar.type = "player_hud_downtime_bar";
    bar.rect = {0.30f, 0.14f, 0.40f, 0.03f};
    hud_tmpl.elements.push_back(bar);
    ui.templates.push_back(hud_tmpl);

    GlobalConfig global_cfg;
    global_cfg.feeds = {
        {"GoPro 1", "rtmp://127.0.0.1:1935/live/gp1", 0, 0},
        {"GoPro 2", "rtmp://127.0.0.1:1935/live/gp2", 0, 1},
        {"Arena Cam", "rtsp://10.0.0.1/arena", 0, -1},
    };

    LiveStateStore store;
    store.ResetSession();
    store.UpdateTeamDescription(1, "Fire", "#FF5000", 101);
    store.UpdateTeamDescription(2, "Earth", "#A0FF00", 102);
    store.UpdatePlayerDescription(11, "Ace", "#101", 1, "scout");
    store.UpdatePlayerLives(11, 10);
    store.UpdatePlayerDescription(21, "Beta", "#201", 2, "heavy");
    store.UpdatePlayerLives(21, 10);
    // Player 11 is down at 30% (2400ms of 8000ms), Player 21 is up
    store.UpdatePlayerState(11, 3, false, 1000);
    store.SetFocusPlayer(0, 11);
    store.SetFocusPlayer(1, 21);

    ProtocolParser parser(store);
    TcpConsumerClient client(parser, global_cfg.host, global_cfg.port);
    MainControlWindow control_win(
        "test_vis_hud_ctrl.yaml", global_cfg, ui, store, client);

    FeedStreamManager stream_mgr([]() {
        return std::make_unique<RtspFeedReader>();
    });
    stream_mgr.SetStreamControl(&control_win);
    stream_mgr.SetFeeds(global_cfg.feeds);

    GameStateSnapshot snap = store.GetSnapshot();
    snap.game_start_time_local_ms = 1000;
    const int64_t t_30pct = 4400;  // 1000 + 3400 -> 2400ms elapsed

    // 1. Focus player index 0 (Player 11, down at 30%) renders downtime bar
    WindowConfig wcfg_focus;
    SceneConfig scene_focus;
    scene_focus.id = 91;
    wcfg_focus.id = 91;
    wcfg_focus.rect = {0, 0, 1280, 720};
    wcfg_focus.scene_id = 91;
    ElementConfig hud_focus;
    hud_focus.type = "player_hud";
    hud_focus.player_hud_template_id = 40;
    hud_focus.focus_player_index = 0;
    hud_focus.rect = {0.0f, 0.0f, 1.0f, 1.0f};
    hud_focus.background.enabled = true;
    hud_focus.background.color = "#112233";
    scene_focus.elements.push_back(hud_focus);
    ui.scenes.push_back(scene_focus);

    VisualizationWindow win_focus(wcfg_focus, ui);
    const auto batch_focus = win_focus.GenerateBatch(snap, t_30pct);
    ASSERT_EQ(batch_focus.commands.size(), 3u);  // bg + empty + full
    EXPECT_EQ(
        batch_focus.commands[1].texture_asset, kDefaultDowntimeEmptyAsset);
    EXPECT_NEAR(batch_focus.commands[1].uv_rect[2], 0.3f, 0.001f);
    EXPECT_EQ(
        batch_focus.commands[2].texture_asset, kDefaultDowntimeFullAsset);

    // 2. Focus player index 1 (Player 21, UP) renders bg but no downtime bar
    ui.scenes.back().elements[0].focus_player_index = 1;
    win_focus.SyncSceneFromUIConfig();
    const auto batch_up = win_focus.GenerateBatch(snap, t_30pct);
    ASSERT_EQ(batch_up.commands.size(), 1u);
    EXPECT_EQ(batch_up.commands[0].type, RenderCommand::Type::SolidQuad);

    // 3. Feed "GoPro 1" resolves through FeedStreamManager -> Focus Player 1 -> Player 11
    SceneConfig scene_feed;
    scene_feed.id = 92;
    WindowConfig wcfg_feed;
    wcfg_feed.id = 92;
    wcfg_feed.rect = {0, 0, 1280, 720};
    wcfg_feed.scene_id = 92;
    ElementConfig hud_feed;
    hud_feed.type = "player_hud";
    hud_feed.player_hud_template_id = 40;
    hud_feed.feed_name = "GoPro 1";
    hud_feed.rect = {0.5f, 0.0f, 0.5f, 1.0f};
    hud_feed.background.enabled = true;
    hud_feed.background.color = "#112233";
    scene_feed.elements.push_back(hud_feed);
    ui.scenes.push_back(scene_feed);

    VisualizationWindow win_feed(wcfg_feed, ui);
    win_feed.SetFeeds(global_cfg.feeds);
    win_feed.SetFeedStreamManager(&stream_mgr);
    const auto batch_feed = win_feed.GenerateBatch(snap, t_30pct);
    ASSERT_EQ(batch_feed.commands.size(), 3u);
    EXPECT_EQ(batch_feed.commands[1].texture_asset, kDefaultDowntimeEmptyAsset);
    // Located inside right half [640..1280]: x = 640 + 0.30*640 = 832
    EXPECT_FLOAT_EQ(batch_feed.commands[1].pixel_rect[0], 832.0f);

    // 4. Feed "Arena Cam" has no focus player -> resolves to nothing (even bg omitted)
    ui.scenes.back().elements[0].feed_name = "Arena Cam";
    win_feed.SyncSceneFromUIConfig();
    const auto batch_unassigned = win_feed.GenerateBatch(snap, t_30pct);
    EXPECT_TRUE(batch_unassigned.commands.empty());

    // 5. Fallback via SetFeeds alone (without FeedStreamManager) also resolves feed->player
    ui.scenes.back().elements[0].feed_name = "GoPro 1";
    VisualizationWindow win_feeds_only(wcfg_feed, ui);
    win_feeds_only.SetFeeds(global_cfg.feeds);
    const auto batch_feeds_only = win_feeds_only.GenerateBatch(snap, t_30pct);
    ASSERT_EQ(batch_feeds_only.commands.size(), 3u);
    EXPECT_EQ(
        batch_feeds_only.commands[1].texture_asset, kDefaultDowntimeEmptyAsset);

    // 6. Linked scene feed element resolves focus player from whichever feed
    //    source is currently assigned to that feed element (including nested groups)
    SceneConfig scene_linked;
    scene_linked.id = 93;
    WindowConfig wcfg_linked;
    wcfg_linked.id = 93;
    wcfg_linked.rect = {0, 0, 1280, 720};
    wcfg_linked.scene_id = 93;

    ElementConfig feed_container;
    feed_container.type = "feed";
    feed_container.name = "MainCam";
    feed_container.feed_name = "GoPro 1";  // Focus Player 1 -> Player 11 (down)
    feed_container.rect = {0.0f, 0.0f, 1.0f, 1.0f};

    ElementConfig hud_linked;
    hud_linked.type = "player_hud";
    hud_linked.player_hud_template_id = 40;
    hud_linked.feed_element_name = "MainCam";
    hud_linked.rect = {0.0f, 0.0f, 1.0f, 1.0f};
    hud_linked.background.enabled = true;
    hud_linked.background.color = "#112233";

    scene_linked.elements.push_back(feed_container);
    scene_linked.elements.push_back(hud_linked);
    ui.scenes.push_back(scene_linked);

    VisualizationWindow win_linked(wcfg_linked, ui);
    win_linked.SetFeeds(global_cfg.feeds);
    win_linked.SetFeedStreamManager(&stream_mgr);
    const auto batch_linked_gp1 = win_linked.GenerateBatch(snap, t_30pct);
    // Feed quad + bg + empty + full = 4 commands
    ASSERT_EQ(batch_linked_gp1.commands.size(), 4u);
    EXPECT_EQ(
        batch_linked_gp1.commands[2].texture_asset, kDefaultDowntimeEmptyAsset);

    // Switch the feed element dynamically to GoPro 2 (Focus Player 2 -> Player 21, UP)
    ui.scenes.back().elements[0].feed_name = "GoPro 2";
    const auto batch_linked_gp2 = win_linked.GenerateBatch(snap, t_30pct);
    // Feed quad + bg (no downtime bar since Player 21 is UP)
    ASSERT_EQ(batch_linked_gp2.commands.size(), 2u);
    EXPECT_EQ(batch_linked_gp2.commands[1].type, RenderCommand::Type::SolidQuad);

    // Switch the feed element to Arena Cam (no focus player) -> no HUD rendered
    ui.scenes.back().elements[0].feed_name = "Arena Cam";
    const auto batch_linked_none = win_linked.GenerateBatch(snap, t_30pct);
    ASSERT_EQ(batch_linked_none.commands.size(), 1u);  // Only feed quad

    // Empty feed_name on feed element -> no HUD rendered
    ui.scenes.back().elements[0].feed_name.clear();
    const auto batch_linked_empty = win_linked.GenerateBatch(snap, t_30pct);
    ASSERT_EQ(batch_linked_empty.commands.size(), 1u);

    // Feed element nested inside a group also resolves properly
    ElementConfig group_el;
    group_el.type = "group";
    group_el.rect = {0.0f, 0.0f, 1.0f, 1.0f};
    ElementConfig nested_feed;
    nested_feed.type = "feed";
    nested_feed.name = "NestedCam";
    nested_feed.feed_name = "GoPro 1";
    nested_feed.rect = {0.0f, 0.0f, 1.0f, 1.0f};
    group_el.elements.push_back(nested_feed);
    ui.scenes.back().elements[0] = group_el;
    ui.scenes.back().elements[1].feed_element_name = "NestedCam";
    const auto batch_nested = win_linked.GenerateBatch(snap, t_30pct);
    ASSERT_EQ(batch_nested.commands.size(), 4u);
    EXPECT_EQ(
        batch_nested.commands[2].texture_asset, kDefaultDowntimeEmptyAsset);

    // Missing feed_element_name -> no HUD rendered
    ui.scenes.back().elements[1].feed_element_name = "DoesNotExist";
    const auto batch_missing = win_linked.GenerateBatch(snap, t_30pct);
    ASSERT_EQ(batch_missing.commands.size(), 1u);
}

TEST(VisualizationWindowTest, PlayerHudBorderFlashesAndBallCarrier) {
    UIConfig ui;
    TemplateConfig hud_tmpl;
    hud_tmpl.id = 50;
    hud_tmpl.name = "Border HUD";
    hud_tmpl.type = "player_hud";
    hud_tmpl.aspect_ratio = {16.0f, 9.0f};

    ElementConfig border_el;
    border_el.type = "player_hud_border";
    border_el.rect = {0.0f, 0.0f, 1.0f, 1.0f};
    border_el.border_duration_hp_s = 0.5f;
    border_el.border_duration_down_s = 1.0f;
    border_el.border_max_scale = 1.2f;
    border_el.border_color_zapped_hp = "#ffff00";
    border_el.border_color_resupplied = "#ffffff";
    border_el.border_color_other = "#ff0000";
    border_el.border_color_ball_carrier = "#0000ff";
    border_el.border_ball_pulse_speed = 1.0f;
    hud_tmpl.elements.push_back(border_el);
    ui.templates.push_back(hud_tmpl);

    WindowConfig wcfg;
    SceneConfig wcfg_scene;
    wcfg_scene.id = 1;
    wcfg.rect = {0, 0, 1600, 900};
    ElementConfig hud_top;
    hud_top.type = "player_hud";
    hud_top.rect = {0.0f, 0.0f, 1.0f, 1.0f};
    hud_top.player_hud_template_id = 50;
    hud_top.focus_player_index = 0;
    wcfg_scene.elements.push_back(hud_top);

    LiveStateStore store;
    store.UpdateTeamDescription(1, "Fire", "#FF5000", 0);
    store.UpdatePlayerDescription(11, "Heavy1", "#P1", 1, "heavy");
    store.UpdatePlayerHitpoints(11, 3);
    store.UpdatePlayerLives(11, 10);
    store.SetFocusPlayer(0, 11);

    VisualizationWindow win(wcfg, ui);
    win.SetScene(wcfg_scene);

    // 1. No flashes yet -> no border commands emitted
    {
        const auto snap = store.GetSnapshot();
        const auto batch = win.GenerateBatch(snap, 1000);
        EXPECT_TRUE(batch.commands.empty());
    }

    // 2. HP drops 3 -> 2 at t=2000ms -> ZappedHp flash (#ffff00, duration 500ms)
    store.SetLatestEventTimeMs(2000);
    store.UpdatePlayerHitpoints(11, 2);
    {
        const auto snap = store.GetSnapshot();
        // At t=2250ms (50% progress): fade_alpha=0.5, scale=1.1
        const auto batch = win.GenerateBatch(snap, 2250);
        ASSERT_EQ(batch.commands.size(), 1u);
        const auto& cmd = batch.commands[0];
        EXPECT_EQ(cmd.type, RenderCommand::Type::TexturedQuad);
        EXPECT_EQ(cmd.texture_asset, kDefaultHitBorderAsset);
        EXPECT_NEAR(cmd.opacity, 0.5f, 1e-4f);
        EXPECT_NEAR(cmd.color_rgba[0], 1.0f, 1e-4f);
        EXPECT_NEAR(cmd.color_rgba[1], 1.0f, 1e-4f);
        EXPECT_NEAR(cmd.color_rgba[2], 0.0f, 1e-4f);
        // 1600 * 1.1 = 1760 wide, centered -> x = -80
        EXPECT_NEAR(cmd.pixel_rect[0], -80.0f, 1e-3f);
        EXPECT_NEAR(cmd.pixel_rect[2], 1760.0f, 1e-3f);

        // After 500ms (t=2500ms), HP flash has expired
        const auto expired = win.GenerateBatch(snap, 2500);
        EXPECT_TRUE(expired.commands.empty());
    }

    // 3. Downed by resupply at t=3000ms -> Resupplied flash (#ffffff, 1000ms)
    store.SetLatestEventTimeMs(3000);
    store.UpdatePlayerState(11, 3, true, 3000);
    {
        const auto snap = store.GetSnapshot();
        const auto batch = win.GenerateBatch(snap, 3500);
        ASSERT_EQ(batch.commands.size(), 1u);
        EXPECT_NEAR(batch.commands[0].color_rgba[0], 1.0f, 1e-4f);
        EXPECT_NEAR(batch.commands[0].color_rgba[1], 1.0f, 1e-4f);
        EXPECT_NEAR(batch.commands[0].color_rgba[2], 1.0f, 1e-4f);
        EXPECT_NEAR(batch.commands[0].opacity, 0.5f, 1e-4f);
    }

    // 4. Laserball ball carrier pulsing (#0000ff)
    store.SetBallCarrier(11);
    {
        const auto snap = store.GetSnapshot();
        // At t=5000ms (past earlier flashes): phase=10*pi -> sin=0 -> pulse=0.5
        const auto batch = win.GenerateBatch(snap, 5000);
        ASSERT_EQ(batch.commands.size(), 1u);
        EXPECT_NEAR(batch.commands[0].color_rgba[0], 0.0f, 1e-4f);
        EXPECT_NEAR(batch.commands[0].color_rgba[1], 0.0f, 1e-4f);
        EXPECT_NEAR(batch.commands[0].color_rgba[2], 1.0f, 1e-4f);
        EXPECT_NEAR(batch.commands[0].opacity, 0.65f, 1e-4f);
    }
}

TEST(VisualizationWindowTest, PlayerHudBorderFlashesWithSteadyClockTime) {
    UIConfig ui;
    TemplateConfig hud_tmpl;
    hud_tmpl.id = 52;
    hud_tmpl.name = "Steady Border HUD";
    hud_tmpl.type = "player_hud";
    hud_tmpl.aspect_ratio = {16.0f, 9.0f};

    ElementConfig border_el;
    border_el.type = "player_hud_border";
    border_el.rect = {0.0f, 0.0f, 1.0f, 1.0f};
    border_el.border_duration_hp_s = 0.5f;
    border_el.border_duration_down_s = 1.0f;
    border_el.border_max_scale = 1.2f;
    hud_tmpl.elements.push_back(border_el);
    ui.templates.push_back(hud_tmpl);

    WindowConfig wcfg;
    SceneConfig wcfg_scene;
    wcfg_scene.id = 1;
    wcfg.rect = {0, 0, 1600, 900};
    ElementConfig hud_top;
    hud_top.type = "player_hud";
    hud_top.rect = {0.0f, 0.0f, 1.0f, 1.0f};
    hud_top.player_hud_template_id = 52;
    hud_top.focus_player_index = 0;
    wcfg_scene.elements.push_back(hud_top);

    LiveStateStore store;
    store.UpdateTeamDescription(1, "Fire", "#FF5000", 0);
    store.UpdatePlayerDescription(11, "Heavy1", "#P1", 1, "heavy");
    store.UpdatePlayerHitpoints(11, 3);
    store.UpdatePlayerLives(11, 10);
    store.SetFocusPlayer(0, 11);

    // Simulate steady-clock epoch (e.g. 500,000,000 ms) while game time is 2000ms
    store.SetLatestEventTimeMs(2000);
    store.UpdatePlayerHitpoints(11, 2);
    auto snap = store.GetSnapshot();
    snap.game_start_time_local_ms = 500000000 - 2000;

    VisualizationWindow win(wcfg, ui);
    win.SetScene(wcfg_scene);

    // At steady clock = 500,000,250 ms -> game elapsed = 2250ms (50% of 500ms)
    const auto active_batch = win.GenerateBatch(snap, 500000250);
    ASSERT_EQ(active_batch.commands.size(), 1u);
    EXPECT_NEAR(active_batch.commands[0].opacity, 0.5f, 1e-4f);

    // At steady clock = 500,000,600 ms -> game elapsed = 2600ms (expired)
    const auto expired_batch = win.GenerateBatch(snap, 500000600);
    EXPECT_TRUE(expired_batch.commands.empty());
}

TEST(LiveStateStoreTest, ResettableReplenishesAndPreservesDamageOnUp) {
    LiveStateStore store;
    store.UpdateTeamDescription(1, "Fire", "#FF5000", 0);
    store.UpdatePlayerDescription(11, "Cmd1", "#P1", 1, "commander");
    store.UpdatePlayerLives(11, 15);
    store.UpdatePlayerHitpoints(11, 3);

    // Down (safe, state 3) -> hitpoints = 0
    store.UpdatePlayerState(11, 3, false, 1000);
    EXPECT_EQ(store.GetSnapshot().players.at(11).hitpoints, 0);

    // Resettable (state 2) -> replenishes to 3
    store.UpdatePlayerState(11, 2, false, 5000);
    EXPECT_EQ(store.GetSnapshot().players.at(11).hitpoints, 3);

    // Zapped while resettable -> hitpoints = 2 (accepted in state 2)
    store.SetLatestEventTimeMs(6000);
    store.UpdatePlayerHitpoints(11, 2);
    EXPECT_EQ(store.GetSnapshot().players.at(11).hitpoints, 2);

    // Come back up (state 0) -> preserves 2 hitpoints
    store.UpdatePlayerState(11, 0, false, 9000);
    EXPECT_EQ(store.GetSnapshot().players.at(11).hitpoints, 2);

    // Direct 3 -> 0 transition without HP packet restores max HP (3), not 1
    store.UpdatePlayerState(11, 3, false, 10000);
    EXPECT_EQ(store.GetSnapshot().players.at(11).hitpoints, 0);
    store.UpdatePlayerState(11, 0, false, 18000);
    EXPECT_EQ(store.GetSnapshot().players.at(11).hitpoints, 3);
}

TEST(VisualizationWindowTest, PlayerHudShowsDamagedResettableHitpointsDimmed) {
    UIConfig ui;
    TemplateConfig hud_tmpl;
    hud_tmpl.id = 53;
    hud_tmpl.name = "HP HUD";
    hud_tmpl.type = "player_hud";
    hud_tmpl.aspect_ratio = {16.0f, 9.0f};

    ElementConfig hp_el;
    hp_el.type = "player_hitpoints";
    hp_el.render_mode = "circle";
    hp_el.rect = {0.1f, 0.8f, 0.2f, 0.1f};
    hud_tmpl.elements.push_back(hp_el);
    ui.templates.push_back(hud_tmpl);

    WindowConfig wcfg;
    SceneConfig wcfg_scene;
    wcfg_scene.id = 1;
    wcfg.rect = {0, 0, 1600, 900};
    ElementConfig hud_top;
    hud_top.type = "player_hud";
    hud_top.rect = {0.0f, 0.0f, 1.0f, 1.0f};
    hud_top.player_hud_template_id = 53;
    hud_top.focus_player_index = 0;
    wcfg_scene.elements.push_back(hud_top);

    LiveStateStore store;
    store.UpdateTeamDescription(1, "Fire", "#FF5000", 0);
    store.UpdatePlayerDescription(11, "Cmd1", "#P1", 1, "commander");
    store.UpdatePlayerLives(11, 15);
    store.UpdatePlayerHitpoints(11, 3);
    store.SetFocusPlayer(0, 11);

    // Downed -> Resettable -> Zapped by scout (2 HP) -> duplicate state 2
    store.UpdatePlayerState(11, 3, false, 1000);
    store.UpdatePlayerState(11, 2, false, 5000);
    store.SetLatestEventTimeMs(5500);
    store.UpdatePlayerHitpoints(11, 2);
    store.UpdatePlayerState(11, 2, false, 6000);

    VisualizationWindow win(wcfg, ui);
    win.SetScene(wcfg_scene);
    const auto batch = win.GenerateBatch(store.GetSnapshot(), 6000);

    // 2 arcs + 1 shield icon + 1 text ("2/3") = 4 commands
    ASSERT_EQ(batch.commands.size(), 4u);
    EXPECT_EQ(batch.commands[3].type, RenderCommand::Type::Text);
    EXPECT_EQ(batch.commands[3].text, "2/3");
    EXPECT_EQ(batch.commands[3].hex_color, "#265728");
    EXPECT_NEAR(
        batch.commands[0].color_rgba[1], (175.0f / 255.0f) * 0.5f, 0.005f);
}

TEST(VisualizationWindowTest, PlayerHudPlayerEventsRendersForFocusPlayerOnly) {
    UIConfig ui;
    TemplateConfig hud_tmpl;
    hud_tmpl.id = 51;
    hud_tmpl.name = "Events HUD";
    hud_tmpl.type = "player_hud";
    hud_tmpl.aspect_ratio = {16.0f, 9.0f};

    ElementConfig ev_el;
    ev_el.type = "player_hud_player_events";
    ev_el.rect = {0.05f, 0.25f, 0.50f, 0.30f};
    ev_el.lines = 3;
    ev_el.display_time = 2.0f;
    ev_el.fadeout_time = 1.0f;
    hud_tmpl.elements.push_back(ev_el);
    ui.templates.push_back(hud_tmpl);

    WindowConfig wcfg;
    SceneConfig wcfg_scene;
    wcfg_scene.id = 1;
    wcfg.rect = {0, 0, 1600, 900};
    ElementConfig hud_top;
    hud_top.type = "player_hud";
    hud_top.rect = {0.0f, 0.0f, 1.0f, 1.0f};
    hud_top.player_hud_template_id = 51;
    hud_top.focus_player_index = 0;
    wcfg_scene.elements.push_back(hud_top);

    LiveStateStore store;
    store.UpdateTeamDescription(1, "Fire", "#FF5000", 0);
    store.UpdatePlayerDescription(11, "FocusOne", "#P1", 1, "scout");
    store.UpdatePlayerDescription(12, "OtherTwo", "#P2", 1, "heavy");
    store.SetFocusPlayer(0, 11);

    // Events for player 11 and player 12
    store.AddPlayerEventItem(11, 1, 1000, "Zapped Player2");
    store.AddPlayerEventItem(12, 2, 1100, "Other player event");
    store.AddPlayerEventItem(11, 1, 1500, "Zapped x2 Player2");
    store.AddPlayerEventItem(11, 3, 2000, "Activated rapid fire");

    VisualizationWindow win(wcfg, ui);
    win.SetScene(wcfg_scene);
    const auto snap = store.GetSnapshot();

    // At t=2500ms, focus player 11 sees both of their events, not player 12's
    const auto batch = win.GenerateBatch(snap, 2500);
    bool found_zapped_x2 = false;
    bool found_rapid_fire = false;
    bool found_other_player = false;
    for (const auto& cmd : batch.commands) {
        if (cmd.type == RenderCommand::Type::Text) {
            if (cmd.text.find("Zapped x2 Player2") != std::string::npos) {
                found_zapped_x2 = true;
            }
            if (cmd.text.find("Activated rapid fire") != std::string::npos) {
                found_rapid_fire = true;
            }
            if (cmd.text.find("Other player event") != std::string::npos) {
                found_other_player = true;
            }
        }
    }
    EXPECT_TRUE(found_zapped_x2);
    EXPECT_TRUE(found_rapid_fire);
    EXPECT_FALSE(found_other_player);

    // After display_time (2.0s) + fadeout_time (1.0s) from t=2000ms -> expired
    const auto expired = win.GenerateBatch(snap, 5500);
    for (const auto& cmd : expired.commands) {
        EXPECT_NE(cmd.type, RenderCommand::Type::Text);
    }
}

TEST(VisualizationWindowTest, PlayerHudRendersPlayerAndTeamElements) {
    UIConfig ui;
    TemplateConfig hud_tmpl;
    hud_tmpl.id = 52;
    hud_tmpl.name = "Full Player HUD";
    hud_tmpl.type = "player_hud";
    hud_tmpl.aspect_ratio = {16.0f, 9.0f};

    const char* const kTypes[] = {
        "player_name",
        "player_role",
        "player_profile_picture",
        "team_name",
        "team_logo",
        "player_score",
        "player_lives",
        "player_ammo",
        "player_missiles",
        "player_hitpoints",
        "player_special_points",
        "player_goals",
        "player_assists",
        "player_clears",
        "player_steals",
        "player_zaps",
        "player_medic_hits",
        "player_shots_fired",
        "player_shots_landed",
        "player_accuracy",
        "player_accuracy_string",
        "missiles_fired",
        "missiles_landed",
        "missile_accuracy_string",
        "nukes_activated",
        "nukes_detonated"
    };
    for (const char* t : kTypes) {
        ElementConfig el;
        el.type = t;
        el.rect = {0.05f, 0.05f, 0.20f, 0.08f};
        hud_tmpl.elements.push_back(el);
    }
    ui.templates.push_back(hud_tmpl);

    WindowConfig wcfg;
    SceneConfig wcfg_scene;
    wcfg_scene.id = 1;
    wcfg.rect = {0, 0, 1600, 900};
    ElementConfig hud_top;
    hud_top.type = "player_hud";
    hud_top.rect = {0.0f, 0.0f, 1.0f, 1.0f};
    hud_top.player_hud_template_id = 52;
    hud_top.focus_player_index = 0;
    wcfg_scene.elements.push_back(hud_top);

    LiveStateStore store;
    store.UpdateTeamDescription(1, "Fire", "#FF5000", 0);
    store.UpdatePlayerDescription(11, "FocusCmdr", "#P1", 1, "commander");
    store.SetFocusPlayer(0, 11);

    auto snap = store.GetSnapshot();
    auto& p = snap.players.at(11);
    p.score = 12345;
    p.lives = 14;
    p.shots = 29;
    p.missiles = 4;
    p.hitpoints = 2;
    p.special_points = 45;
    p.goals = 3;
    p.assists = 2;
    p.clears = 1;
    p.steals = 6;
    p.blocks = 7;
    p.medic_hits = "4";
    p.shots_fired = 40;
    p.shots_hit = 10;
    p.accuracy = "25%";
    p.missiles_fired = 5;
    p.missiles_landed = 3;
    p.nukes_activated = 2;
    p.nukes_detonated = 1;
    p.picture_url = "https://example.com/focus.png";
    p.team_logo_url = "https://example.com/team_logo.png";
    p.team_name = "Fire Squad";

    VisualizationWindow win(wcfg, ui);
    win.SetScene(wcfg_scene);
    const auto batch = win.GenerateBatch(snap, 1000);

    auto has_text = [&](const std::string& needle) {
        return std::any_of(
            batch.commands.begin(),
            batch.commands.end(),
            [&](const RenderCommand& cmd) {
                return cmd.type == RenderCommand::Type::Text &&
                    cmd.text == needle;
            });
    };
    auto has_texture = [&](const std::string& asset) {
        return std::any_of(
            batch.commands.begin(),
            batch.commands.end(),
            [&](const RenderCommand& cmd) {
                return cmd.type == RenderCommand::Type::TexturedQuad &&
                    cmd.texture_asset == asset;
            });
    };

    EXPECT_TRUE(has_text("FocusCmdr"));
    EXPECT_TRUE(has_texture("assets/sm5/commander.png"));
    EXPECT_TRUE(has_texture("https://example.com/focus.png"));
    EXPECT_TRUE(has_text("Fire Squad"));
    EXPECT_TRUE(has_texture("https://example.com/team_logo.png"));
    EXPECT_TRUE(has_text("12345"));
    EXPECT_TRUE(has_text("14"));
    EXPECT_TRUE(has_text("29"));
    EXPECT_TRUE(has_text("4"));
    EXPECT_TRUE(has_text("2"));
    EXPECT_TRUE(has_text("45"));
    EXPECT_TRUE(has_text("3"));
    EXPECT_TRUE(has_text("6"));
    EXPECT_TRUE(has_text("7"));
    EXPECT_TRUE(has_text("40"));
    EXPECT_TRUE(has_text("10"));
    EXPECT_TRUE(has_text("25%"));
    EXPECT_TRUE(has_text("10/40 (25%)"));
    EXPECT_TRUE(has_text("5"));
    EXPECT_TRUE(has_text("3/5"));
    EXPECT_TRUE(has_text("1"));
}

TEST(
    VisualizationWindowTest,
    PlayerHudRendersUserTextAndUserImageInFocusPlayerContext) {
    UIConfig ui;
    TemplateConfig hud_tmpl;
    hud_tmpl.id = 53;
    hud_tmpl.name = "Focus User Elements HUD";
    hud_tmpl.type = "player_hud";
    hud_tmpl.aspect_ratio = {16.0f, 9.0f};

    ElementConfig ut;
    ut.type = "user_text";
    ut.rect = {0.05f, 0.05f, 0.60f, 0.12f};
    ut.text = "{player_name} ({team_name}: {team_score}) - {player_score} [{game_type}]";
    hud_tmpl.elements.push_back(ut);

    ElementConfig uimg;
    uimg.type = "user_image";
    uimg.rect = {0.70f, 0.05f, 0.25f, 0.25f};
    uimg.image_file = "assets/custom_badge.png";
    uimg.fit = "crop";
    uimg.opacity = 0.8f;
    uimg.aliasing = "nearest";
    uimg.tint_team_color = 1.0f;
    hud_tmpl.elements.push_back(uimg);

    ui.templates.push_back(hud_tmpl);

    WindowConfig wcfg;
    SceneConfig wcfg_scene;
    wcfg_scene.id = 1;
    wcfg.rect = {0, 0, 1600, 900};

    ElementConfig hud_top;
    hud_top.type = "player_hud";
    hud_top.rect = {0.0f, 0.0f, 1.0f, 1.0f};
    hud_top.player_hud_template_id = 53;
    hud_top.focus_player_index = 0;
    wcfg_scene.elements.push_back(hud_top);

    LiveStateStore store;
    store.SetGameType("SM5", 900);
    store.UpdateTeamDescription(1, "Fire", "#FF0000", 0);
    store.UpdateTeamScore(1, 12000);
    store.UpdateTeamDescription(2, "Earth", "#00FF00", 0);
    store.UpdateTeamScore(2, 9500);
    store.UpdatePlayerDescription(11, "AlphaFocus", "#P1", 1, "commander");
    store.UpdatePlayerLives(11, 10);
    store.UpdatePlayerScore(11, 4500);
    store.UpdatePlayerDescription(21, "BravoOther", "#P2", 2, "scout");
    store.UpdatePlayerLives(21, 10);
    store.UpdatePlayerScore(21, 3100);
    store.SetFocusPlayer(0, 11);

    VisualizationWindow win(wcfg, ui);
    win.SetScene(wcfg_scene);
    const auto batch1 = win.GenerateBatch(store.GetSnapshot(), 1000);

    bool found_text = false;
    bool found_img = false;
    for (const auto& cmd : batch1.commands) {
        if (cmd.type == RenderCommand::Type::Text &&
            cmd.text == "AlphaFocus (Fire: 12000) - 4500 [SM5]") {
            found_text = true;
            // Team 1 red tint stored in hex_color for Text commands.
            EXPECT_EQ(cmd.hex_color, "#ff0000");
        }
        if (cmd.type == RenderCommand::Type::TexturedQuad &&
            cmd.texture_asset == "assets/custom_badge.png") {
            found_img = true;
            EXPECT_EQ(cmd.fit, "crop");
            EXPECT_FLOAT_EQ(cmd.opacity, 0.8f);
            EXPECT_EQ(cmd.aliasing, "nearest");
            EXPECT_FLOAT_EQ(cmd.color_rgba[0], 1.0f);
            EXPECT_FLOAT_EQ(cmd.color_rgba[1], 0.0f);
            EXPECT_FLOAT_EQ(cmd.color_rgba[2], 0.0f);
        }
    }
    EXPECT_TRUE(found_text);
    EXPECT_TRUE(found_img);

    // Switching focus player to team 2 updates text and team-tinted user_image.
    store.SetFocusPlayer(0, 21);
    const auto batch2 = win.GenerateBatch(store.GetSnapshot(), 1000);
    bool found_text2 = false;
    bool found_img2 = false;
    for (const auto& cmd : batch2.commands) {
        if (cmd.type == RenderCommand::Type::Text &&
            cmd.text == "BravoOther (Earth: 9500) - 3100 [SM5]") {
            found_text2 = true;
        }
        if (cmd.type == RenderCommand::Type::TexturedQuad &&
            cmd.texture_asset == "assets/custom_badge.png") {
            found_img2 = true;
            EXPECT_FLOAT_EQ(cmd.color_rgba[0], 0.0f);
            EXPECT_FLOAT_EQ(cmd.color_rgba[1], 1.0f);
            EXPECT_FLOAT_EQ(cmd.color_rgba[2], 0.0f);
        }
    }
    EXPECT_TRUE(found_text2);
    EXPECT_TRUE(found_img2);

    // Template preview mode also evaluates user_text and user_image for focus player.
    win.SetPreviewTemplate(hud_tmpl);
    const auto preview_batch = win.GenerateBatch(store.GetSnapshot(), 1000);
    const bool preview_has_text = std::any_of(
        preview_batch.commands.begin(),
        preview_batch.commands.end(),
        [](const RenderCommand& cmd) {
            return cmd.type == RenderCommand::Type::Text &&
                cmd.text == "BravoOther (Earth: 9500) - 3100 [SM5]";
        });
    const bool preview_has_img = std::any_of(
        preview_batch.commands.begin(),
        preview_batch.commands.end(),
        [](const RenderCommand& cmd) {
            return cmd.type == RenderCommand::Type::TexturedQuad &&
                cmd.texture_asset == "assets/custom_badge.png";
        });
    EXPECT_TRUE(preview_has_text);
    EXPECT_TRUE(preview_has_img);
}

TEST(VisualizationWindowTest, TeamScoreElementRendersWithTeamIndexAndCustomText) {
    UIConfig ui;
    WindowConfig wcfg;
    SceneConfig wcfg_scene;
    wcfg_scene.id = 1;
    wcfg.id = 82;
    wcfg.rect = {0, 0, 1000, 1000};

    ElementConfig score0;
    score0.type = "team_score";
    score0.team_index = 0;
    score0.rect = {0.0f, 0.0f, 0.3f, 0.1f};
    wcfg_scene.elements.push_back(score0);

    ElementConfig score1;
    score1.type = "team_score";
    score1.team_index = 1;
    score1.text = "{team_name}: {team_score}";
    score1.text_tint_team_color = 0.0f;
    score1.rect = {0.0f, 0.2f, 0.3f, 0.1f};
    wcfg_scene.elements.push_back(score1);

    ElementConfig score_default;
    score_default.type = "team_score";
    score_default.team_index = -1;
    score_default.rect = {0.0f, 0.4f, 0.3f, 0.1f};
    wcfg_scene.elements.push_back(score_default);

    ElementConfig score_missing;
    score_missing.type = "team_score";
    score_missing.team_index = 4;
    score_missing.rect = {0.0f, 0.6f, 0.3f, 0.1f};
    wcfg_scene.elements.push_back(score_missing);

    GameStateSnapshot state;
    state.teams[1] = TeamSnapshot{1, "Fire", "#ff0000", 12340, 0, {11}};
    state.teams[2] = TeamSnapshot{2, "Ice", "#0000ff", 9870, 0, {21}};

    VisualizationWindow win(wcfg, ui);
    win.SetScene(wcfg_scene);
    const auto batch = win.GenerateBatch(state);

    ASSERT_EQ(batch.commands.size(), 3u);
    EXPECT_EQ(batch.commands[0].type, RenderCommand::Type::Text);
    EXPECT_EQ(batch.commands[0].text, "12340");
    EXPECT_EQ(batch.commands[0].hex_color, "#ff0000");

    EXPECT_EQ(batch.commands[1].type, RenderCommand::Type::Text);
    EXPECT_EQ(batch.commands[1].text, "Ice: 9870");
    EXPECT_EQ(batch.commands[1].hex_color, "#ffffff");

    EXPECT_EQ(batch.commands[2].type, RenderCommand::Type::Text);
    EXPECT_EQ(batch.commands[2].text, "12340");
    EXPECT_EQ(batch.commands[2].hex_color, "#ff0000");
}

TEST(
    VisualizationWindowTest,
    DowntimeBarSimpleLineInScorecardRowRendersYellowAndRedProgress) {
    UIConfig ui;
    TemplateConfig row_tmpl;
    row_tmpl.id = 91;
    row_tmpl.name = "Row With Downtime";
    row_tmpl.type = "scorecard_row";
    row_tmpl.aspect_ratio = {10.0f, 1.0f};

    ElementConfig bar;
    bar.type = "player_hud_downtime_bar";
    bar.render_mode = "simple_line";
    bar.opacity = 0.8f;
    bar.rect = {0.0f, 0.0f, 1.0f, 1.0f};
    row_tmpl.elements.push_back(bar);
    ui.templates.push_back(row_tmpl);

    WindowConfig wcfg;
    SceneConfig wcfg_scene;
    wcfg_scene.id = 1;
    wcfg.id = 92;
    wcfg.rect = {0, 0, 1000, 100};

    ElementConfig sc;
    sc.type = "team_scorecard";
    sc.team_index = 0;
    sc.row_template_id = 91;
    sc.rect = {0.0f, 0.0f, 1.0f, 1.0f};
    wcfg_scene.elements.push_back(sc);

    GameStateSnapshot state;
    state.game_type = "SM5";
    state.teams[1] = TeamSnapshot{1, "Red", "#ff0000", 1000, 0, {11}};

    PlayerSnapshot p;
    p.id = 11;
    p.name = "Alpha";
    p.team_id = 1;
    p.state = 2;
    p.lives = 1;
    p.down_by_resupply = false;
    p.downtime_start_ms = 10000;
    state.players[11] = p;

    VisualizationWindow win(wcfg, ui);
    win.SetScene(wcfg_scene);

    // At 25% progress (2000ms of 8000ms), visible region is [0.25*W, W]:
    // yellow [0.25*W, 0.50*W] and red [0.50*W, W].
    const auto batch_early = win.GenerateBatch(state, 12000);
    ASSERT_EQ(batch_early.commands.size(), 2u);
    const float row_w = batch_early.commands[1].pixel_rect[0] * 2.0f;
    EXPECT_GT(row_w, 0.0f);
    EXPECT_EQ(batch_early.commands[0].type, RenderCommand::Type::SolidQuad);
    EXPECT_FLOAT_EQ(batch_early.commands[0].pixel_rect[0], row_w * 0.25f);
    EXPECT_FLOAT_EQ(batch_early.commands[0].pixel_rect[2], row_w * 0.25f);
    EXPECT_FLOAT_EQ(batch_early.commands[0].color_rgba[0], 1.0f);
    EXPECT_FLOAT_EQ(batch_early.commands[0].color_rgba[1], 1.0f);
    EXPECT_FLOAT_EQ(batch_early.commands[0].color_rgba[2], 0.0f);
    EXPECT_FLOAT_EQ(batch_early.commands[0].color_rgba[3], 0.8f);

    EXPECT_EQ(batch_early.commands[1].type, RenderCommand::Type::SolidQuad);
    EXPECT_FLOAT_EQ(batch_early.commands[1].pixel_rect[0], row_w * 0.50f);
    EXPECT_FLOAT_EQ(batch_early.commands[1].pixel_rect[2], row_w * 0.50f);
    EXPECT_FLOAT_EQ(batch_early.commands[1].color_rgba[0], 1.0f);
    EXPECT_FLOAT_EQ(batch_early.commands[1].color_rgba[1], 0.0f);
    EXPECT_FLOAT_EQ(batch_early.commands[1].color_rgba[2], 0.0f);
    EXPECT_FLOAT_EQ(batch_early.commands[1].color_rgba[3], 0.8f);

    // At 75% progress (6000ms of 8000ms), only rightmost red [0.75*W, W] remains.
    const auto batch_late = win.GenerateBatch(state, 16000);
    ASSERT_EQ(batch_late.commands.size(), 1u);
    EXPECT_EQ(batch_late.commands[0].type, RenderCommand::Type::SolidQuad);
    EXPECT_FLOAT_EQ(batch_late.commands[0].pixel_rect[0], row_w * 0.75f);
    EXPECT_FLOAT_EQ(batch_late.commands[0].pixel_rect[2], row_w * 0.25f);
    EXPECT_FLOAT_EQ(batch_late.commands[0].color_rgba[0], 1.0f);
    EXPECT_FLOAT_EQ(batch_late.commands[0].color_rgba[1], 0.0f);
    EXPECT_FLOAT_EQ(batch_late.commands[0].color_rgba[2], 0.0f);
}

TEST(
    VisualizationWindowTest,
    SwitchSceneAndTransitionInterpolatesNamedElements) {
    UIConfig ui;

    SceneConfig scene_a;
    scene_a.id = 1;
    scene_a.name = "In-Game";
    ElementConfig shared_a;
    shared_a.type = "user_text";
    shared_a.name = "shared_title";
    shared_a.text = "Title";
    shared_a.rect = {0.1f, 0.1f, 0.2f, 0.1f};
    ElementConfig old_only;
    old_only.type = "user_text";
    old_only.name = "old_only";
    old_only.text = "Old";
    old_only.rect = {0.0f, 0.5f, 0.2f, 0.1f};
    scene_a.elements = {shared_a, old_only};

    SceneConfig scene_b;
    scene_b.id = 2;
    scene_b.name = "Post-Game";
    ElementConfig shared_b = shared_a;
    shared_b.rect = {0.5f, 0.5f, 0.4f, 0.2f};
    ElementConfig new_only;
    new_only.type = "user_text";
    new_only.name = "new_only";
    new_only.text = "New";
    new_only.rect = {0.0f, 0.8f, 0.2f, 0.1f};
    scene_b.elements = {shared_b, new_only};

    ui.scenes = {scene_a, scene_b};

    WindowConfig wcfg;
    wcfg.id = 1;
    wcfg.title = "Main";
    wcfg.rect = {0, 0, 1600, 900};
    wcfg.scene_id = 1;

    VisualizationWindow win(wcfg, ui);
    EXPECT_EQ(win.GetActiveSceneId(), 1);
    EXPECT_FALSE(win.IsTransitioning());

    // Instant switch to scene 2 and back to scene 1
    EXPECT_TRUE(win.SwitchScene(2));
    EXPECT_EQ(win.GetActiveSceneId(), 2);
    EXPECT_FALSE(win.SwitchScene(999));
    EXPECT_TRUE(win.SwitchScene(1));

    // Transition from scene 1 to scene 2 over 1.0s starting at t = 1000ms
    EXPECT_TRUE(win.TransitionToScene(2, 1.0f, 1000));
    EXPECT_TRUE(win.IsTransitioning());

    GameStateSnapshot state;
    // At midpoint t = 1500ms (alpha = 0.5):
    // - "old_only" fades out (alpha 0.5)
    // - "shared_title" is rendered once at interpolated rect [0.3, 0.3, 0.3, 0.15]
    // - "new_only" fades in (alpha 0.5)
    const RenderBatch mid = win.GenerateBatch(state, 1500);
    ASSERT_EQ(mid.commands.size(), 3u);

    auto find_cmd = [&](const std::string& text) -> const RenderCommand* {
        for (const auto& cmd : mid.commands) {
            if (cmd.text == text) return &cmd;
        }
        return nullptr;
    };

    const RenderCommand* old_cmd = find_cmd("Old");
    const RenderCommand* shared_cmd = find_cmd("Title");
    const RenderCommand* new_cmd = find_cmd("New");
    ASSERT_NE(old_cmd, nullptr);
    ASSERT_NE(shared_cmd, nullptr);
    ASSERT_NE(new_cmd, nullptr);

    EXPECT_FLOAT_EQ(old_cmd->color_rgba[3], 0.5f);
    EXPECT_FLOAT_EQ(new_cmd->color_rgba[3], 0.5f);
    EXPECT_FLOAT_EQ(shared_cmd->color_rgba[3], 1.0f);
    // 1600x900 window -> unit_w = 1600, unit_h = 900
    EXPECT_FLOAT_EQ(shared_cmd->pixel_rect[0], 0.3f * 1600.0f);
    EXPECT_FLOAT_EQ(shared_cmd->pixel_rect[1], 0.3f * 900.0f);
    EXPECT_FLOAT_EQ(shared_cmd->pixel_rect[2], 0.3f * 1600.0f);
    EXPECT_FLOAT_EQ(shared_cmd->pixel_rect[3], 0.15f * 900.0f);

    // At t = 2000ms, transition completes
    const RenderBatch end = win.GenerateBatch(state, 2000);
    EXPECT_FALSE(win.IsTransitioning());
    ASSERT_EQ(end.commands.size(), 2u);
}

TEST(
    VisualizationWindowTest,
    ScorecardRowSupportsUserTextAndUserImageInPlayerAndTeamContext) {
    UIConfig ui;

    TemplateConfig row_tmpl;
    row_tmpl.id = 77;
    row_tmpl.name = "RowWithUserElems";
    row_tmpl.type = "scorecard_row";
    row_tmpl.aspect_ratio = {8.0f, 1.0f};

    ElementConfig utext;
    utext.type = "user_text";
    utext.text =
        "{team_name}: {player_name} ({player_score}) "
        "[{player_total_games_this_format_center}/"
        "{player_total_games_this_format}]";
    utext.rect = {0.0f, 0.0f, 0.7f, 1.0f};
    row_tmpl.elements.push_back(utext);

    ElementConfig uimg;
    uimg.type = "user_image";
    uimg.image_file = "assets/badge.png";
    uimg.tint_team_color = 1.0f;
    uimg.rect = {0.75f, 0.0f, 0.25f, 1.0f};
    row_tmpl.elements.push_back(uimg);

    ui.templates.push_back(row_tmpl);

    SceneConfig scene;
    scene.id = 1;
    ElementConfig sc;
    sc.type = "team_scorecard";
    sc.team_index = 0;
    sc.row_template_id = 77;
    sc.rect = {0.0f, 0.0f, 0.8f, 0.5f};
    scene.elements.push_back(sc);
    ui.scenes.push_back(scene);

    WindowConfig wcfg;
    wcfg.id = 1;
    wcfg.rect = {0, 0, 1280, 720};
    wcfg.scene_id = 1;

    GameStateSnapshot state;
    state.in_session = true;
    state.game_type = "SM5";
    state.center_name = "Syracuse";
    TeamSnapshot team;
    team.id = 1;
    team.name = "Red";
    team.rgb = "#ff0000";
    team.score = 4200;
    team.player_ids = {10};
    state.teams[1] = team;
    state.team_rankings = {1};

    PlayerSnapshot player;
    player.id = 10;
    player.team_id = 1;
    player.team_name = "Red";
    player.name = "Alpha";
    player.score = 1500;
    player.lives = 5;
    player.state = 0;
    MemberDetails md;
    MemberCentreDetails mc;
    mc.name = "The Fun Warehouse, Syracuse";
    mc.missions = 200;
    mc.summary.push_back({"Space Marines", 120, "", 0, 0});
    MemberCentreDetails mc2;
    mc2.name = "Loveland Laser Tag Fun Center";
    mc2.missions = 300;
    mc2.summary.push_back({"Space Marines", 250, "", 0, 0});
    md.centres = {mc, mc2};
    player.member_details = md;
    state.players[10] = player;

    VisualizationWindow win(wcfg, ui);
    const RenderBatch batch = win.GenerateBatch(state, 1000);
    ASSERT_EQ(batch.commands.size(), 2u);
    EXPECT_EQ(batch.commands[0].type, RenderCommand::Type::Text);
    EXPECT_EQ(batch.commands[0].text, "Red: Alpha (1500) [120/370]");
    EXPECT_EQ(batch.commands[1].type, RenderCommand::Type::TexturedQuad);
    EXPECT_EQ(batch.commands[1].texture_asset, "assets/badge.png");
    EXPECT_FLOAT_EQ(batch.commands[1].color_rgba[0], 1.0f);
    EXPECT_FLOAT_EQ(batch.commands[1].color_rgba[1], 0.0f);
    EXPECT_FLOAT_EQ(batch.commands[1].color_rgba[2], 0.0f);
}

TEST(VisualizationWindowTest, GroupRendersBackgroundBorderAndOffsetChildren) {
    UIConfig ui;
    SceneConfig scene;
    scene.id = 1;
    scene.name = "Group Scene";

    ElementConfig group;
    group.type = "group";
    group.rect = {0.25f, 0.25f, 0.50f, 0.50f};
    group.background.enabled = true;
    group.background.color = "#102030";
    group.border.color = "#ffffff";
    group.border.thickness = 0.005f;

    ElementConfig child;
    child.type = "user_image";
    child.rect = {0.10f, 0.05f, 0.20f, 0.15f};
    child.image_file = "assets/logo.png";
    group.elements.push_back(child);

    scene.elements.push_back(group);
    ui.scenes.push_back(scene);

    WindowConfig wcfg;
    wcfg.id = 1;
    wcfg.rect = {0, 0, 1280, 720};
    wcfg.scene_id = 1;

    VisualizationWindow win(wcfg, ui);
    GameStateSnapshot state;

    // Highlight flat index 1 (the child inside the group)
    const RenderBatch batch = win.GenerateBatch(state, 1000, 1);

    // Find child's TexturedQuad: x = (0.25 + 0.10) * 1280 = 448,
    // y = (0.25 + 0.05) * 720 = 216
    bool found_child = false;
    bool found_group_bg = false;
    bool found_highlight_at_child = false;
    for (const auto& cmd : batch.commands) {
        if (cmd.type == RenderCommand::Type::TexturedQuad &&
            cmd.texture_asset == "assets/logo.png") {
            found_child = true;
            EXPECT_NEAR(cmd.pixel_rect[0], 448.0f, 0.5f);
            EXPECT_NEAR(cmd.pixel_rect[1], 216.0f, 0.5f);
            EXPECT_NEAR(cmd.pixel_rect[2], 256.0f, 0.5f);
            EXPECT_NEAR(cmd.pixel_rect[3], 108.0f, 0.5f);
        } else if (cmd.type == RenderCommand::Type::SolidQuad &&
                   std::abs(cmd.pixel_rect[0] - 320.0f) < 0.5f &&
                   std::abs(cmd.pixel_rect[1] - 180.0f) < 0.5f &&
                   std::abs(cmd.pixel_rect[2] - 640.0f) < 0.5f) {
            found_group_bg = true;
        } else if (cmd.type == RenderCommand::Type::SolidQuad &&
                   cmd.color_rgba[0] > 0.9f &&
                   cmd.color_rgba[1] > 0.5f &&
                   cmd.color_rgba[1] < 0.6f &&
                   std::abs(cmd.pixel_rect[0] - 446.0f) < 0.5f) {
            found_highlight_at_child = true;
        }
    }
    EXPECT_TRUE(found_group_bg);
    EXPECT_TRUE(found_child);
    EXPECT_TRUE(found_highlight_at_child);
}

