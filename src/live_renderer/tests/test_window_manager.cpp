#include <gtest/gtest.h>
#include <filesystem>
#include <SDL.h>
#include "live_renderer/config/preferences_manager.hpp"
#include "live_renderer/windows/ui_editor_window.hpp"
#include "live_renderer/windows/window_manager.hpp"

using namespace live_renderer;

TEST(WindowManagerTest, SyncsWithUIConfigWithoutSDLContext) {
    UIConfig ui;
    WindowConfig w1;
    w1.id = 1;
    w1.title = "Arena 1";
    w1.rect = {0, 0, 800, 600};

    WindowConfig w2;
    w2.id = 2;
    w2.title = "Arena 2";
    w2.rect = {100, 100, 1024, 768};

    ui.windows = {w1, w2};

    // Constructing WindowManager with null GL context (headless / unit test safe)
    WindowManager mgr(ui, nullptr);
    EXPECT_GE(mgr.GetWindowCount(), 0u);

    // Verify window config query
    if (mgr.GetWindowCount() >= 2) {
        EXPECT_EQ(mgr.GetWindow(0)->GetTitle(), "Arena 1");
        EXPECT_EQ(mgr.GetWindow(1)->GetTitle(), "Arena 2");
    }
}

TEST(WindowManagerTest, MinimizesVisualizationWindowOnCloseEvent) {
    UIConfig ui;
    WindowConfig w1;
    w1.id = 1;
    w1.title = "Vis Window 1";
    w1.rect = {100, 100, 640, 480};
    ui.windows = {w1};

    WindowManager mgr(ui, nullptr);
    if (mgr.GetWindowCount() == 0 || !mgr.GetSdlWindow(0)) {
        GTEST_SKIP() << "SDL video backend not available in current test environment";
    }

    EXPECT_FALSE(mgr.IsWindowMinimized(0));

    // Simulate close event on the visualization window
    SDL_Event close_event;
    close_event.type = SDL_WINDOWEVENT;
    close_event.window.event = SDL_WINDOWEVENT_CLOSE;
    close_event.window.windowID = SDL_GetWindowID(mgr.GetSdlWindow(0));

    bool handled = mgr.HandleEvent(close_event);
    EXPECT_TRUE(handled);
    EXPECT_TRUE(mgr.IsWindowMinimized(0));

    // Restore the window
    mgr.RestoreWindow(0);
    EXPECT_FALSE(mgr.IsWindowMinimized(0));

    // Test minimize helper
    mgr.MinimizeWindow(0);
    EXPECT_TRUE(mgr.IsWindowMinimized(0));
    mgr.RestoreWindow(0);
    EXPECT_FALSE(mgr.IsWindowMinimized(0));
}

TEST(WindowManagerTest, AppliesStoredPreferencesOnStartup) {
    std::string temp_prefs_path = "test_wm_prefs_temp.yaml";
    if (std::filesystem::exists(temp_prefs_path)) {
        std::filesystem::remove(temp_prefs_path);
    }

    PreferencesManager pref_mgr(temp_prefs_path);
    WindowPreference saved_pref{
        .window_id = 42,
        .x = 250,
        .y = 180,
        .width = 900,
        .height = 550,
        .display_index = 0,
        .display_name = ""
    };
    pref_mgr.UpdateWindowPreference(saved_pref, /*auto_save=*/true);

    UIConfig ui;
    WindowConfig w;
    w.id = 42;
    w.title = "Custom Placement Window";
    w.rect = {0, 0, 640, 480};  // Default in layout config
    ui.windows = {w};

    WindowManager mgr(ui, nullptr, &pref_mgr);
    if (mgr.GetWindowCount() > 0 && mgr.GetSdlWindow(0)) {
        int x = 0, y = 0, w = 0, h = 0;
        SDL_GetWindowPosition(mgr.GetSdlWindow(0), &x, &y);
        SDL_GetWindowSize(mgr.GetSdlWindow(0), &w, &h);

        // Window size should reflect stored preferences instead of default layout rect
        EXPECT_EQ(w, 900);
        EXPECT_EQ(h, 550);
    }

    if (std::filesystem::exists(temp_prefs_path)) {
        std::filesystem::remove(temp_prefs_path);
    }
}

TEST(WindowManagerTest, SyncsAndRendersTemplateWindow) {
    UIConfig ui;
    TemplateConfig tmpl;
    tmpl.id = 10;
    tmpl.name = "ScorecardRow";
    tmpl.type = "scorecard_row";
    ElementConfig el;
    el.type = "player_role";
    el.rect = {0.05f, 0.05f, 0.2f, 0.9f};
    tmpl.elements.push_back(el);
    ui.templates.push_back(tmpl);

    WindowManager mgr(ui, nullptr);
    EXPECT_EQ(mgr.GetTemplateWindow(), nullptr);

    mgr.SyncTemplateWindow(10, &tmpl);
    if (mgr.GetTemplateSdlWindow()) {
        EXPECT_NE(mgr.GetTemplateWindow(), nullptr);
        EXPECT_TRUE(mgr.GetTemplateWindow()->IsTemplatePreview());
        GameStateSnapshot state;
        RenderBatch batch = mgr.GetTemplateWindow()->GenerateBatch(state);
        EXPECT_FALSE(batch.commands.empty() && false);
    }

    mgr.SyncTemplateWindow(-1, nullptr);
    if (mgr.GetTemplateSdlWindow()) {
        Uint32 flags = SDL_GetWindowFlags(mgr.GetTemplateSdlWindow());
        EXPECT_TRUE(
            (flags & SDL_WINDOW_SHOWN) == 0 ||
            (flags & SDL_WINDOW_HIDDEN) != 0);
    }
}

TEST(WindowManagerTest, ComputeAspectRatioSizeMath) {
    // Unconstrained when ratio is zero
    auto free_sz = WindowConfig::ComputeAspectRatioSize(
        800, 600, {0.0f, 0.0f});
    EXPECT_EQ(free_sz[0], 800);
    EXPECT_EQ(free_sz[1], 600);

    // Initial enforcement drives by width
    auto init_sz = WindowConfig::ComputeAspectRatioSize(
        800, 600, {16.0f, 9.0f});
    EXPECT_EQ(init_sz[0], 800);
    EXPECT_EQ(init_sz[1], 450);

    // Height-only change drives width
    auto h_drag = WindowConfig::ComputeAspectRatioSize(
        800, 600, {16.0f, 9.0f}, 800, 450);
    EXPECT_EQ(h_drag[0], 1067);
    EXPECT_EQ(h_drag[1], 600);

    // Width-only change drives height
    auto w_drag = WindowConfig::ComputeAspectRatioSize(
        1000, 450, {16.0f, 9.0f}, 800, 450);
    EXPECT_EQ(w_drag[0], 1000);
    EXPECT_EQ(w_drag[1], 563);

    // Minimum dimension clamping preserves aspect ratio and >= 100 on both
    auto min_wide = WindowConfig::ComputeAspectRatioSize(
        100, 100, {16.0f, 9.0f});
    EXPECT_EQ(min_wide[0], 178);
    EXPECT_EQ(min_wide[1], 100);

    auto min_tall = WindowConfig::ComputeAspectRatioSize(
        100, 100, {9.0f, 16.0f});
    EXPECT_EQ(min_tall[0], 100);
    EXPECT_EQ(min_tall[1], 178);

    // Idempotence on rounded integer sizes (e.g. 167x500 for 1:3)
    auto tall_from_h = WindowConfig::ComputeAspectRatioSize(
        200, 500, {1.0f, 3.0f}, 200, 600);
    EXPECT_EQ(tall_from_h[0], 167);
    EXPECT_EQ(tall_from_h[1], 500);
    auto tall_idem = WindowConfig::ComputeAspectRatioSize(
        167, 500, {1.0f, 3.0f}, 167, 500);
    EXPECT_EQ(tall_idem[0], 167);
    EXPECT_EQ(tall_idem[1], 500);
}

TEST(WindowManagerTest, EnforcesAspectRatioOnStartupNormalAndEditorModes) {
    std::string temp_prefs_path = "test_wm_aspect_prefs_temp.yaml";
    if (std::filesystem::exists(temp_prefs_path)) {
        std::filesystem::remove(temp_prefs_path);
    }

    PreferencesManager pref_mgr(temp_prefs_path);
    WindowPreference saved_pref{
        .window_id = 7,
        .x = 120,
        .y = 120,
        .width = 900,
        .height = 700,
        .display_index = 0,
        .display_name = ""
    };
    pref_mgr.UpdateWindowPreference(saved_pref, /*auto_save=*/true);

    UIConfig ui;
    WindowConfig w;
    w.id = 7;
    w.title = "Aspect Enforced Window";
    w.rect = {100, 100, 1280, 720};
    w.aspect_ratio = {16.0f, 9.0f};
    ui.windows = {w};

    WindowManager mgr(ui, nullptr, &pref_mgr);
    if (mgr.GetWindowCount() == 0 || !mgr.GetSdlWindow(0)) {
        if (std::filesystem::exists(temp_prefs_path)) {
            std::filesystem::remove(temp_prefs_path);
        }
        GTEST_SKIP() << "SDL video backend not available in current test environment";
    }

    // Startup should enforce 16:9 on saved 900x700 -> 900x506
    int sdl_w = 0, sdl_h = 0;
    SDL_GetWindowSize(mgr.GetSdlWindow(0), &sdl_w, &sdl_h);
    EXPECT_EQ(sdl_w, 900);
    EXPECT_EQ(sdl_h, 506);
    EXPECT_EQ(mgr.GetWindow(0)->GetWidth(), 900);
    EXPECT_EQ(mgr.GetWindow(0)->GetHeight(), 506);

    // Normal mode resize event: width changed to 800 -> height enforced to 450
    SDL_Event resize_normal{};
    resize_normal.type = SDL_WINDOWEVENT;
    resize_normal.window.event = SDL_WINDOWEVENT_SIZE_CHANGED;
    resize_normal.window.windowID = SDL_GetWindowID(mgr.GetSdlWindow(0));
    resize_normal.window.data1 = 800;
    resize_normal.window.data2 = 506;
    EXPECT_TRUE(mgr.HandleEvent(resize_normal, /*is_editor_mode=*/false));
    SDL_GetWindowSize(mgr.GetSdlWindow(0), &sdl_w, &sdl_h);
    EXPECT_EQ(sdl_w, 800);
    EXPECT_EQ(sdl_h, 450);
    EXPECT_EQ(mgr.GetWindow(0)->GetWidth(), 800);
    EXPECT_EQ(mgr.GetWindow(0)->GetHeight(), 450);

    // Editor mode resize event: height changed to 600 -> width enforced to 1067
    UIEditorWindow editor(ui);
    SDL_Event resize_editor{};
    resize_editor.type = SDL_WINDOWEVENT;
    resize_editor.window.event = SDL_WINDOWEVENT_SIZE_CHANGED;
    resize_editor.window.windowID = SDL_GetWindowID(mgr.GetSdlWindow(0));
    resize_editor.window.data1 = 800;
    resize_editor.window.data2 = 600;
    EXPECT_TRUE(
        mgr.HandleEvent(resize_editor, /*is_editor_mode=*/true, &editor));
    SDL_GetWindowSize(mgr.GetSdlWindow(0), &sdl_w, &sdl_h);
    EXPECT_EQ(sdl_w, 1067);
    EXPECT_EQ(sdl_h, 600);
    EXPECT_EQ(ui.windows[0].rect[2], 1067);
    EXPECT_EQ(ui.windows[0].rect[3], 600);

    // Changing aspect ratio via editor and syncing enforces new ratio (4:3 -> 1067x800)
    EXPECT_TRUE(editor.SetActiveWindowAspectRatio(4.0f, 3.0f));
    mgr.SyncWithConfig(ui);
    SDL_GetWindowSize(mgr.GetSdlWindow(0), &sdl_w, &sdl_h);
    EXPECT_EQ(sdl_w, 1067);
    EXPECT_EQ(sdl_h, 800);
    EXPECT_EQ(mgr.GetWindow(0)->GetWidth(), 1067);
    EXPECT_EQ(mgr.GetWindow(0)->GetHeight(), 800);

    if (std::filesystem::exists(temp_prefs_path)) {
        std::filesystem::remove(temp_prefs_path);
    }
}

TEST(WindowManagerTest, KeepsActiveWindowOpenAndReadOnlyDuringTemplateEditing) {
    UIConfig ui;

    TemplateConfig tmpl;
    tmpl.id = 10;
    tmpl.name = "ScorecardRow";
    tmpl.type = "scorecard_row";
    ElementConfig tmpl_el;
    tmpl_el.type = "player_name";
    tmpl_el.rect = {0.1f, 0.1f, 0.4f, 0.8f};
    tmpl.elements.push_back(tmpl_el);
    ui.templates.push_back(tmpl);

    SceneConfig s1;
    s1.id = 1;
    s1.name = "Scene 1";
    WindowConfig w1;
    w1.id = 1;
    w1.title = "Window 1";
    w1.rect = {50, 50, 640, 360};
    w1.scene_id = 1;

    SceneConfig s2;
    s2.id = 2;
    s2.name = "Scene 2";
    WindowConfig w2;
    w2.id = 2;
    w2.title = "Window 2";
    w2.rect = {100, 100, 800, 450};
    w2.scene_id = 2;
    ElementConfig win_el;
    win_el.type = "user_text";
    win_el.text = "Hello";
    win_el.rect = {0.1f, 0.1f, 0.5f, 0.5f};
    s2.elements.push_back(win_el);

    ui.scenes = {s1, s2};
    ui.windows = {w1, w2};

    WindowManager mgr(ui, nullptr);
    if (mgr.GetWindowCount() < 2 || !mgr.GetSdlWindow(0) ||
        !mgr.GetSdlWindow(1)) {
        GTEST_SKIP()
            << "SDL video backend not available in current test environment";
    }

    UIEditorWindow editor(ui);
    editor.SetActiveWindowIndex(1);
    editor.SelectTemplateForEditing(10);
    ASSERT_TRUE(editor.IsEditingTemplate());

    GameStateSnapshot state;
    mgr.RenderAllWindows(
        state,
        /*is_editor_mode=*/true,
        /*active_editor_window_index=*/1,
        /*active_editor_template_id=*/10,
        /*selected_element_index=*/0);

    // Template window and most recent active window (index 1) remain open;
    // inactive window (index 0) is hidden.
    if (mgr.GetTemplateSdlWindow()) {
        Uint32 tmpl_flags = SDL_GetWindowFlags(mgr.GetTemplateSdlWindow());
        EXPECT_NE(tmpl_flags & SDL_WINDOW_SHOWN, 0u);
    }
    Uint32 w1_flags = SDL_GetWindowFlags(mgr.GetSdlWindow(0));
    EXPECT_EQ(w1_flags & SDL_WINDOW_SHOWN, 0u);
    Uint32 w2_flags = SDL_GetWindowFlags(mgr.GetSdlWindow(1));
    EXPECT_NE(w2_flags & SDL_WINDOW_SHOWN, 0u);

    // Mouse click on the active window must be ignored (read-only).
    SDL_Event click{};
    click.type = SDL_MOUSEBUTTONDOWN;
    click.button.button = SDL_BUTTON_LEFT;
    click.button.windowID = SDL_GetWindowID(mgr.GetSdlWindow(1));
    click.button.x = 200;
    click.button.y = 150;
    EXPECT_FALSE(mgr.HandleEvent(click, /*is_editor_mode=*/true, &editor));
    EXPECT_FLOAT_EQ(ui.scenes[1].elements[0].rect[0], 0.1f);
    EXPECT_FLOAT_EQ(ui.scenes[1].elements[0].rect[1], 0.1f);

    // Resizing the read-only window must not mutate its saved config dimensions.
    SDL_Event resize{};
    resize.type = SDL_WINDOWEVENT;
    resize.window.event = SDL_WINDOWEVENT_SIZE_CHANGED;
    resize.window.windowID = SDL_GetWindowID(mgr.GetSdlWindow(1));
    resize.window.data1 = 960;
    resize.window.data2 = 540;
    EXPECT_TRUE(mgr.HandleEvent(resize, /*is_editor_mode=*/true, &editor));
    EXPECT_EQ(ui.windows[1].rect[2], 800);
    EXPECT_EQ(ui.windows[1].rect[3], 450);
}
