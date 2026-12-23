#include <algorithm>
#include <string>
#include <gtest/gtest.h>
#include <imgui.h>
#include "live_renderer/windows/element_property_inspector.hpp"

using namespace live_renderer;

class ElementPropertyInspectorTest : public ::testing::Test {
protected:
    void SetUp() override {
        IMGUI_CHECKVERSION();
        ctx_ = ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
        io.DisplaySize = ImVec2(1024.0f, 768.0f);
        unsigned char* pixels = nullptr;
        int width = 0;
        int height = 0;
        io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);
    }

    void TearDown() override {
        if (ctx_) {
            ImGui::DestroyContext(ctx_);
            ctx_ = nullptr;
        }
    }

    ImGuiContext* ctx_ = nullptr;
};

TEST_F(
    ElementPropertyInspectorTest,
    TemplateArgumentsContainAllGlobalAndPlayerPlaceholders) {
    const auto& args = ElementPropertyInspector::GetTemplateArguments();
    EXPECT_GE(args.size(), 41u);

    auto has_placeholder = [&args](const std::string& name) {
        return std::any_of(
            args.begin(), args.end(), [&name](const TemplateArgumentInfo& info) {
                return std::string(info.placeholder) == name;
            });
    };

    for (const auto& info : args) {
        ASSERT_NE(info.placeholder, nullptr);
        ASSERT_NE(info.scope, nullptr);
        ASSERT_NE(info.meaning, nullptr);
        EXPECT_FALSE(std::string(info.placeholder).empty());
        EXPECT_FALSE(std::string(info.scope).empty());
        EXPECT_FALSE(std::string(info.meaning).empty());
    }

    EXPECT_TRUE(has_placeholder("{game_type}"));
    EXPECT_TRUE(has_placeholder("{center}"));
    EXPECT_TRUE(has_placeholder("{competition_name}"));
    EXPECT_TRUE(has_placeholder("{competition_team_1_name}"));
    EXPECT_TRUE(has_placeholder("{competition_team_2_name}"));
    EXPECT_TRUE(has_placeholder("{competition_team_1_short_name}"));
    EXPECT_TRUE(has_placeholder("{competition_team_2_short_name}"));
    EXPECT_TRUE(has_placeholder("{competition_team_1_wins}"));
    EXPECT_TRUE(has_placeholder("{competition_team_1_wins_this_round}"));
    EXPECT_TRUE(has_placeholder("{competition_team_1_losses}"));
    EXPECT_TRUE(has_placeholder("{competition_team_2_wins}"));
    EXPECT_TRUE(has_placeholder("{competition_team_2_wins_this_round}"));
    EXPECT_TRUE(has_placeholder("{competition_team_2_losses}"));
    EXPECT_TRUE(has_placeholder("{next_scheduled_game_team_1_name}"));
    EXPECT_TRUE(has_placeholder("{next_scheduled_game_team_2_name}"));
    EXPECT_TRUE(has_placeholder("{current_competition_short_game_name}"));
    EXPECT_TRUE(
        has_placeholder("{next_scheduled_competition_short_game_name}"));
    EXPECT_TRUE(has_placeholder("{current_competition_long_game_name}"));
    EXPECT_TRUE(
        has_placeholder("{next_scheduled_competition_long_game_name}"));
    EXPECT_TRUE(
        has_placeholder("{current_competition_game_name_no_prefix}"));
    EXPECT_TRUE(
        has_placeholder("{next_scheduled_competition_game_name_no_prefix}"));
    EXPECT_TRUE(has_placeholder("{team_point_diff}"));
    EXPECT_TRUE(has_placeholder("{team_name}"));

    EXPECT_TRUE(has_placeholder("{name}"));
    EXPECT_TRUE(has_placeholder("{player_name}"));
    EXPECT_TRUE(has_placeholder("{score}"));
    EXPECT_TRUE(has_placeholder("{lives}"));
    EXPECT_TRUE(has_placeholder("{ammo}"));
    EXPECT_TRUE(has_placeholder("{shots}"));
    EXPECT_TRUE(has_placeholder("{missiles}"));
    EXPECT_TRUE(has_placeholder("{hitpoints}"));
    EXPECT_TRUE(has_placeholder("{special_points}"));
    EXPECT_TRUE(has_placeholder("{role}"));
    EXPECT_TRUE(has_placeholder("{goals}"));
    EXPECT_TRUE(has_placeholder("{assists}"));
    EXPECT_TRUE(has_placeholder("{clears}"));
    EXPECT_TRUE(has_placeholder("{steals}"));
    EXPECT_TRUE(has_placeholder("{zaps}"));
    EXPECT_TRUE(has_placeholder("{medic_hits}"));
    EXPECT_TRUE(has_placeholder("{shots_fired}"));
    EXPECT_TRUE(has_placeholder("{shots_landed}"));
    EXPECT_TRUE(has_placeholder("{accuracy}"));
    EXPECT_TRUE(has_placeholder("{nukes_activated}"));
    EXPECT_TRUE(has_placeholder("{nukes_detonated}"));
    EXPECT_TRUE(has_placeholder("{missiles_fired}"));
    EXPECT_TRUE(has_placeholder("{missiles_landed}"));
    EXPECT_TRUE(has_placeholder("{player_total_games}"));
    EXPECT_TRUE(has_placeholder("{player_top_center_1}"));
    EXPECT_TRUE(has_placeholder("{player_top_center_2}"));
    EXPECT_TRUE(has_placeholder("{player_top_center_3}"));
    EXPECT_TRUE(has_placeholder("{player_top_sm5_role_1}"));
    EXPECT_TRUE(has_placeholder("{player_top_sm5_role_2}"));
    EXPECT_TRUE(has_placeholder("{player_top_sm5_role_3}"));
    EXPECT_TRUE(has_placeholder("{player_competition_role_avg_hit_diff}"));
    EXPECT_TRUE(has_placeholder("{player_competition_role_highest_score}"));
}

TEST_F(
    ElementPropertyInspectorTest,
    RenderTextElementAndTemplateArgumentsWindowWithoutCrashing) {
    ElementPropertyInspector inspector;
    EXPECT_FALSE(inspector.IsTemplateArgumentsWindowOpen());

    ElementConfig el;
    el.type = "user_text";
    el.text = "{game_type}";
    UIConfig ui_config;

    ImGui::NewFrame();
    if (ImGui::Begin("InspectorHost")) {
        inspector.Render(el, ui_config);
    }
    ImGui::End();
    inspector.RenderTemplateArgumentsWindow();
    ImGui::Render();

    inspector.SetTemplateArgumentsWindowOpen(true);
    EXPECT_TRUE(inspector.IsTemplateArgumentsWindowOpen());

    ImGui::NewFrame();
    if (ImGui::Begin("InspectorHost")) {
        inspector.Render(el, ui_config);
    }
    ImGui::End();
    inspector.RenderTemplateArgumentsWindow();
    ImGui::Render();

    inspector.SetTemplateArgumentsWindowOpen(false);
    EXPECT_FALSE(inspector.IsTemplateArgumentsWindowOpen());
}

TEST_F(
    ElementPropertyInspectorTest,
    InsertTemplateArgumentInsertsAtCursorAndAdvances) {
    ElementPropertyInspector inspector;

    // Null target does not crash
    inspector.InsertTemplateArgument(nullptr, "{center}");

    // First insert on a new element appends at the end
    ElementConfig el;
    el.type = "user_text";
    el.text = "Hello ";
    inspector.InsertTemplateArgument(&el, "{center}");
    EXPECT_EQ(el.text, "Hello {center}");
    EXPECT_EQ(inspector.GetTextCursorPos(), std::string("Hello {center}").size());

    // Inserting at a middle cursor position inserts there and advances cursor
    inspector.SetTextCursorPos(6);
    inspector.InsertTemplateArgument(&el, "{game_type} ");
    EXPECT_EQ(el.text, "Hello {game_type} {center}");
    EXPECT_EQ(inspector.GetTextCursorPos(), 18u);

    // Consecutive insert continues at updated cursor position
    inspector.InsertTemplateArgument(&el, "- ");
    EXPECT_EQ(el.text, "Hello {game_type} - {center}");
    EXPECT_EQ(inspector.GetTextCursorPos(), 20u);

    // Out-of-bounds cursor position clamps to end of text
    inspector.SetTextCursorPos(999);
    inspector.InsertTemplateArgument(&el, "!");
    EXPECT_EQ(el.text, "Hello {game_type} - {center}!");
}

TEST_F(ElementPropertyInspectorTest, RenderFeedElementWithoutCrashing) {
    ElementPropertyInspector inspector;
    ElementConfig el;
    el.type = "feed";
    el.feed_name = "Cam 1";
    el.feed_container_name = "PrimaryFeed";
    UIConfig ui_config;
    std::vector<FeedConfig> feeds = {
        {"Cam 1", "rtsp://127.0.0.1:8554/ch1"},
        {"Cam 2", "rtsp://127.0.0.1:8554/ch2"}
    };

    ImGui::NewFrame();
    if (ImGui::Begin("InspectorHost")) {
        inspector.Render(el, ui_config, {}, feeds);
    }
    ImGui::End();
    ImGui::Render();

    EXPECT_EQ(el.feed_name, "Cam 1");
    EXPECT_EQ(el.feed_container_name, "PrimaryFeed");
}

TEST_F(ElementPropertyInspectorTest, RenderElementBorderControlsWithoutCrashing) {
    ElementPropertyInspector inspector;
    ElementConfig el;
    el.type = "user_text";
    el.text = "Bordered";
    el.border.color = "#00ff88";
    el.border.thickness = 0.01f;
    el.border.hardness = 0.4f;
    el.border.roundness = 0.02f;
    UIConfig ui_config;

    ImGui::NewFrame();
    if (ImGui::Begin("InspectorHost")) {
        inspector.Render(el, ui_config);
    }
    ImGui::End();
    ImGui::Render();

    EXPECT_EQ(el.border.color, "#00ff88");
    EXPECT_FLOAT_EQ(el.border.thickness, 0.01f);
    EXPECT_FLOAT_EQ(el.border.hardness, 0.4f);
    EXPECT_FLOAT_EQ(el.border.roundness, 0.02f);
}

TEST_F(ElementPropertyInspectorTest, RenderTopLevelTeamLogoWithoutCrashing) {
    ElementPropertyInspector inspector;
    ElementConfig el;
    el.type = "team_logo";
    el.team_index = 1;
    el.image_file = "assets/ball.png";
    UIConfig ui_config;

    ImGui::NewFrame();
    if (ImGui::Begin("InspectorHost")) {
        inspector.Render(el, ui_config);
    }
    ImGui::End();
    ImGui::Render();

    EXPECT_EQ(el.team_index, 1);
    EXPECT_EQ(el.image_file, "assets/ball.png");
}

TEST_F(ElementPropertyInspectorTest, RgbaToHexPreservesAlpha) {
    float half_alpha[4] = {1.0f, 0.5f, 0.0f, 0.5f};
    std::string hex = ElementPropertyInspector::RgbaToHex(half_alpha);
    EXPECT_EQ(hex, "#ff800080");

    float parsed[4]{};
    ElementPropertyInspector::ParseHexToRgba(hex, parsed);
    EXPECT_NEAR(parsed[0], 1.0f, 0.01f);
    EXPECT_NEAR(parsed[1], 128.0f / 255.0f, 0.01f);
    EXPECT_NEAR(parsed[2], 0.0f, 0.01f);
    EXPECT_NEAR(parsed[3], 128.0f / 255.0f, 0.01f);

    float full_alpha[4] = {1.0f, 0.0f, 0.0f, 1.0f};
    EXPECT_EQ(ElementPropertyInspector::RgbaToHex(full_alpha), "#ff0000");
}

TEST_F(
    ElementPropertyInspectorTest,
    RenderBoundedNumericElementsWithRenderModeWithoutCrashing) {
    ElementPropertyInspector inspector;
    UIConfig ui_config;

    const char* bounded_types[] = {
        "player_lives",
        "player_ammo",
        "player_missiles",
        "player_hitpoints",
        "player_special_points"
    };

    const char* labels[] = {"center", "right_full", "right_short"};
    for (const char* t : bounded_types) {
        for (const char* lbl : labels) {
            ElementConfig el;
            el.type = t;
            el.render_mode = "circle";
            el.label = lbl;

            ImGui::NewFrame();
            if (ImGui::Begin("InspectorHost")) {
                inspector.Render(el, ui_config);
            }
            ImGui::End();
            ImGui::Render();

            EXPECT_EQ(el.render_mode, "circle");
            EXPECT_EQ(el.label, lbl);
        }
    }
}

TEST_F(ElementPropertyInspectorTest, RenderUserTextBackgroundControlsWithoutCrashing) {
    ElementPropertyInspector inspector;
    ElementConfig el;
    el.type = "user_text";
    el.text = "Hello";
    el.background.enabled = false;
    UIConfig ui_config;

    ImGui::NewFrame();
    if (ImGui::Begin("InspectorHost")) {
        inspector.Render(el, ui_config);
    }
    ImGui::End();
    ImGui::Render();

    EXPECT_FALSE(el.background.enabled);
    el.background.enabled = true;
    el.background.color = "#224466";
    el.background.opacity = 0.75f;
    el.background.corner_radius = 6.0f;

    ImGui::NewFrame();
    if (ImGui::Begin("InspectorHost")) {
        inspector.Render(el, ui_config);
    }
    ImGui::End();
    ImGui::Render();

    EXPECT_TRUE(el.background.enabled);
    EXPECT_EQ(el.background.color, "#224466");
    EXPECT_FLOAT_EQ(el.background.opacity, 0.75f);
    EXPECT_FLOAT_EQ(el.background.corner_radius, 6.0f);
}

TEST_F(ElementPropertyInspectorTest, RenderPlayerNameAndCompetitionBorderControlsWithoutCrashing) {
    ElementPropertyInspector inspector;
    UIConfig ui_config;

    for (const char* t : {"player_name", "competition_name"}) {
        ElementConfig el;
        el.type = t;
        el.border.color = "#ffffff";
        el.border.thickness = 0.01f;
        el.border.tint_team_color = 0.65f;

        ImGui::NewFrame();
        if (ImGui::Begin("InspectorHost")) {
            inspector.Render(el, ui_config);
        }
        ImGui::End();
        ImGui::Render();

        EXPECT_FLOAT_EQ(el.border.thickness, 0.01f);
        EXPECT_FLOAT_EQ(el.border.tint_team_color, 0.65f);
    }

    ElementConfig pname;
    pname.type = "player_name";
    pname.background.enabled = true;
    pname.background.color = "#112233";
    pname.text_tint_team_color = 0.25f;
    ImGui::NewFrame();
    if (ImGui::Begin("InspectorHost")) {
        inspector.Render(pname, ui_config);
    }
    ImGui::End();
    ImGui::Render();
    EXPECT_TRUE(pname.background.enabled);
    EXPECT_EQ(pname.background.color, "#112233");
    ASSERT_TRUE(pname.text_tint_team_color.has_value());
    EXPECT_FLOAT_EQ(*pname.text_tint_team_color, 0.25f);

    ElementConfig utext;
    utext.type = "user_text";
    utext.text = "Hello {name}";
    utext.text_tint_team_color = 0.75f;
    ImGui::NewFrame();
    if (ImGui::Begin("InspectorHost")) {
        inspector.Render(utext, ui_config);
    }
    ImGui::End();
    ImGui::Render();
    ASSERT_TRUE(utext.text_tint_team_color.has_value());
    EXPECT_FLOAT_EQ(*utext.text_tint_team_color, 0.75f);
}

TEST_F(ElementPropertyInspectorTest, RenderSortOrderByRoleWithoutCrashing) {
    ElementPropertyInspector inspector;
    UIConfig ui_config;

    for (const char* t : {"team_scorecard", "game_scorecard", "team_roster"}) {
        ElementConfig el;
        el.type = t;
        el.sort_order = "role";

        ImGui::NewFrame();
        if (ImGui::Begin("InspectorHost")) {
            inspector.Render(el, ui_config);
        }
        ImGui::End();
        ImGui::Render();

        EXPECT_EQ(el.sort_order, "role");
    }
}

TEST_F(ElementPropertyInspectorTest, RenderTeamNameInspectorWithoutCrashing) {
    ElementPropertyInspector inspector;
    UIConfig ui_config;

    ElementConfig el;
    el.type = "team_name";
    el.team_index = 1;
    el.text_tint_team_color = 0.6f;

    ImGui::NewFrame();
    if (ImGui::Begin("InspectorHost")) {
        inspector.Render(el, ui_config);
    }
    ImGui::End();
    ImGui::Render();

    EXPECT_EQ(el.team_index, 1);
    ASSERT_TRUE(el.text_tint_team_color.has_value());
    EXPECT_FLOAT_EQ(*el.text_tint_team_color, 0.6f);
}

TEST_F(
    ElementPropertyInspectorTest,
    RenderDowntimeBarInspectorWithoutCrashing) {
    ElementPropertyInspector inspector;
    UIConfig ui_config;

    ElementConfig el;
    el.type = "player_hud_downtime_bar";
    el.opacity = 0.75f;
    el.aliasing = "bilinear";

    ImGui::NewFrame();
    if (ImGui::Begin("InspectorHost")) {
        inspector.Render(el, ui_config);
    }
    ImGui::End();
    ImGui::Render();

    EXPECT_FLOAT_EQ(el.opacity, 0.75f);
    EXPECT_EQ(el.aliasing, "bilinear");

    el.render_mode = "simple_line";
    ImGui::NewFrame();
    if (ImGui::Begin("InspectorHost")) {
        inspector.Render(el, ui_config);
    }
    ImGui::End();
    ImGui::Render();
    EXPECT_EQ(el.render_mode, "simple_line");
}

TEST_F(
    ElementPropertyInspectorTest,
    RenderPlayerHudInspectorAndSourceHelpers) {
    ElementPropertyInspector inspector;
    UIConfig ui_config;
    TemplateConfig hud_tmpl;
    hud_tmpl.id = 4;
    hud_tmpl.name = "Main HUD";
    hud_tmpl.type = "player_hud";
    ui_config.templates.push_back(hud_tmpl);

    std::vector<FeedConfig> feeds = {
        {"GoPro 1", "rtmp://127.0.0.1:1935/live/gp1", 0, 0},
        {"GoPro 2", "rtmp://127.0.0.1:1935/live/gp2", 0, 1},
    };

    ElementConfig el;
    el.type = "player_hud";
    el.player_hud_template_id = 4;
    EXPECT_EQ(
        ElementPropertyInspector::GetPlayerHudSourceLabel(el, feeds),
        "(None)");

    ElementPropertyInspector::SelectPlayerHudFocusPlayer(el, 0);
    EXPECT_EQ(el.focus_player_index, 0);
    EXPECT_TRUE(el.feed_name.empty());
    EXPECT_EQ(
        ElementPropertyInspector::GetPlayerHudSourceLabel(el, feeds),
        "Focus Player 1");

    ElementPropertyInspector::SelectPlayerHudFeed(el, "GoPro 2");
    EXPECT_EQ(el.focus_player_index, -1);
    EXPECT_EQ(el.feed_name, "GoPro 2");
    EXPECT_EQ(
        ElementPropertyInspector::GetPlayerHudSourceLabel(el, feeds),
        "Feed: GoPro 2");

    ElementPropertyInspector::SelectPlayerHudFeed(el, "Removed Feed");
    EXPECT_EQ(
        ElementPropertyInspector::GetPlayerHudSourceLabel(el, feeds),
        "Feed: Removed Feed (missing)");

    SceneConfig scene;
    scene.id = 1;
    scene.name = "Main";
    ElementConfig feed_el;
    feed_el.type = "feed";
    feed_el.name = "MainCam";
    feed_el.feed_name = "GoPro 1";
    ElementConfig grouped_feed;
    grouped_feed.type = "feed";
    grouped_feed.name = "SideCam";
    ElementConfig group_el;
    group_el.type = "group";
    group_el.elements.push_back(grouped_feed);
    ElementConfig unnamed_feed;
    unnamed_feed.type = "feed";
    scene.elements = {feed_el, group_el, unnamed_feed};
    ui_config.scenes.push_back(scene);

    ElementPropertyInspector::SelectPlayerHudFeedElement(el, "MainCam");
    EXPECT_EQ(el.focus_player_index, -1);
    EXPECT_TRUE(el.feed_name.empty());
    EXPECT_EQ(el.feed_element_name, "MainCam");
    EXPECT_EQ(
        ElementPropertyInspector::GetPlayerHudSourceLabel(el, feeds, &scene),
        "Feed Element: MainCam");

    ElementPropertyInspector::SelectPlayerHudFeedElement(el, "SideCam");
    EXPECT_EQ(
        ElementPropertyInspector::GetPlayerHudSourceLabel(el, feeds, &scene),
        "Feed Element: SideCam");

    ElementPropertyInspector::SelectPlayerHudFeedElement(el, "MissingCam");
    EXPECT_EQ(
        ElementPropertyInspector::GetPlayerHudSourceLabel(el, feeds, &scene),
        "Feed Element: MissingCam (missing)");

    // Switching back to focus player or direct feed clears feed_element_name
    ElementPropertyInspector::SelectPlayerHudFocusPlayer(el, 0);
    EXPECT_TRUE(el.feed_element_name.empty());
    ElementPropertyInspector::SelectPlayerHudFeedElement(el, "MainCam");
    ElementPropertyInspector::SelectPlayerHudFeed(el, "GoPro 2");
    EXPECT_TRUE(el.feed_element_name.empty());

    ElementPropertyInspector::ClearPlayerHudSource(el);
    EXPECT_EQ(el.focus_player_index, -1);
    EXPECT_TRUE(el.feed_name.empty());
    EXPECT_TRUE(el.feed_element_name.empty());
    EXPECT_EQ(
        ElementPropertyInspector::GetPlayerHudSourceLabel(el, feeds),
        "(None)");

    ElementPropertyInspector::SelectPlayerHudFeedElement(el, "MainCam");
    ImGui::NewFrame();
    if (ImGui::Begin("InspectorHost")) {
        inspector.Render(el, ui_config, {}, feeds, -1, 1, 1);
    }
    ImGui::End();
    ImGui::Render();

    EXPECT_EQ(el.player_hud_template_id, 4);
    EXPECT_EQ(el.focus_player_index, -1);
    EXPECT_EQ(el.feed_element_name, "MainCam");
}

TEST_F(ElementPropertyInspectorTest, ApplyChangedElementFieldsPropagatesOnlyModifiedFields) {
    ElementConfig el0;
    el0.type = "user_text";
    el0.rect = {0.10f, 0.20f, 0.30f, 0.10f};
    el0.font_size = 24.0f;
    el0.color = "#ff0000";
    el0.padding.left = 0.01f;
    el0.border.thickness = 0.002f;

    ElementConfig el1;
    el1.type = "game_timer";
    el1.rect = {0.50f, 0.40f, 0.20f, 0.15f};
    el1.font_size = 18.0f;
    el1.color = "#00ff00";
    el1.padding.left = 0.02f;
    el1.border.thickness = 0.005f;

    const ElementConfig before = el0;
    el0.rect[1] = 0.25f;
    el0.font_size = 32.0f;
    el0.border.thickness = 0.010f;
    el0.feed_element_name = "MainCam";

    std::vector<ElementConfig*> targets = {&el0, &el1};
    ElementPropertyInspector::ApplyChangedElementFields(before, el0, targets);

    // Modified fields are assigned to all selected items
    EXPECT_FLOAT_EQ(el1.rect[1], 0.25f);
    EXPECT_FLOAT_EQ(el1.font_size, 32.0f);
    EXPECT_FLOAT_EQ(el1.border.thickness, 0.010f);
    EXPECT_EQ(el1.feed_element_name, "MainCam");

    // Unmodified fields on el1 are preserved
    EXPECT_FLOAT_EQ(el1.rect[0], 0.50f);
    EXPECT_FLOAT_EQ(el1.rect[2], 0.20f);
    EXPECT_FLOAT_EQ(el1.rect[3], 0.15f);
    EXPECT_EQ(el1.color, "#00ff00");
    EXPECT_FLOAT_EQ(el1.padding.left, 0.02f);
}

TEST_F(ElementPropertyInspectorTest, ApplyGroupOffsetShiftsAllSelectedElements) {
    ElementConfig el0;
    el0.rect = {0.10f, 0.20f, 0.15f, 0.10f};
    ElementConfig el1;
    el1.rect = {0.50f, 0.40f, 0.20f, 0.10f};

    std::vector<ElementConfig*> targets = {&el0, &el1};
    ElementPropertyInspector::ApplyGroupOffset(targets, 0.05f, -0.10f);

    EXPECT_NEAR(el0.rect[0], 0.15f, 1e-5f);
    EXPECT_NEAR(el0.rect[1], 0.10f, 1e-5f);
    EXPECT_NEAR(el1.rect[0], 0.55f, 1e-5f);
    EXPECT_NEAR(el1.rect[1], 0.30f, 1e-5f);
}

TEST_F(ElementPropertyInspectorTest, DistributeAlongXSpacesNonOverlappingElementsEvenly) {
    // Unsorted input order:
    // Leftmost:  x=0.10, w=0.10 -> [0.10, 0.20]
    // Middle:    x=0.22, w=0.20 -> [0.22, 0.42]
    // Rightmost: x=0.70, w=0.10 -> [0.70, 0.80]
    // Total span: 0.80 - 0.10 = 0.70, total width = 0.40, gap = 0.30 / 2 = 0.15
    // Expected: x=0.10, x=0.35, x=0.70
    ElementConfig el_mid;
    el_mid.rect = {0.22f, 0.30f, 0.20f, 0.10f};
    ElementConfig el_right;
    el_right.rect = {0.70f, 0.10f, 0.10f, 0.10f};
    ElementConfig el_left;
    el_left.rect = {0.10f, 0.50f, 0.10f, 0.10f};

    std::vector<ElementConfig*> targets = {&el_mid, &el_right, &el_left};
    EXPECT_TRUE(ElementPropertyInspector::CanDistributeAlongX(targets));
    EXPECT_TRUE(ElementPropertyInspector::DistributeAlongX(targets));

    EXPECT_NEAR(el_left.rect[0], 0.10f, 1e-5f);
    EXPECT_NEAR(el_mid.rect[0], 0.35f, 1e-5f);
    EXPECT_NEAR(el_right.rect[0], 0.70f, 1e-5f);
    // Y coordinates remain untouched
    EXPECT_NEAR(el_left.rect[1], 0.50f, 1e-5f);
    EXPECT_NEAR(el_mid.rect[1], 0.30f, 1e-5f);
    EXPECT_NEAR(el_right.rect[1], 0.10f, 1e-5f);
}

TEST_F(ElementPropertyInspectorTest, DistributeAlongXRejectsHorizontalOverlap) {
    ElementConfig el0;
    el0.rect = {0.10f, 0.10f, 0.20f, 0.10f};  // [0.10, 0.30]
    ElementConfig el1;
    el1.rect = {0.25f, 0.40f, 0.20f, 0.10f};  // [0.25, 0.45] overlaps el0
    ElementConfig el2;
    el2.rect = {0.70f, 0.70f, 0.10f, 0.10f};

    std::vector<ElementConfig*> targets = {&el0, &el1, &el2};
    EXPECT_FALSE(ElementPropertyInspector::CanDistributeAlongX(targets));
    EXPECT_FALSE(ElementPropertyInspector::DistributeAlongX(targets));
    EXPECT_NEAR(el1.rect[0], 0.25f, 1e-5f);
}

TEST_F(ElementPropertyInspectorTest, DistributeAlongYSpacesNonOverlappingElementsEvenly) {
    // Top:    y=0.10, h=0.10 -> [0.10, 0.20]
    // Middle: y=0.25, h=0.10 -> [0.25, 0.35]
    // Bottom: y=0.70, h=0.20 -> [0.70, 0.90]
    // Total span: 0.80, total height = 0.40, gap = 0.40 / 2 = 0.20
    // Expected: y=0.10, y=0.40, y=0.70
    ElementConfig el_top;
    el_top.rect = {0.10f, 0.10f, 0.10f, 0.10f};
    ElementConfig el_mid;
    el_mid.rect = {0.30f, 0.25f, 0.10f, 0.10f};
    ElementConfig el_bot;
    el_bot.rect = {0.50f, 0.70f, 0.10f, 0.20f};

    std::vector<ElementConfig*> targets = {&el_top, &el_mid, &el_bot};
    EXPECT_TRUE(ElementPropertyInspector::CanDistributeAlongY(targets));
    EXPECT_TRUE(ElementPropertyInspector::DistributeAlongY(targets));

    EXPECT_NEAR(el_top.rect[1], 0.10f, 1e-5f);
    EXPECT_NEAR(el_mid.rect[1], 0.40f, 1e-5f);
    EXPECT_NEAR(el_bot.rect[1], 0.70f, 1e-5f);
}

TEST_F(ElementPropertyInspectorTest, DistributeAlongYRejectsVerticalOverlap) {
    ElementConfig el0;
    el0.rect = {0.10f, 0.10f, 0.10f, 0.25f};  // [0.10, 0.35]
    ElementConfig el1;
    el1.rect = {0.40f, 0.30f, 0.10f, 0.15f};  // [0.30, 0.45] overlaps el0
    ElementConfig el2;
    el2.rect = {0.70f, 0.70f, 0.10f, 0.10f};

    std::vector<ElementConfig*> targets = {&el0, &el1, &el2};
    EXPECT_FALSE(ElementPropertyInspector::CanDistributeAlongY(targets));
    EXPECT_FALSE(ElementPropertyInspector::DistributeAlongY(targets));
    EXPECT_NEAR(el1.rect[1], 0.30f, 1e-5f);
}

TEST_F(ElementPropertyInspectorTest, RenderMultiWithGroupTranslationWithoutCrashing) {
    ElementPropertyInspector inspector;
    UIConfig ui_config;
    ElementConfig el0;
    el0.type = "user_text";
    el0.rect = {0.10f, 0.10f, 0.15f, 0.10f};
    ElementConfig el1;
    el1.type = "user_text";
    el1.rect = {0.40f, 0.30f, 0.15f, 0.10f};

    std::vector<ElementConfig*> selected = {&el0, &el1};
    ImGui::NewFrame();
    if (ImGui::Begin("InspectorHost")) {
        inspector.RenderMulti(selected, &el0, ui_config);
    }
    ImGui::End();
    ImGui::Render();
}

TEST_F(ElementPropertyInspectorTest, RenderGroupElementInspectorWithoutCrashing) {
    ElementPropertyInspector inspector;
    UIConfig ui_config;
    ElementConfig group;
    group.type = "group";
    group.rect = {0.10f, 0.20f, 0.50f, 0.40f};
    group.background.enabled = true;
    group.background.color = "#223344";
    group.border.thickness = 0.005f;
    group.padding = {0.01f, 0.01f, 0.01f, 0.01f};
    group.margin = {0.01f, 0.01f, 0.01f, 0.01f};

    ImGui::NewFrame();
    if (ImGui::Begin("InspectorHost")) {
        inspector.Render(group, ui_config);
    }
    ImGui::End();
    ImGui::Render();
}
