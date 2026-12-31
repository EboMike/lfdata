#include <gtest/gtest.h>
#include "live_renderer/config/config_serializer.hpp"
#include <filesystem>
#include <fstream>

using namespace live_renderer;

TEST(ConfigSerializerTest, RoundTripGlobalConfig) {
    GlobalConfig cfg;
    cfg.host = "192.168.1.50";
    cfg.port = 8888;
    cfg.ui_config_file = "custom_layout.yaml";
    cfg.default_profile_picture_url = "https://custom.example.com/avatar.png";
    cfg.latency_ms = 245;
    cfg.stream_realtime_delay = true;
    cfg.stream_latency_ms = 2000;
    cfg.replay_enabled = true;
    cfg.replay_buffer_seconds = 450;

    std::string path = "test_global_config.yaml";
    EXPECT_TRUE(ConfigSerializer::SaveGlobalConfig(path, cfg));

    GlobalConfig loaded;
    EXPECT_TRUE(ConfigSerializer::LoadGlobalConfig(path, loaded));
    EXPECT_EQ(loaded.host, "192.168.1.50");
    EXPECT_EQ(loaded.port, 8888);
    EXPECT_EQ(loaded.ui_config_file, "custom_layout.yaml");
    EXPECT_EQ(loaded.default_profile_picture_url, "https://custom.example.com/avatar.png");
    EXPECT_EQ(loaded.latency_ms, 245);
    EXPECT_TRUE(loaded.stream_realtime_delay);
    EXPECT_EQ(loaded.stream_latency_ms, 2000);
    EXPECT_TRUE(loaded.replay_enabled);
    EXPECT_EQ(loaded.replay_buffer_seconds, 450);

    std::filesystem::remove(path);
}

TEST(ConfigSerializerTest, RoundTripUIConfig) {
    UIConfig ui;
    ui.default_font = "Verdana";
    TemplateConfig tmpl;
    tmpl.id = 1;
    tmpl.name = "RowTmpl";
    tmpl.type = "scorecard_row";
    tmpl.aspect_ratio = {16.0f, 1.0f};

    ElementConfig el;
    el.type = "player_name";
    el.font = "arial";
    el.rect = {0.0f, 0.0f, 0.5f, 1.0f};
    el.font_size = 22.0f;
    el.alignment = "left";
    el.vertical_alignment = "bottom";
    tmpl.elements.push_back(el);
    ui.templates.push_back(tmpl);

    SceneConfig scene;
    scene.id = 1;
    scene.name = "Arena 1 Scene";

    WindowConfig win;
    win.id = 1;
    win.title = "Arena 1";
    win.rect = {50, 50, 1920, 1080};
    win.monitor_id = 1;
    win.scene_id = scene.id;

    ElementConfig timer;
    timer.type = "game_timer";
    timer.rect = {0.4f, 0.0f, 0.2f, 0.1f};
    timer.font_size = 36.0f;
    scene.elements.push_back(timer);

    ElementConfig scorecard;
    scorecard.type = "team_scorecard";
    scorecard.sort_order = "role";
    scorecard.player_change_animation = "linear";
    scorecard.player_animation_duration = 0.4f;
    scorecard.team_change_animation = "ease-in-and-ease-out";
    scorecard.team_animation_duration = 0.8f;
    scorecard.vertical_spacing = 6.0f;
    scorecard.background.enabled = true;
    scorecard.background.color = "#112233";
    scorecard.background.image_file = "assets/bg.png";
    scorecard.background.movie_file = "assets/bg.mp4";
    scorecard.background.fit = "crop";
    scorecard.background.zoom = 1.75f;
    scorecard.background.zoom_anchor_x = 0.25f;
    scorecard.background.zoom_anchor_y = 0.8f;
    scorecard.background.aliasing = "nearest";
    scorecard.background.playback_speed = 0.5f;
    scorecard.background.tint_team_color = 0.8f;
    scorecard.background.opacity = 0.9f;
    scorecard.background.corner_radius = 8.0f;
    scorecard.team_background.enabled = true;
    scorecard.team_background.color = "#445566";
    scorecard.team_background.image_file = "assets/team_bg.png";
    scorecard.team_background.fit = "scale";
    scorecard.team_background.aliasing = "bilinear";
    scorecard.team_background.tint_team_color = 0.5f;
    scorecard.team_background.opacity = 0.85f;
    scorecard.team_background.corner_radius = 4.0f;
    scene.elements.push_back(scorecard);

    ElementConfig msgs;
    msgs.type = "important_game_messages";
    msgs.lines = 5;
    msgs.display_time = 6.0f;
    msgs.fadeout_time = 1.5f;
    scene.elements.push_back(msgs);

    ElementConfig img;
    img.type = "user_image";
    img.image_file = "assets/logo.png";
    img.fit = "crop";
    img.zoom = 2.5f;
    img.zoom_anchor_x = 0.35f;
    img.zoom_anchor_y = 0.65f;
    img.aliasing = "nearest";
    img.tint_team_color = 0.75f;
    scene.elements.push_back(img);

    ElementConfig movie;
    movie.type = "movie";
    movie.movie_file = "assets/clip.mp4";
    movie.fit = "scale";
    movie.playback_speed = 1.5f;
    scene.elements.push_back(movie);

    ui.scenes.push_back(scene);
    ui.windows.push_back(win);

    std::string path = "test_ui_config.yaml";
    EXPECT_TRUE(ConfigSerializer::SaveUIConfig(path, ui));

    UIConfig loaded;
    EXPECT_TRUE(ConfigSerializer::LoadUIConfig(path, loaded));
    EXPECT_EQ(loaded.default_font, "Verdana");
    ASSERT_EQ(loaded.templates.size(), 1);
    EXPECT_EQ(loaded.templates[0].name, "RowTmpl");
    EXPECT_FLOAT_EQ(loaded.templates[0].aspect_ratio[0], 16.0f);
    EXPECT_FLOAT_EQ(loaded.templates[0].aspect_ratio[1], 1.0f);
    ASSERT_EQ(loaded.templates[0].elements.size(), 1);
    EXPECT_EQ(loaded.templates[0].elements[0].type, "player_name");
    EXPECT_EQ(loaded.templates[0].elements[0].font, "arial");
    EXPECT_EQ(loaded.templates[0].elements[0].vertical_alignment, "bottom");

    ASSERT_EQ(loaded.windows.size(), 1);
    EXPECT_EQ(loaded.windows[0].title, "Arena 1");
    EXPECT_EQ(loaded.windows[0].rect[2], 1920);
    EXPECT_EQ(loaded.windows[0].scene_id, 1);
    ASSERT_EQ(loaded.scenes.size(), 1);
    EXPECT_EQ(loaded.scenes[0].name, "Arena 1 Scene");
    ASSERT_EQ(loaded.scenes[0].elements.size(), 5);
    EXPECT_EQ(loaded.scenes[0].elements[0].type, "game_timer");
    EXPECT_EQ(loaded.scenes[0].elements[1].type, "team_scorecard");
    EXPECT_EQ(loaded.scenes[0].elements[1].sort_order, "role");
    EXPECT_EQ(
        loaded.scenes[0].elements[1].player_change_animation,
        "linear");
    EXPECT_FLOAT_EQ(
        loaded.scenes[0].elements[1].player_animation_duration, 0.4f);
    EXPECT_EQ(
        loaded.scenes[0].elements[1].team_change_animation,
        "ease-in-and-ease-out");
    EXPECT_FLOAT_EQ(
        loaded.scenes[0].elements[1].team_animation_duration, 0.8f);
    EXPECT_FLOAT_EQ(
        loaded.scenes[0].elements[1].vertical_spacing, 6.0f);
    EXPECT_TRUE(loaded.scenes[0].elements[1].background.enabled);
    EXPECT_EQ(loaded.scenes[0].elements[1].background.color, "#112233");
    EXPECT_EQ(
        loaded.scenes[0].elements[1].background.image_file, "assets/bg.png");
    EXPECT_EQ(
        loaded.scenes[0].elements[1].background.movie_file, "assets/bg.mp4");
    EXPECT_EQ(loaded.scenes[0].elements[1].background.fit, "crop");
    EXPECT_FLOAT_EQ(loaded.scenes[0].elements[1].background.zoom, 1.75f);
    EXPECT_FLOAT_EQ(
        loaded.scenes[0].elements[1].background.zoom_anchor_x, 0.25f);
    EXPECT_FLOAT_EQ(
        loaded.scenes[0].elements[1].background.zoom_anchor_y, 0.8f);
    EXPECT_EQ(loaded.scenes[0].elements[1].background.aliasing, "nearest");
    EXPECT_FLOAT_EQ(
        loaded.scenes[0].elements[1].background.playback_speed, 0.5f);
    EXPECT_FLOAT_EQ(
        loaded.scenes[0].elements[1].background.tint_team_color, 0.8f);
    EXPECT_FLOAT_EQ(
        loaded.scenes[0].elements[1].background.opacity, 0.9f);
    EXPECT_FLOAT_EQ(
        loaded.scenes[0].elements[1].background.corner_radius, 8.0f);
    EXPECT_TRUE(loaded.scenes[0].elements[1].team_background.enabled);
    EXPECT_EQ(loaded.scenes[0].elements[1].team_background.color, "#445566");
    EXPECT_EQ(
        loaded.scenes[0].elements[1].team_background.image_file,
        "assets/team_bg.png");
    EXPECT_EQ(loaded.scenes[0].elements[1].team_background.fit, "scale");
    EXPECT_EQ(
        loaded.scenes[0].elements[1].team_background.aliasing, "bilinear");
    EXPECT_FLOAT_EQ(
        loaded.scenes[0].elements[1].team_background.tint_team_color, 0.5f);
    EXPECT_FLOAT_EQ(
        loaded.scenes[0].elements[1].team_background.opacity, 0.85f);
    EXPECT_FLOAT_EQ(
        loaded.scenes[0].elements[1].team_background.corner_radius, 4.0f);
    EXPECT_EQ(loaded.scenes[0].elements[2].type, "important_game_messages");
    EXPECT_EQ(loaded.scenes[0].elements[2].lines, 5);
    EXPECT_FLOAT_EQ(loaded.scenes[0].elements[2].display_time, 6.0f);
    EXPECT_FLOAT_EQ(loaded.scenes[0].elements[2].fadeout_time, 1.5f);

    EXPECT_EQ(loaded.scenes[0].elements[3].type, "user_image");
    EXPECT_EQ(loaded.scenes[0].elements[3].image_file, "assets/logo.png");
    EXPECT_EQ(loaded.scenes[0].elements[3].fit, "crop");
    EXPECT_FLOAT_EQ(loaded.scenes[0].elements[3].zoom, 2.5f);
    EXPECT_FLOAT_EQ(loaded.scenes[0].elements[3].zoom_anchor_x, 0.35f);
    EXPECT_FLOAT_EQ(loaded.scenes[0].elements[3].zoom_anchor_y, 0.65f);
    EXPECT_EQ(loaded.scenes[0].elements[3].aliasing, "nearest");
    EXPECT_FLOAT_EQ(loaded.scenes[0].elements[3].tint_team_color, 0.75f);

    EXPECT_EQ(loaded.scenes[0].elements[4].type, "movie");
    EXPECT_EQ(loaded.scenes[0].elements[4].movie_file, "assets/clip.mp4");
    EXPECT_EQ(loaded.scenes[0].elements[4].fit, "scale");
    EXPECT_FLOAT_EQ(loaded.scenes[0].elements[4].playback_speed, 1.5f);

    std::filesystem::remove(path);
}

TEST(ConfigSerializerTest, RoundTripPaddingAndMargin) {
    UIConfig ui;
    SceneConfig scene;
    scene.id = 1;
    scene.name = "Test Insets";
    WindowConfig win;
    win.id = 1;
    win.title = "Test Insets";
    win.rect = {0, 0, 1280, 720};
    win.scene_id = 1;

    ElementConfig el;
    el.type = "user_text";
    el.text = "Hello World";
    el.rect = {0.1f, 0.2f, 0.3f, 0.4f};
    el.padding = {0.01f, 0.02f, 0.03f, 0.04f};
    el.margin = {0.05f, 0.06f, 0.07f, 0.08f};
    scene.elements.push_back(el);
    ui.scenes.push_back(scene);
    ui.windows.push_back(win);

    std::string path = "test_insets_config.yaml";
    EXPECT_TRUE(ConfigSerializer::SaveUIConfig(path, ui));

    UIConfig loaded;
    EXPECT_TRUE(ConfigSerializer::LoadUIConfig(path, loaded));
    ASSERT_EQ(loaded.windows.size(), 1);
    ASSERT_EQ(loaded.scenes.size(), 1);
    ASSERT_EQ(loaded.scenes[0].elements.size(), 1);
    const auto& loaded_el = loaded.scenes[0].elements[0];
    EXPECT_FLOAT_EQ(loaded_el.padding.left, 0.01f);
    EXPECT_FLOAT_EQ(loaded_el.padding.right, 0.02f);
    EXPECT_FLOAT_EQ(loaded_el.padding.up, 0.03f);
    EXPECT_FLOAT_EQ(loaded_el.padding.down, 0.04f);
    EXPECT_FLOAT_EQ(loaded_el.margin.left, 0.05f);
    EXPECT_FLOAT_EQ(loaded_el.margin.right, 0.06f);
    EXPECT_FLOAT_EQ(loaded_el.margin.up, 0.07f);
    EXPECT_FLOAT_EQ(loaded_el.margin.down, 0.08f);

    std::filesystem::remove(path);
}

TEST(ConfigSerializerTest, RoundTripPlayerProfileEffectsAndEliminationImage) {
    UIConfig ui;

    TemplateConfig prof_tmpl;
    prof_tmpl.id = 42;
    prof_tmpl.name = "ProfileTemplate";
    prof_tmpl.type = "player_profile";
    prof_tmpl.shake_on_down.duration = 1.2f;
    prof_tmpl.shake_on_down.strength = 15.0f;
    prof_tmpl.dim_while_down = 0.45f;

    ElementConfig elim;
    elim.type = "elimination_image";
    elim.image_file = "assets/custom_x.png";
    elim.shake_on_down.duration = 0.8f;
    elim.shake_on_down.strength = 10.0f;
    elim.dim_while_down = 0.3f;
    prof_tmpl.elements.push_back(elim);

    ui.templates.push_back(prof_tmpl);

    std::string path = "test_profile_effects_config.yaml";
    EXPECT_TRUE(ConfigSerializer::SaveUIConfig(path, ui));

    UIConfig loaded;
    EXPECT_TRUE(ConfigSerializer::LoadUIConfig(path, loaded));
    ASSERT_EQ(loaded.templates.size(), 1);
    const auto& t = loaded.templates[0];
    EXPECT_EQ(t.type, "player_profile");
    EXPECT_FLOAT_EQ(t.shake_on_down.duration, 1.2f);
    EXPECT_FLOAT_EQ(t.shake_on_down.strength, 15.0f);
    EXPECT_FLOAT_EQ(t.dim_while_down, 0.45f);

    ASSERT_EQ(t.elements.size(), 1);
    const auto& el = t.elements[0];
    EXPECT_EQ(el.type, "elimination_image");
    EXPECT_EQ(el.image_file, "assets/custom_x.png");
    EXPECT_FLOAT_EQ(el.shake_on_down.duration, 0.8f);
    EXPECT_FLOAT_EQ(el.shake_on_down.strength, 10.0f);
    EXPECT_FLOAT_EQ(el.dim_while_down, 0.3f);

    std::filesystem::remove(path);
}

TEST(ConfigSerializerTest, RoundTripWindowAspectRatio) {
    UIConfig ui;
    WindowConfig win1;
    win1.id = 1;
    win1.title = "Locked 16:9";
    win1.rect = {0, 0, 1280, 720};
    win1.aspect_ratio = {16.0f, 9.0f};

    WindowConfig win2;
    win2.id = 2;
    win2.title = "Unconstrained";
    win2.rect = {100, 100, 800, 600};

    ui.windows = {win1, win2};

    std::string path = "test_window_aspect_ratio_config.yaml";
    EXPECT_TRUE(ConfigSerializer::SaveUIConfig(path, ui));

    UIConfig loaded;
    EXPECT_TRUE(ConfigSerializer::LoadUIConfig(path, loaded));
    ASSERT_EQ(loaded.windows.size(), 2u);
    EXPECT_TRUE(loaded.windows[0].HasAspectRatio());
    EXPECT_FLOAT_EQ(loaded.windows[0].aspect_ratio[0], 16.0f);
    EXPECT_FLOAT_EQ(loaded.windows[0].aspect_ratio[1], 9.0f);

    EXPECT_FALSE(loaded.windows[1].HasAspectRatio());
    EXPECT_FLOAT_EQ(loaded.windows[1].aspect_ratio[0], 0.0f);
    EXPECT_FLOAT_EQ(loaded.windows[1].aspect_ratio[1], 0.0f);

    std::filesystem::remove(path);
}

TEST(ConfigSerializerTest, ParsesWindowAspectRatioFormats) {
    std::string path = "test_window_aspect_formats.yaml";
    {
        std::ofstream fout(path);
        fout << "windows:\n"
             << "  - id: 1\n"
             << "    title: Ratio String\n"
             << "    rect: [0, 0, 1280, 720]\n"
             << "    aspect_ratio: \"4:3\"\n"
             << "  - id: 2\n"
             << "    title: Scalar Ratio\n"
             << "    rect: [0, 0, 1000, 500]\n"
             << "    aspect_ratio: 2.0\n";
    }

    UIConfig loaded;
    EXPECT_TRUE(ConfigSerializer::LoadUIConfig(path, loaded));
    ASSERT_EQ(loaded.windows.size(), 2u);
    EXPECT_TRUE(loaded.windows[0].HasAspectRatio());
    EXPECT_FLOAT_EQ(loaded.windows[0].aspect_ratio[0], 4.0f);
    EXPECT_FLOAT_EQ(loaded.windows[0].aspect_ratio[1], 3.0f);

    EXPECT_TRUE(loaded.windows[1].HasAspectRatio());
    EXPECT_FLOAT_EQ(loaded.windows[1].aspect_ratio[0], 2.0f);
    EXPECT_FLOAT_EQ(loaded.windows[1].aspect_ratio[1], 1.0f);

    std::filesystem::remove(path);
}

TEST(ConfigSerializerTest, ReportsMissingAndMalformedConfigsToConsoleAndOutError) {
    // 1. Missing global config
    GlobalConfig gcfg;
    std::string err;
    testing::internal::CaptureStderr();
    EXPECT_FALSE(ConfigSerializer::LoadGlobalConfig(
        "non_existent_global_999.yaml", gcfg, &err));
    std::string stderr_out = testing::internal::GetCapturedStderr();
    EXPECT_FALSE(err.empty());
    EXPECT_NE(stderr_out.find("Error:"), std::string::npos);

    // 2. Malformed YAML syntax in UI config
    const std::string bad_yaml_path = "test_bad_syntax_ui.yaml";
    {
        std::ofstream fout(bad_yaml_path);
        fout << "windows:\n  - id: [unclosed\n";
    }
    UIConfig ucfg;
    err.clear();
    testing::internal::CaptureStderr();
    EXPECT_FALSE(ConfigSerializer::LoadUIConfig(bad_yaml_path, ucfg, &err));
    stderr_out = testing::internal::GetCapturedStderr();
    EXPECT_NE(err.find("Failed to parse UI config"), std::string::npos);
    EXPECT_NE(stderr_out.find("Failed to parse UI config"), std::string::npos);
    std::filesystem::remove(bad_yaml_path);

    // 3. Type conversion error in global config
    const std::string bad_type_path = "test_bad_type_global.yaml";
    {
        std::ofstream fout(bad_type_path);
        fout << "server:\n  port: not_an_integer\n";
    }
    err.clear();
    testing::internal::CaptureStderr();
    EXPECT_FALSE(ConfigSerializer::LoadGlobalConfig(bad_type_path, gcfg, &err));
    stderr_out = testing::internal::GetCapturedStderr();
    EXPECT_NE(err.find("Failed to parse global config"), std::string::npos);
    EXPECT_NE(stderr_out.find("Failed to parse global config"), std::string::npos);
    std::filesystem::remove(bad_type_path);

    // 4. Malformed preferences YAML reports parse error
    const std::string bad_pref_path = "test_bad_prefs.yaml";
    {
        std::ofstream fout(bad_pref_path);
        fout << "windows:\n  - x: not_an_int\n";
    }
    LocalPreferences prefs;
    err.clear();
    testing::internal::CaptureStderr();
    EXPECT_FALSE(ConfigSerializer::LoadPreferences(bad_pref_path, prefs, &err));
    stderr_out = testing::internal::GetCapturedStderr();
    EXPECT_NE(err.find("Failed to parse preferences"), std::string::npos);
    EXPECT_NE(stderr_out.find("Failed to parse preferences"), std::string::npos);
    std::filesystem::remove(bad_pref_path);
}

TEST(ConfigSerializerTest, RoundTripSelectedCompetitionSlugInPreferences) {
    const std::string pref_path = "test_prefs_comp_slug.yaml";
    LocalPreferences prefs;
    prefs.selected_competition_slug = "syracuse_trios_2026";
    prefs.audio_output_device = "Headphones (USB Audio)";
    prefs.selected_sound_mix_name = "Booth Focus";
    ASSERT_TRUE(ConfigSerializer::SavePreferences(pref_path, prefs));

    LocalPreferences loaded;
    std::string err;
    ASSERT_TRUE(ConfigSerializer::LoadPreferences(pref_path, loaded, &err));
    EXPECT_EQ(loaded.selected_competition_slug, "syracuse_trios_2026");
    EXPECT_EQ(loaded.audio_output_device, "Headphones (USB Audio)");
    EXPECT_EQ(loaded.selected_sound_mix_name, "Booth Focus");

    prefs.selected_competition_slug.clear();
    prefs.audio_output_device.clear();
    prefs.selected_sound_mix_name.clear();
    ASSERT_TRUE(ConfigSerializer::SavePreferences(pref_path, prefs));
    ASSERT_TRUE(ConfigSerializer::LoadPreferences(pref_path, loaded, &err));
    EXPECT_TRUE(loaded.selected_competition_slug.empty());
    EXPECT_TRUE(loaded.audio_output_device.empty());
    EXPECT_TRUE(loaded.selected_sound_mix_name.empty());

    std::filesystem::remove(pref_path);
}

TEST(ConfigSerializerTest, RoundTripFeedElement) {
    const std::string ui_path = "test_feed_ui.yaml";
    UIConfig ui;
    SceneConfig scene;
    scene.id = 1;
    scene.name = "Feed Scene";
    WindowConfig win;
    win.id = 1;
    win.title = "Feed Window";
    win.rect = {0, 0, 1280, 720};
    win.scene_id = 1;

    ElementConfig feed_el;
    feed_el.type = "feed";
    feed_el.feed_name = "Arena Cam 1";
    feed_el.feed_container_name = "MainStream";
    feed_el.fit = "crop";
    feed_el.opacity = 0.8f;
    scene.elements.push_back(feed_el);
    ui.scenes.push_back(scene);
    ui.windows.push_back(win);

    ASSERT_TRUE(ConfigSerializer::SaveUIConfig(ui_path, ui));

    UIConfig loaded;
    std::string err;
    ASSERT_TRUE(ConfigSerializer::LoadUIConfig(ui_path, loaded, &err));
    ASSERT_EQ(loaded.windows.size(), 1u);
    ASSERT_EQ(loaded.scenes.size(), 1u);
    ASSERT_EQ(loaded.scenes[0].elements.size(), 1u);
    const auto& loaded_el = loaded.scenes[0].elements[0];
    EXPECT_EQ(loaded_el.type, "feed");
    EXPECT_EQ(loaded_el.feed_name, "Arena Cam 1");
    EXPECT_EQ(loaded_el.feed_container_name, "MainStream");
    EXPECT_EQ(loaded_el.fit, "crop");
    EXPECT_FLOAT_EQ(loaded_el.opacity, 0.8f);

    std::filesystem::remove(ui_path);
}

TEST(ConfigSerializerTest, RoundTripElementBorderConfig) {
    const std::string ui_path = "test_border_ui.yaml";
    UIConfig ui;
    SceneConfig scene;
    scene.id = 1;
    scene.name = "Border Scene";
    WindowConfig win;
    win.id = 1;
    win.title = "Border Window";
    win.rect = {0, 0, 1280, 720};
    win.scene_id = 1;

    ElementConfig el;
    el.type = "user_text";
    el.text = "Hello";
    el.border.color = "#ff8800";
    el.border.thickness = 0.015f;
    el.border.hardness = 0.25f;
    el.border.roundness = 0.03f;
    el.border.tint_team_color = 0.8f;
    el.text_tint_team_color = 0.4f;
    scene.elements.push_back(el);
    ui.scenes.push_back(scene);
    ui.windows.push_back(win);

    ASSERT_TRUE(ConfigSerializer::SaveUIConfig(ui_path, ui));

    UIConfig loaded;
    std::string err;
    ASSERT_TRUE(ConfigSerializer::LoadUIConfig(ui_path, loaded, &err));
    ASSERT_EQ(loaded.windows.size(), 1u);
    ASSERT_EQ(loaded.scenes.size(), 1u);
    ASSERT_EQ(loaded.scenes[0].elements.size(), 1u);
    const auto& b = loaded.scenes[0].elements[0].border;
    EXPECT_EQ(b.color, "#ff8800");
    EXPECT_FLOAT_EQ(b.thickness, 0.015f);
    EXPECT_FLOAT_EQ(b.hardness, 0.25f);
    EXPECT_FLOAT_EQ(b.roundness, 0.03f);
    EXPECT_FLOAT_EQ(b.tint_team_color, 0.8f);
    ASSERT_TRUE(loaded.scenes[0].elements[0].text_tint_team_color.has_value());
    EXPECT_FLOAT_EQ(*loaded.scenes[0].elements[0].text_tint_team_color, 0.4f);

    std::filesystem::remove(ui_path);
}

TEST(ConfigSerializerTest, RoundTripTemplateBoxProperties) {
    const std::string ui_path = "test_ui_tmpl_box.yaml";
    UIConfig ui;
    TemplateConfig tmpl;
    tmpl.id = 7;
    tmpl.name = "BoxedRow";
    tmpl.type = "scorecard_row";
    tmpl.aspect_ratio = {8.0f, 1.0f};
    tmpl.padding = {0.01f, 0.02f, 0.03f, 0.04f};
    tmpl.margin = {0.005f, 0.006f, 0.007f, 0.008f};
    tmpl.border.color = "#00ff88";
    tmpl.border.thickness = 0.01f;
    tmpl.border.hardness = 0.5f;
    tmpl.border.roundness = 0.02f;
    tmpl.background.enabled = true;
    tmpl.background.color = "#102030";
    tmpl.background.opacity = 0.75f;
    tmpl.background.corner_radius = 6.0f;
    ui.templates.push_back(tmpl);

    ASSERT_TRUE(ConfigSerializer::SaveUIConfig(ui_path, ui));

    UIConfig loaded;
    std::string err;
    ASSERT_TRUE(ConfigSerializer::LoadUIConfig(ui_path, loaded, &err));
    ASSERT_EQ(loaded.templates.size(), 1u);
    const auto& lt = loaded.templates[0];
    EXPECT_FLOAT_EQ(lt.padding.left, 0.01f);
    EXPECT_FLOAT_EQ(lt.padding.right, 0.02f);
    EXPECT_FLOAT_EQ(lt.padding.up, 0.03f);
    EXPECT_FLOAT_EQ(lt.padding.down, 0.04f);
    EXPECT_FLOAT_EQ(lt.margin.left, 0.005f);
    EXPECT_FLOAT_EQ(lt.margin.right, 0.006f);
    EXPECT_FLOAT_EQ(lt.margin.up, 0.007f);
    EXPECT_FLOAT_EQ(lt.margin.down, 0.008f);
    EXPECT_EQ(lt.border.color, "#00ff88");
    EXPECT_FLOAT_EQ(lt.border.thickness, 0.01f);
    EXPECT_FLOAT_EQ(lt.border.hardness, 0.5f);
    EXPECT_FLOAT_EQ(lt.border.roundness, 0.02f);
    EXPECT_TRUE(lt.background.enabled);
    EXPECT_EQ(lt.background.color, "#102030");
    EXPECT_FLOAT_EQ(lt.background.opacity, 0.75f);
    EXPECT_FLOAT_EQ(lt.background.corner_radius, 6.0f);

    std::filesystem::remove(ui_path);
}

TEST(ConfigSerializerTest, RoundTripElementRenderMode) {
    const std::string ui_path = "test_render_mode_ui.yaml";
    UIConfig ui;
    TemplateConfig tmpl;
    tmpl.id = 1;
    tmpl.name = "Profile";
    tmpl.type = "player_profile";

    ElementConfig lives_el;
    lives_el.type = "player_lives";
    lives_el.render_mode = "circle";
    lives_el.label = "center";
    tmpl.elements.push_back(lives_el);

    ElementConfig ammo_el;
    ammo_el.type = "player_ammo";
    ammo_el.render_mode = "number";
    tmpl.elements.push_back(ammo_el);

    ElementConfig sp_el;
    sp_el.type = "player_special_points";
    sp_el.render_mode = "circle";
    sp_el.label = "right_short";
    tmpl.elements.push_back(sp_el);

    ElementConfig ticks_el;
    ticks_el.type = "player_missiles";
    ticks_el.render_mode = "ticks";
    ticks_el.orientation = "horizontal";
    ticks_el.tick_full_image = "assets/tick_full.png";
    ticks_el.tick_empty_image = "assets/tick_empty.png";
    ticks_el.tick_minimum = 3;
    ticks_el.tick_maximum = 6;
    ticks_el.tick_frequency = 2;
    ticks_el.tick_scale = 1.5f;
    tmpl.elements.push_back(ticks_el);

    ui.templates.push_back(tmpl);

    ASSERT_TRUE(ConfigSerializer::SaveUIConfig(ui_path, ui));

    UIConfig loaded;
    std::string err;
    ASSERT_TRUE(ConfigSerializer::LoadUIConfig(ui_path, loaded, &err));
    ASSERT_EQ(loaded.templates.size(), 1u);
    ASSERT_EQ(loaded.templates[0].elements.size(), 4u);
    EXPECT_EQ(loaded.templates[0].elements[0].render_mode, "circle");
    EXPECT_EQ(loaded.templates[0].elements[0].label, "center");
    EXPECT_EQ(loaded.templates[0].elements[1].render_mode, "number");
    EXPECT_EQ(loaded.templates[0].elements[1].label, "right_full");
    EXPECT_EQ(loaded.templates[0].elements[2].render_mode, "circle");
    EXPECT_EQ(loaded.templates[0].elements[2].label, "right_short");
    EXPECT_EQ(loaded.templates[0].elements[3].render_mode, "ticks");
    EXPECT_EQ(loaded.templates[0].elements[3].orientation, "horizontal");
    EXPECT_EQ(
        loaded.templates[0].elements[3].tick_full_image,
        "assets/tick_full.png");
    EXPECT_EQ(
        loaded.templates[0].elements[3].tick_empty_image,
        "assets/tick_empty.png");
    EXPECT_EQ(loaded.templates[0].elements[3].tick_minimum, 3);
    EXPECT_EQ(loaded.templates[0].elements[3].tick_maximum, 6);
    EXPECT_EQ(loaded.templates[0].elements[3].tick_frequency, 2);
    EXPECT_FLOAT_EQ(loaded.templates[0].elements[3].tick_scale, 1.5f);

    std::filesystem::remove(ui_path);
}

TEST(ConfigSerializerTest, RoundTripTextBorderOptions) {
    const std::string ui_path = "test_text_border_ui.yaml";
    UIConfig ui;
    ui.text_border_alpha = 0.45f;
    ui.text_border_size = 1.25f;

    SceneConfig sc;
    sc.id = 1;
    sc.name = "Main";

    WindowConfig wcfg;
    wcfg.id = 1;
    wcfg.title = "Main";
    wcfg.scene_id = 1;

    ElementConfig el_default;
    el_default.type = "user_text";
    el_default.text = "Default";
    sc.elements.push_back(el_default);

    ElementConfig el_override;
    el_override.type = "user_text";
    el_override.text = "Override";
    el_override.text_border_alpha = 0.2f;
    el_override.text_border_size = 0.0f;
    sc.elements.push_back(el_override);

    ui.scenes.push_back(sc);
    ui.windows.push_back(wcfg);

    ASSERT_TRUE(ConfigSerializer::SaveUIConfig(ui_path, ui));

    UIConfig loaded;
    std::string err;
    ASSERT_TRUE(ConfigSerializer::LoadUIConfig(ui_path, loaded, &err));
    EXPECT_FLOAT_EQ(loaded.text_border_alpha, 0.45f);
    EXPECT_FLOAT_EQ(loaded.text_border_size, 1.25f);
    ASSERT_EQ(loaded.windows.size(), 1u);
    ASSERT_EQ(loaded.scenes.size(), 1u);
    ASSERT_EQ(loaded.scenes[0].elements.size(), 2u);
    EXPECT_FALSE(loaded.scenes[0].elements[0].text_border_alpha.has_value());
    EXPECT_FALSE(loaded.scenes[0].elements[0].text_border_size.has_value());
    ASSERT_TRUE(loaded.scenes[0].elements[1].text_border_alpha.has_value());
    ASSERT_TRUE(loaded.scenes[0].elements[1].text_border_size.has_value());
    EXPECT_FLOAT_EQ(*loaded.scenes[0].elements[1].text_border_alpha, 0.2f);
    EXPECT_FLOAT_EQ(*loaded.scenes[0].elements[1].text_border_size, 0.0f);

    std::filesystem::remove(ui_path);
}

TEST(ConfigSerializerTest, RoundTripTopLevelTeamLogoWithTeamIndex) {
    const std::string ui_path = "test_team_logo_ui.yaml";
    UIConfig ui;
    SceneConfig sc;
    sc.id = 1;
    sc.name = "Main";
    WindowConfig wcfg;
    wcfg.id = 1;
    wcfg.title = "Main";
    wcfg.scene_id = 1;

    ElementConfig logo_el;
    logo_el.type = "team_logo";
    logo_el.team_index = 1;
    logo_el.fit = "scale";
    logo_el.opacity = 0.85f;
    logo_el.image_file = "assets/fallback_logo.png";
    sc.elements.push_back(logo_el);
    ui.scenes.push_back(sc);
    ui.windows.push_back(wcfg);

    ASSERT_TRUE(ConfigSerializer::SaveUIConfig(ui_path, ui));

    UIConfig loaded;
    std::string err;
    ASSERT_TRUE(ConfigSerializer::LoadUIConfig(ui_path, loaded, &err));
    ASSERT_EQ(loaded.windows.size(), 1u);
    ASSERT_EQ(loaded.scenes.size(), 1u);
    ASSERT_EQ(loaded.scenes[0].elements.size(), 1u);
    const auto& el = loaded.scenes[0].elements[0];
    EXPECT_EQ(el.type, "team_logo");
    EXPECT_EQ(el.team_index, 1);
    EXPECT_EQ(el.fit, "scale");
    EXPECT_FLOAT_EQ(el.opacity, 0.85f);
    EXPECT_EQ(el.image_file, "assets/fallback_logo.png");

    std::filesystem::remove(ui_path);
}

TEST(ConfigSerializerTest, SaveGlobalConfigNormalizesPathsRelativeToConfigDir) {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path base_dir = fs::current_path(ec) / "test_global_rel_cfg";
    const fs::path sub_dir = base_dir / "configs";
    const fs::path layouts_dir = sub_dir / "layouts";
    const fs::path outside_dir = base_dir / "outside";
    fs::create_directories(layouts_dir, ec);
    fs::create_directories(outside_dir, ec);

    const fs::path cfg_path = sub_dir / "live_renderer_config.yaml";
    const fs::path same_dir_prefs = sub_dir / "preferences.yaml";
    const fs::path sub_dir_ui = layouts_dir / "ui_layout.yaml";

    GlobalConfig cfg;
    cfg.ui_config_file = sub_dir_ui.string();
    cfg.preferences_file = same_dir_prefs.string();
    ASSERT_TRUE(ConfigSerializer::SaveGlobalConfig(cfg_path.string(), cfg));

    GlobalConfig loaded;
    ASSERT_TRUE(ConfigSerializer::LoadGlobalConfig(cfg_path.string(), loaded));
    EXPECT_EQ(loaded.ui_config_file, "layouts/ui_layout.yaml");
    EXPECT_EQ(loaded.preferences_file, "preferences.yaml");

    // Paths outside the config directory tree retain their full path.
    const fs::path outside_ui = outside_dir / "external_ui.yaml";
    cfg.ui_config_file = outside_ui.string();
    ASSERT_TRUE(ConfigSerializer::SaveGlobalConfig(cfg_path.string(), cfg));

    GlobalConfig loaded_outside;
    ASSERT_TRUE(
        ConfigSerializer::LoadGlobalConfig(cfg_path.string(), loaded_outside));
    EXPECT_EQ(loaded_outside.ui_config_file, outside_ui.generic_string());
    EXPECT_EQ(loaded_outside.preferences_file, "preferences.yaml");

    fs::remove_all(base_dir, ec);
}

TEST(ConfigSerializerTest, RoundTripPlayerHudTemplateAndDowntimeBar) {
    const std::string ui_path = "test_player_hud_ui.yaml";
    UIConfig ui;
    TemplateConfig tmpl;
    tmpl.id = 7;
    tmpl.name = "Main Player HUD";
    tmpl.type = "player_hud";
    tmpl.aspect_ratio = {16.0f, 9.0f};

    ElementConfig dt;
    dt.type = "player_hud_downtime_bar";
    dt.rect = {0.30f, 0.14f, 0.40f, 0.03f};
    dt.opacity = 0.85f;
    dt.aliasing = "nearest";
    tmpl.elements.push_back(dt);
    ui.templates.push_back(tmpl);

    ASSERT_TRUE(ConfigSerializer::SaveUIConfig(ui_path, ui));

    UIConfig loaded;
    std::string err;
    ASSERT_TRUE(ConfigSerializer::LoadUIConfig(ui_path, loaded, &err));
    ASSERT_EQ(loaded.templates.size(), 1u);
    EXPECT_EQ(loaded.templates[0].type, "player_hud");
    EXPECT_FLOAT_EQ(loaded.templates[0].aspect_ratio[0], 16.0f);
    EXPECT_FLOAT_EQ(loaded.templates[0].aspect_ratio[1], 9.0f);
    ASSERT_EQ(loaded.templates[0].elements.size(), 1u);
    const auto& loaded_dt = loaded.templates[0].elements[0];
    EXPECT_EQ(loaded_dt.type, "player_hud_downtime_bar");
    EXPECT_FLOAT_EQ(loaded_dt.rect[0], 0.30f);
    EXPECT_FLOAT_EQ(loaded_dt.rect[1], 0.14f);
    EXPECT_FLOAT_EQ(loaded_dt.rect[2], 0.40f);
    EXPECT_FLOAT_EQ(loaded_dt.rect[3], 0.03f);
    EXPECT_FLOAT_EQ(loaded_dt.opacity, 0.85f);
    EXPECT_EQ(loaded_dt.aliasing, "nearest");

    std::filesystem::remove(ui_path);
}

TEST(ConfigSerializerTest, RoundTripTopLevelPlayerHudElement) {
    const std::string ui_path = "test_player_hud_top_level_ui.yaml";
    UIConfig ui;

    TemplateConfig tmpl;
    tmpl.id = 12;
    tmpl.name = "HUD Tmpl";
    tmpl.type = "player_hud";
    ui.templates.push_back(tmpl);

    SceneConfig sc;
    sc.id = 1;
    sc.name = "Main";
    WindowConfig win;
    win.id = 1;
    win.title = "Main";
    win.scene_id = 1;

    ElementConfig hud_focus;
    hud_focus.type = "player_hud";
    hud_focus.player_hud_template_id = 12;
    hud_focus.focus_player_index = 1;
    hud_focus.rect = {0.0f, 0.0f, 0.5f, 1.0f};
    sc.elements.push_back(hud_focus);

    ElementConfig hud_feed;
    hud_feed.type = "player_hud";
    hud_feed.player_hud_template_id = 12;
    hud_feed.feed_name = "GoPro 1";
    hud_feed.rect = {0.5f, 0.0f, 0.5f, 1.0f};
    sc.elements.push_back(hud_feed);

    ElementConfig hud_feed_el;
    hud_feed_el.type = "player_hud";
    hud_feed_el.player_hud_template_id = 12;
    hud_feed_el.feed_element_name = "MainCam";
    hud_feed_el.rect = {0.25f, 0.25f, 0.5f, 0.5f};
    sc.elements.push_back(hud_feed_el);

    ui.scenes.push_back(sc);
    ui.windows.push_back(win);
    ASSERT_TRUE(ConfigSerializer::SaveUIConfig(ui_path, ui));

    UIConfig loaded;
    std::string err;
    ASSERT_TRUE(ConfigSerializer::LoadUIConfig(ui_path, loaded, &err));
    ASSERT_EQ(loaded.windows.size(), 1u);
    ASSERT_EQ(loaded.scenes.size(), 1u);
    ASSERT_EQ(loaded.scenes[0].elements.size(), 3u);

    const auto& l_focus = loaded.scenes[0].elements[0];
    EXPECT_EQ(l_focus.type, "player_hud");
    EXPECT_EQ(l_focus.player_hud_template_id, 12);
    EXPECT_EQ(l_focus.focus_player_index, 1);
    EXPECT_TRUE(l_focus.feed_name.empty());
    EXPECT_TRUE(l_focus.feed_element_name.empty());

    const auto& l_feed = loaded.scenes[0].elements[1];
    EXPECT_EQ(l_feed.type, "player_hud");
    EXPECT_EQ(l_feed.player_hud_template_id, 12);
    EXPECT_EQ(l_feed.focus_player_index, -1);
    EXPECT_EQ(l_feed.feed_name, "GoPro 1");
    EXPECT_TRUE(l_feed.feed_element_name.empty());

    const auto& l_feed_el = loaded.scenes[0].elements[2];
    EXPECT_EQ(l_feed_el.type, "player_hud");
    EXPECT_EQ(l_feed_el.player_hud_template_id, 12);
    EXPECT_EQ(l_feed_el.focus_player_index, -1);
    EXPECT_TRUE(l_feed_el.feed_name.empty());
    EXPECT_EQ(l_feed_el.feed_element_name, "MainCam");

    std::filesystem::remove(ui_path);
}

TEST(ConfigSerializerTest, RoundTripPlayerHudBorderConfig) {
    const std::string ui_path = "test_player_hud_border_ui.yaml";
    UIConfig ui;

    TemplateConfig tmpl;
    tmpl.id = 15;
    tmpl.name = "HUD Border Tmpl";
    tmpl.type = "player_hud";

    ElementConfig border_el;
    border_el.type = "player_hud_border";
    border_el.rect = {0.0f, 0.0f, 1.0f, 1.0f};
    border_el.opacity = 0.9f;
    border_el.border_duration_hp_s = 0.75f;
    border_el.border_duration_down_s = 1.5f;
    border_el.border_max_scale = 1.35f;
    border_el.border_color_zapped_hp = "#112233";
    border_el.border_color_resupplied = "#445566";
    border_el.border_color_other = "#778899";
    border_el.border_color_penalty = "#aabbcc";
    border_el.border_color_ball_carrier = "#ddeeff";
    border_el.border_ball_pulse_speed = 2.5f;
    tmpl.elements.push_back(border_el);
    ui.templates.push_back(tmpl);

    ASSERT_TRUE(ConfigSerializer::SaveUIConfig(ui_path, ui));

    UIConfig loaded;
    std::string err;
    ASSERT_TRUE(ConfigSerializer::LoadUIConfig(ui_path, loaded, &err));
    ASSERT_EQ(loaded.templates.size(), 1u);
    ASSERT_EQ(loaded.templates[0].elements.size(), 1u);
    const auto& l = loaded.templates[0].elements[0];
    EXPECT_EQ(l.type, "player_hud_border");
    EXPECT_FLOAT_EQ(l.opacity, 0.9f);
    EXPECT_FLOAT_EQ(l.border_duration_hp_s, 0.75f);
    EXPECT_FLOAT_EQ(l.border_duration_down_s, 1.5f);
    EXPECT_FLOAT_EQ(l.border_max_scale, 1.35f);
    EXPECT_EQ(l.border_color_zapped_hp, "#112233");
    EXPECT_EQ(l.border_color_resupplied, "#445566");
    EXPECT_EQ(l.border_color_other, "#778899");
    EXPECT_EQ(l.border_color_penalty, "#aabbcc");
    EXPECT_EQ(l.border_color_ball_carrier, "#ddeeff");
    EXPECT_FLOAT_EQ(l.border_ball_pulse_speed, 2.5f);

    std::filesystem::remove(ui_path);
}

TEST(ConfigSerializerTest, RoundTripPlayerHudPlayerEventsConfig) {
    const std::string ui_path = "test_player_hud_events_ui.yaml";
    UIConfig ui;

    TemplateConfig tmpl;
    tmpl.id = 16;
    tmpl.name = "HUD Events Tmpl";
    tmpl.type = "player_hud";

    ElementConfig ev_el;
    ev_el.type = "player_hud_player_events";
    ev_el.rect = {0.05f, 0.25f, 0.40f, 0.25f};
    ev_el.lines = 5;
    ev_el.display_time = 3.5f;
    ev_el.fadeout_time = 0.75f;
    ev_el.vertical_spacing = 0.01f;
    ev_el.alignment = "right";
    tmpl.elements.push_back(ev_el);
    ui.templates.push_back(tmpl);

    ASSERT_TRUE(ConfigSerializer::SaveUIConfig(ui_path, ui));

    UIConfig loaded;
    std::string err;
    ASSERT_TRUE(ConfigSerializer::LoadUIConfig(ui_path, loaded, &err));
    ASSERT_EQ(loaded.templates.size(), 1u);
    ASSERT_EQ(loaded.templates[0].elements.size(), 1u);
    const auto& l = loaded.templates[0].elements[0];
    EXPECT_EQ(l.type, "player_hud_player_events");
    EXPECT_EQ(l.lines, 5);
    EXPECT_FLOAT_EQ(l.display_time, 3.5f);
    EXPECT_FLOAT_EQ(l.fadeout_time, 0.75f);
    EXPECT_FLOAT_EQ(l.vertical_spacing, 0.01f);
    EXPECT_EQ(l.alignment, "right");

    std::filesystem::remove(ui_path);
}

TEST(ConfigSerializerTest, MigratesLegacyWindowElementsToScenes) {
    const std::string ui_path = "test_legacy_windows_ui.yaml";
    {
        std::ofstream fout(ui_path);
        fout << "templates: []\n"
             << "windows:\n"
             << "  - id: 1\n"
             << "    title: Main Window\n"
             << "    rect: [10, 20, 1280, 720]\n"
             << "    elements:\n"
             << "      - type: game_timer\n"
             << "        name: timer_el\n"
             << "  - id: 2\n"
             << "    title: Side Window\n"
             << "    rect: [30, 40, 800, 600]\n"
             << "    elements:\n"
             << "      - type: user_text\n"
             << "        text: Hello\n";
    }

    UIConfig loaded;
    std::string err;
    ASSERT_TRUE(ConfigSerializer::LoadUIConfig(ui_path, loaded, &err));
    ASSERT_EQ(loaded.windows.size(), 2u);
    ASSERT_EQ(loaded.scenes.size(), 2u);

    EXPECT_EQ(loaded.windows[0].scene_id, 1);
    EXPECT_EQ(loaded.scenes[0].id, 1);
    EXPECT_EQ(loaded.scenes[0].name, "Main Window");
    ASSERT_EQ(loaded.scenes[0].elements.size(), 1u);
    EXPECT_EQ(loaded.scenes[0].elements[0].type, "game_timer");
    EXPECT_EQ(loaded.scenes[0].elements[0].name, "timer_el");

    EXPECT_EQ(loaded.windows[1].scene_id, 2);
    EXPECT_EQ(loaded.scenes[1].id, 2);
    EXPECT_EQ(loaded.scenes[1].name, "Side Window");
    ASSERT_EQ(loaded.scenes[1].elements.size(), 1u);
    EXPECT_EQ(loaded.scenes[1].elements[0].type, "user_text");
    EXPECT_EQ(loaded.scenes[1].elements[0].text, "Hello");
    EXPECT_EQ(loaded.windows[0].eligible_scene_ids, (std::vector<int>{1}));
    EXPECT_EQ(loaded.windows[1].eligible_scene_ids, (std::vector<int>{2}));

    std::filesystem::remove(ui_path);
}

TEST(ConfigSerializerTest, RoundTripsEligibleSceneIdsAndFiltersUnknown) {
    const std::string ui_path = "test_eligible_scenes_ui.yaml";
    UIConfig ui;
    SceneConfig s1;
    s1.id = 1;
    s1.name = "Scoreboard";
    SceneConfig s2;
    s2.id = 2;
    s2.name = "Intermission";
    SceneConfig s3;
    s3.id = 3;
    s3.name = "Standings";
    ui.scenes = {s1, s2, s3};

    WindowConfig win1;
    win1.id = 1;
    win1.title = "Main";
    win1.scene_id = 1;
    win1.eligible_scene_ids = {1, 3, 999, 1};
    WindowConfig win2;
    win2.id = 2;
    win2.title = "Side";
    win2.scene_id = 2;
    // Leave eligible_scene_ids empty to verify normalization adds scene_id.
    ui.windows = {win1, win2};

    std::string err;
    ASSERT_TRUE(ConfigSerializer::SaveUIConfig(ui_path, ui));

    UIConfig loaded;
    ASSERT_TRUE(ConfigSerializer::LoadUIConfig(ui_path, loaded, &err));
    ASSERT_EQ(loaded.windows.size(), 2u);
    EXPECT_EQ(
        loaded.windows[0].eligible_scene_ids, (std::vector<int>{1, 3}));
    EXPECT_EQ(loaded.windows[1].eligible_scene_ids, (std::vector<int>{2}));

    std::filesystem::remove(ui_path);
}

TEST(ConfigSerializerTest, RoundTripsAutomationsInUIConfig) {
    const std::string ui_path = "test_automations_ui.yaml";
    UIConfig ui;
    SceneConfig s1;
    s1.id = 1;
    s1.name = "Live HUD";
    SceneConfig s2;
    s2.id = 2;
    s2.name = "Postgame Summary";
    ui.scenes = {s1, s2};

    WindowConfig win;
    win.id = 10;
    win.title = "Main Window";
    win.scene_id = 1;
    ui.windows.push_back(win);

    AutomationConfig a1;
    a1.id = 1;
    a1.trigger = AutomationTrigger::GameStart;
    a1.delay_seconds = 1.5f;
    a1.action = AutomationActionType::SetScene;
    a1.window_id = 10;
    a1.scene_id = 1;

    AutomationConfig a2;
    a2.id = 2;
    a2.trigger = AutomationTrigger::EndOfGame;
    a2.delay_seconds = 12.0f;
    a2.action = AutomationActionType::SetScene;
    a2.window_id = 10;
    a2.scene_id = 2;

    ui.automations = {a1, a2};

    ASSERT_TRUE(ConfigSerializer::SaveUIConfig(ui_path, ui));

    UIConfig loaded;
    std::string err;
    ASSERT_TRUE(ConfigSerializer::LoadUIConfig(ui_path, loaded, &err));
    ASSERT_EQ(loaded.automations.size(), 2u);
    EXPECT_EQ(loaded.automations[0].id, 1);
    EXPECT_EQ(loaded.automations[0].trigger, AutomationTrigger::GameStart);
    EXPECT_FLOAT_EQ(loaded.automations[0].delay_seconds, 1.5f);
    EXPECT_EQ(loaded.automations[0].action, AutomationActionType::SetScene);
    EXPECT_EQ(loaded.automations[0].window_id, 10);
    EXPECT_EQ(loaded.automations[0].scene_id, 1);

    EXPECT_EQ(loaded.automations[1].id, 2);
    EXPECT_EQ(loaded.automations[1].trigger, AutomationTrigger::EndOfGame);
    EXPECT_FLOAT_EQ(loaded.automations[1].delay_seconds, 12.0f);
    EXPECT_EQ(loaded.automations[1].action, AutomationActionType::SetScene);
    EXPECT_EQ(loaded.automations[1].window_id, 10);
    EXPECT_EQ(loaded.automations[1].scene_id, 2);

    std::filesystem::remove(ui_path);
}

TEST(ConfigSerializerTest, ResolvesAndNormalizesRelativeFeedVideoPaths) {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path base_dir = fs::current_path(ec) / "test_feed_rel_cfg";
    const fs::path cfg_dir = base_dir / "configs";
    const fs::path caller_dir = base_dir / "caller";
    const fs::path folder_dir = cfg_dir / "folder";
    fs::remove_all(base_dir, ec);
    fs::create_directories(folder_dir, ec);
    fs::create_directories(caller_dir, ec);

    const fs::path video_in_cfg = cfg_dir / "my_video.mp4";
    const fs::path video_in_subfolder = folder_dir / "sub_video.mp4";
    const fs::path video_in_caller = caller_dir / "caller_video.mp4";
    {
        std::ofstream f1(video_in_cfg);
        f1 << "dummy";
        std::ofstream f2(video_in_subfolder);
        f2 << "dummy";
        std::ofstream f3(video_in_caller);
        f3 << "dummy";
    }

    const fs::path cfg_path = cfg_dir / "live_renderer_config.yaml";
    GlobalConfig cfg;
    cfg.feeds.push_back(FeedConfig{"Local 1", video_in_cfg.string(), 0, -1});
    cfg.feeds.push_back(
        FeedConfig{"Local 2", video_in_subfolder.string(), 0, -1});
    cfg.feeds.push_back(FeedConfig{"Caller", "caller_video.mp4", 0, -1});
    cfg.feeds.push_back(FeedConfig{"Stream", "rtsp://10.0.0.1/live", 0, -1});
    ASSERT_TRUE(ConfigSerializer::SaveGlobalConfig(cfg_path.string(), cfg));

    GlobalConfig loaded;
    ASSERT_TRUE(ConfigSerializer::LoadGlobalConfig(cfg_path.string(), loaded));
    ASSERT_EQ(loaded.feeds.size(), 4u);
    EXPECT_EQ(loaded.feeds[0].url, "my_video.mp4");
    EXPECT_EQ(loaded.feeds[1].url, "folder/sub_video.mp4");
    EXPECT_EQ(loaded.feeds[2].url, "caller_video.mp4");
    EXPECT_EQ(loaded.feeds[3].url, "rtsp://10.0.0.1/live");

    ConfigSerializer::ResolveGlobalConfigPaths(
        loaded, cfg_path.string(), caller_dir.string());
    EXPECT_EQ(loaded.feeds[0].url, video_in_cfg.lexically_normal().generic_string());
    EXPECT_EQ(
        loaded.feeds[1].url,
        video_in_subfolder.lexically_normal().generic_string());
    EXPECT_EQ(
        loaded.feeds[2].url,
        video_in_caller.lexically_normal().generic_string());
    EXPECT_EQ(loaded.feeds[3].url, "rtsp://10.0.0.1/live");

    fs::remove_all(base_dir, ec);
}

TEST(ConfigSerializerTest, RoundTripsSoundMixesAndFeedVolumes) {
    const std::string cfg_path = "test_sound_mix_global.yaml";
    GlobalConfig cfg;
    FeedConfig f1{"Cam 1", "rtsp://10.0.0.1/cam1", 0, -1, 0.65f};
    FeedConfig f2{"Commentary", "rtsp://10.0.0.2/mic", 50, -1, 1.0f};
    cfg.feeds = {f1, f2};

    SoundMixConfig mix1;
    mix1.name = "Game Audio";
    mix1.feed_volumes = {{"Cam 1", 0.9f}, {"Commentary", 0.4f}};
    SoundMixConfig mix2;
    mix2.name = "Booth Focus";
    mix2.feed_volumes = {{"Cam 1", 0.15f}, {"Commentary", 1.0f}};
    cfg.sound_mixes = {mix1, mix2};

    ASSERT_TRUE(ConfigSerializer::SaveGlobalConfig(cfg_path, cfg));

    GlobalConfig loaded;
    std::string err;
    ASSERT_TRUE(ConfigSerializer::LoadGlobalConfig(cfg_path, loaded, &err));
    ASSERT_EQ(loaded.feeds.size(), 2u);
    EXPECT_FLOAT_EQ(loaded.feeds[0].volume, 0.65f);
    EXPECT_FLOAT_EQ(loaded.feeds[1].volume, 1.0f);

    ASSERT_EQ(loaded.sound_mixes.size(), 2u);
    EXPECT_EQ(loaded.sound_mixes[0].name, "Game Audio");
    EXPECT_FLOAT_EQ(loaded.sound_mixes[0].feed_volumes.at("Cam 1"), 0.9f);
    EXPECT_FLOAT_EQ(
        loaded.sound_mixes[0].feed_volumes.at("Commentary"), 0.4f);
    EXPECT_EQ(loaded.sound_mixes[1].name, "Booth Focus");
    EXPECT_FLOAT_EQ(loaded.sound_mixes[1].feed_volumes.at("Cam 1"), 0.15f);
    EXPECT_FLOAT_EQ(
        loaded.sound_mixes[1].feed_volumes.at("Commentary"), 1.0f);

    std::filesystem::remove(cfg_path);
}

TEST(ConfigSerializerTest, RoundTripGroupElementWithNestedChildren) {
    UIConfig ui;
    SceneConfig scene;
    scene.id = 1;
    scene.name = "Group Scene";

    ElementConfig group;
    group.type = "group";
    group.name = "hud_group";
    group.rect = {0.10f, 0.20f, 0.50f, 0.40f};
    group.padding = {0.01f, 0.01f, 0.02f, 0.02f};
    group.margin = {0.005f, 0.005f, 0.005f, 0.005f};
    group.background.enabled = true;
    group.background.color = "#112233";
    group.border.color = "#ffaa00";
    group.border.thickness = 0.004f;

    ElementConfig child_text;
    child_text.type = "user_text";
    child_text.rect = {0.05f, 0.06f, 0.30f, 0.08f};
    child_text.text = "Inside Group";

    ElementConfig nested_group;
    nested_group.type = "group";
    nested_group.rect = {0.02f, 0.15f, 0.25f, 0.15f};

    ElementConfig grandchild;
    grandchild.type = "user_image";
    grandchild.rect = {0.01f, 0.02f, 0.10f, 0.10f};
    grandchild.image_file = "assets/icon.png";
    nested_group.elements.push_back(grandchild);

    group.elements.push_back(child_text);
    group.elements.push_back(nested_group);
    scene.elements.push_back(group);
    ui.scenes.push_back(scene);

    const std::string ui_path = "test_group_roundtrip_ui.yaml";
    ASSERT_TRUE(ConfigSerializer::SaveUIConfig(ui_path, ui));

    UIConfig loaded;
    std::string err;
    ASSERT_TRUE(ConfigSerializer::LoadUIConfig(ui_path, loaded, &err)) << err;
    ASSERT_EQ(loaded.scenes.size(), 1u);
    ASSERT_EQ(loaded.scenes[0].elements.size(), 1u);
    const auto& loaded_group = loaded.scenes[0].elements[0];
    EXPECT_EQ(loaded_group.type, "group");
    EXPECT_EQ(loaded_group.name, "hud_group");
    EXPECT_FLOAT_EQ(loaded_group.rect[0], 0.10f);
    EXPECT_FLOAT_EQ(loaded_group.rect[1], 0.20f);
    EXPECT_TRUE(loaded_group.background.enabled);
    EXPECT_EQ(loaded_group.background.color, "#112233");
    EXPECT_FLOAT_EQ(loaded_group.border.thickness, 0.004f);
    ASSERT_EQ(loaded_group.elements.size(), 2u);
    EXPECT_EQ(loaded_group.elements[0].type, "user_text");
    EXPECT_EQ(loaded_group.elements[0].text, "Inside Group");
    EXPECT_EQ(loaded_group.elements[1].type, "group");
    ASSERT_EQ(loaded_group.elements[1].elements.size(), 1u);
    EXPECT_EQ(loaded_group.elements[1].elements[0].image_file, "assets/icon.png");

    std::filesystem::remove(ui_path);
}

TEST(ConfigSerializerTest, RoundTripWindowSpoutConfig) {
    const std::string ui_path = "test_window_spout_ui.yaml";
    UIConfig ui;
    SceneConfig scene;
    scene.id = 1;
    scene.name = "Main";
    ui.scenes.push_back(scene);

    WindowConfig win1;
    win1.id = 1;
    win1.title = "Broadcast HUD";
    win1.scene_id = 1;
    win1.spout_support = SpoutSupport::kTransparent;
    win1.spout_enabled = true;
    win1.spout_source_name = "LF_Broadcast_Spout";

    WindowConfig win2;
    win2.id = 2;
    win2.title = "Scoreboard";
    win2.scene_id = 1;
    win2.spout_support = SpoutSupport::kOpaque;
    win2.spout_enabled = false;
    win2.spout_source_name = "LF_Scoreboard_Spout";

    WindowConfig win3;
    win3.id = 3;
    win3.title = "Default";
    win3.scene_id = 1;

    ui.windows = {win1, win2, win3};

    ASSERT_TRUE(ConfigSerializer::SaveUIConfig(ui_path, ui));

    UIConfig loaded;
    std::string err;
    ASSERT_TRUE(ConfigSerializer::LoadUIConfig(ui_path, loaded, &err)) << err;
    ASSERT_EQ(loaded.windows.size(), 3u);

    EXPECT_EQ(loaded.windows[0].spout_support, SpoutSupport::kTransparent);
    EXPECT_TRUE(loaded.windows[0].spout_enabled);
    EXPECT_EQ(loaded.windows[0].spout_source_name, "LF_Broadcast_Spout");

    EXPECT_EQ(loaded.windows[1].spout_support, SpoutSupport::kOpaque);
    EXPECT_FALSE(loaded.windows[1].spout_enabled);
    EXPECT_EQ(loaded.windows[1].spout_source_name, "LF_Scoreboard_Spout");

    EXPECT_EQ(loaded.windows[2].spout_support, SpoutSupport::kNone);
    EXPECT_FALSE(loaded.windows[2].spout_enabled);
    EXPECT_TRUE(loaded.windows[2].spout_source_name.empty());

    std::filesystem::remove(ui_path);
}

TEST(ConfigSerializerTest, RoundTripRenderSettingsInGlobalConfig) {
    const std::string cfg_path = "test_render_settings_global.yaml";
    GlobalConfig cfg;
    cfg.vsync_enabled = false;
    cfg.target_fps = 120;

    ASSERT_TRUE(ConfigSerializer::SaveGlobalConfig(cfg_path, cfg));

    GlobalConfig loaded;
    std::string err;
    ASSERT_TRUE(ConfigSerializer::LoadGlobalConfig(cfg_path, loaded, &err))
        << err;
    EXPECT_FALSE(loaded.vsync_enabled);
    EXPECT_EQ(loaded.target_fps, 120);

    std::filesystem::remove(cfg_path);
}




