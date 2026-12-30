#include <gtest/gtest.h>
#include <filesystem>
#include "live_renderer/config/config_serializer.hpp"
#include <imgui.h>
#include <imgui_internal.h>
#include "live_renderer/windows/ui_editor_window.hpp"

using namespace live_renderer;

TEST(UIEditorWindowTest, NavigationBetweenWindows) {
    UIConfig ui;
    WindowConfig w1{1, "Window 1", {0, 0, 800, 600}};
    WindowConfig w2{2, "Window 2", {100, 100, 1024, 768}};
    WindowConfig w3{3, "Window 3", {200, 200, 1920, 1080}};
    ui.windows = {w1, w2, w3};

    UIEditorWindow editor(ui);
    EXPECT_EQ(editor.GetActiveWindowIndex(), 0);

    editor.ClickNextWindow();
    EXPECT_EQ(editor.GetActiveWindowIndex(), 1);

    editor.ClickNextWindow();
    EXPECT_EQ(editor.GetActiveWindowIndex(), 2);

    // Wraps around
    editor.ClickNextWindow();
    EXPECT_EQ(editor.GetActiveWindowIndex(), 0);

    editor.ClickPreviousWindow();
    EXPECT_EQ(editor.GetActiveWindowIndex(), 2);
}

TEST(UIEditorWindowTest, CreatingNewWindow) {
    UIConfig ui;
    UIEditorWindow editor(ui);
    size_t initial_count = ui.windows.size();

    editor.ClickNewWindow();
    EXPECT_TRUE(editor.IsNewWindowModalOpen());

    EXPECT_FALSE(editor.ConfirmNewWindow("")); // Empty title rejected
    EXPECT_TRUE(editor.IsNewWindowModalOpen());

    EXPECT_TRUE(editor.ConfirmNewWindow("Arena Scoreboard Window"));
    EXPECT_FALSE(editor.IsNewWindowModalOpen());
    EXPECT_EQ(ui.windows.size(), initial_count + 1);
    EXPECT_EQ(editor.GetActiveWindowIndex(), static_cast<int>(ui.windows.size() - 1));
    EXPECT_EQ(ui.windows.back().title, "Arena Scoreboard Window");
}

TEST(UIEditorWindowTest, TemplateEditingModeLifecycle) {
    UIConfig ui;
    TemplateConfig tmpl;
    tmpl.id = 10;
    tmpl.name = "My Scorecard Row";
    tmpl.type = "scorecard_row";
    ui.templates.push_back(tmpl);

    UIEditorWindow editor(ui);
    EXPECT_FALSE(editor.IsEditingTemplate());
    EXPECT_EQ(editor.GetSelectedTemplateId(), -1);

    // Enter template editing mode
    editor.SelectTemplateForEditing(10);
    EXPECT_TRUE(editor.IsEditingTemplate());
    EXPECT_EQ(editor.GetSelectedTemplateId(), 10);

    // In template editing mode, window cycling should be disabled (no-op)
    int win_idx = editor.GetActiveWindowIndex();
    editor.ClickNextWindow();
    EXPECT_EQ(editor.GetActiveWindowIndex(), win_idx);

    // Creating window should be disabled in template editing mode
    editor.ClickNewWindow();
    EXPECT_FALSE(editor.IsNewWindowModalOpen());

    // Done with template returns to window view
    editor.DoneWithTemplate();
    EXPECT_FALSE(editor.IsEditingTemplate());
    EXPECT_EQ(editor.GetSelectedTemplateId(), -1);
}

TEST(UIEditorWindowTest, CreatingNewTemplateEntersTemplateMode) {
    UIConfig ui;
    UIEditorWindow editor(ui);

    editor.ClickNewTemplate();
    EXPECT_TRUE(editor.IsNewTemplateModalOpen());

    EXPECT_FALSE(editor.ConfirmNewTemplate("", "scorecard_row"));
    EXPECT_TRUE(editor.IsNewTemplateModalOpen());

    EXPECT_TRUE(editor.ConfirmNewTemplate("Header Template", "scorecard_header_row"));
    EXPECT_FALSE(editor.IsNewTemplateModalOpen());
    ASSERT_EQ(ui.templates.size(), 1u);
    EXPECT_EQ(ui.templates[0].name, "Header Template");
    EXPECT_EQ(ui.templates[0].type, "scorecard_header_row");
    EXPECT_TRUE(editor.IsEditingTemplate());
    EXPECT_EQ(editor.GetSelectedTemplateId(), ui.templates[0].id);
}

TEST(UIEditorWindowTest, AddElementRespectsContext) {
    UIConfig ui;
    TemplateConfig tmpl;
    tmpl.id = 1;
    tmpl.name = "Player Row";
    tmpl.type = "scorecard_row";
    ui.templates.push_back(tmpl);

    UIEditorWindow editor(ui);

    // Top-level context
    auto top_types = editor.GetAvailableElementTypes();
    EXPECT_FALSE(top_types.empty());
    bool has_game_timer = false;
    for (const auto& t : top_types) {
        if (t == "game_timer") has_game_timer = true;
    }
    EXPECT_TRUE(has_game_timer);

    bool has_team_logo_top = false;
    bool has_team_name_top = false;
    bool has_team_score_top = false;
    for (const auto& t : top_types) {
        if (t == "team_logo") has_team_logo_top = true;
        if (t == "team_name") has_team_name_top = true;
        if (t == "team_score") has_team_score_top = true;
    }
    EXPECT_TRUE(has_team_logo_top);
    EXPECT_TRUE(has_team_name_top);
    EXPECT_TRUE(has_team_score_top);

    editor.ClickAddElement();
    EXPECT_TRUE(editor.IsAddElementModalOpen());
    EXPECT_TRUE(editor.ConfirmAddElement("game_timer"));
    EXPECT_FALSE(editor.IsAddElementModalOpen());
    ASSERT_NE(editor.GetActiveScene(), nullptr);
    ASSERT_FALSE(editor.GetActiveScene()->elements.empty());
    EXPECT_EQ(editor.GetActiveScene()->elements.back().type, "game_timer");

    // Switch to scorecard_row template context
    editor.SelectTemplateForEditing(1);
    auto tmpl_types = editor.GetAvailableElementTypes();
    bool has_user_text = false;
    bool has_user_image = false;
    bool has_player_lives = false;
    bool has_player_hitpoints = false;
    bool has_team_logo = false;
    bool has_team_name = false;
    bool has_team_score = false;
    bool has_downtime_bar = false;
    for (const auto& t : tmpl_types) {
        if (t == "user_text") has_user_text = true;
        if (t == "user_image") has_user_image = true;
        if (t == "player_lives") has_player_lives = true;
        if (t == "player_hitpoints") has_player_hitpoints = true;
        if (t == "team_logo") has_team_logo = true;
        if (t == "team_name") has_team_name = true;
        if (t == "team_score") has_team_score = true;
        if (t == "player_hud_downtime_bar") has_downtime_bar = true;
    }
    EXPECT_TRUE(has_user_text);
    EXPECT_TRUE(has_user_image);
    EXPECT_TRUE(has_player_lives);
    EXPECT_TRUE(has_player_hitpoints);
    EXPECT_TRUE(has_team_logo);
    EXPECT_TRUE(has_team_name);
    EXPECT_TRUE(has_team_score);
    EXPECT_TRUE(has_downtime_bar);

    editor.ClickAddElement();
    EXPECT_TRUE(editor.ConfirmAddElement("player_lives"));
    ASSERT_FALSE(ui.templates[0].elements.empty());
    EXPECT_EQ(ui.templates[0].elements.back().type, "player_lives");
}

TEST(UIEditorWindowTest, SaveAndBackPersistsConfigFile) {
    std::string test_ui_path = "test_ui_editor_save.yaml";
    UIConfig ui;
    WindowConfig w{1, "Saved Window", {0, 0, 1920, 1080}};
    ui.windows.push_back(w);

    bool callback_called = false;
    UIEditorWindow editor(ui, test_ui_path);
    UIEditorWindow::Callbacks cbs;
    cbs.on_save_and_back = [&]() { callback_called = true; };
    editor.SetCallbacks(cbs);

    EXPECT_TRUE(editor.ClickSaveAndBack());
    EXPECT_TRUE(callback_called);

    UIConfig loaded;
    EXPECT_TRUE(ConfigSerializer::LoadUIConfig(test_ui_path, loaded));
    ASSERT_FALSE(loaded.windows.empty());
    EXPECT_EQ(loaded.windows[0].title, "Saved Window");

    std::filesystem::remove(test_ui_path);
}

TEST(UIEditorWindowTest, SaveAndExitPersistsConfigFile) {
    std::string test_ui_path = "test_ui_editor_save_exit.yaml";
    UIConfig ui;
    WindowConfig w{1, "Exit Saved Window", {0, 0, 1920, 1080}};
    ui.windows.push_back(w);

    bool callback_called = false;
    UIEditorWindow editor(ui, test_ui_path);
    UIEditorWindow::Callbacks cbs;
    cbs.on_save_and_back = [&]() { callback_called = true; };
    editor.SetCallbacks(cbs);

    EXPECT_TRUE(editor.ClickSaveAndExit());
    EXPECT_TRUE(callback_called);

    UIConfig loaded;
    EXPECT_TRUE(ConfigSerializer::LoadUIConfig(test_ui_path, loaded));
    ASSERT_FALSE(loaded.windows.empty());
    EXPECT_EQ(loaded.windows[0].title, "Exit Saved Window");

    std::filesystem::remove(test_ui_path);
}

TEST(UIEditorWindowTest, SaveAndExitFromTemplateModeExitsTemplateAndPersists) {
    std::string test_ui_path = "test_ui_editor_template_exit.yaml";
    UIConfig ui;
    TemplateConfig t;
    t.id = 5;
    t.name = "MyTmpl";
    t.type = "player_profile";
    ui.templates.push_back(t);

    bool callback_called = false;
    UIEditorWindow editor(ui, test_ui_path);
    UIEditorWindow::Callbacks cbs;
    cbs.on_save_and_back = [&]() { callback_called = true; };
    editor.SetCallbacks(cbs);

    editor.SelectTemplateForEditing(5);
    EXPECT_TRUE(editor.IsEditingTemplate());

    EXPECT_TRUE(editor.SaveAndExit());
    EXPECT_FALSE(editor.IsEditingTemplate());
    EXPECT_TRUE(callback_called);

    UIConfig loaded;
    EXPECT_TRUE(ConfigSerializer::LoadUIConfig(test_ui_path, loaded));
    ASSERT_FALSE(loaded.templates.empty());
    EXPECT_EQ(loaded.templates[0].name, "MyTmpl");

    std::filesystem::remove(test_ui_path);
}

TEST(UIEditorWindowTest, SelectElementAndInspectProperties) {
    UIConfig ui;
    UIEditorWindow editor(ui);

    EXPECT_EQ(editor.GetSelectedElementIndex(), -1);
    EXPECT_EQ(editor.GetSelectedElement(), nullptr);

    editor.ClickAddElement();
    EXPECT_TRUE(editor.ConfirmAddElement("user_text"));
    EXPECT_EQ(editor.GetSelectedElementIndex(), 0);

    auto* el = editor.GetSelectedElement();
    ASSERT_NE(el, nullptr);
    EXPECT_EQ(el->type, "user_text");

    // Modify properties
    el->text = "Live Match Countdown";
    el->font_size = 36.0f;
    el->color = "#ff8800";
    el->rect = {0.1f, 0.2f, 0.5f, 0.15f};

    // Verify properties updated on underlying scene element
    ASSERT_NE(editor.GetActiveScene(), nullptr);
    const auto& active_win_elems = editor.GetActiveScene()->elements;
    ASSERT_EQ(active_win_elems.size(), 1u);
    EXPECT_EQ(active_win_elems[0].text, "Live Match Countdown");
    EXPECT_FLOAT_EQ(active_win_elems[0].font_size, 36.0f);
    EXPECT_EQ(active_win_elems[0].color, "#ff8800");
    EXPECT_FLOAT_EQ(active_win_elems[0].rect[0], 0.1f);
}

TEST(UIEditorWindowTest, DeleteAndReorderElements) {
    UIConfig ui;
    UIEditorWindow editor(ui);

    editor.ClickAddElement();
    editor.ConfirmAddElement("user_text");     // Index 0
    editor.ClickAddElement();
    editor.ConfirmAddElement("game_timer");    // Index 1
    editor.ClickAddElement();
    editor.ConfirmAddElement("team_scorecard");// Index 2

    ASSERT_EQ(editor.GetActiveElements().size(), 3u);
    EXPECT_EQ(editor.GetSelectedElementIndex(), 2);

    // Select index 1 (game_timer)
    editor.SetSelectedElementIndex(1);
    EXPECT_EQ(editor.GetSelectedElementIndex(), 1);
    EXPECT_EQ(editor.GetSelectedElement()->type, "game_timer");

    // Move Up: swaps with index 0
    editor.MoveSelectedElementUp();
    EXPECT_EQ(editor.GetSelectedElementIndex(), 0);
    EXPECT_EQ(editor.GetActiveElements()[0].type, "game_timer");
    EXPECT_EQ(editor.GetActiveElements()[1].type, "user_text");

    // Move Down: swaps back with index 1
    editor.MoveSelectedElementDown();
    EXPECT_EQ(editor.GetSelectedElementIndex(), 1);
    EXPECT_EQ(editor.GetActiveElements()[1].type, "game_timer");

    // Delete selected element (game_timer)
    editor.DeleteSelectedElement();
    ASSERT_EQ(editor.GetActiveElements().size(), 2u);
    EXPECT_EQ(editor.GetActiveElements()[0].type, "user_text");
    EXPECT_EQ(editor.GetActiveElements()[1].type, "team_scorecard");
    // Selection stays within bounds
    EXPECT_EQ(editor.GetSelectedElementIndex(), 1);

    // Delete remaining elements
    editor.DeleteSelectedElement();
    editor.DeleteSelectedElement();
    EXPECT_TRUE(editor.GetActiveElements().empty());
    EXPECT_EQ(editor.GetSelectedElementIndex(), -1);
    EXPECT_EQ(editor.GetSelectedElement(), nullptr);
}

TEST(UIEditorWindowTest, TemplateModeActiveElementsAndResetSelection) {
    UIConfig ui;
    TemplateConfig tmpl;
    tmpl.id = 5;
    tmpl.name = "Custom Row";
    tmpl.type = "scorecard_row";
    ui.templates.push_back(tmpl);

    UIEditorWindow editor(ui);
    editor.ClickAddElement();
    editor.ConfirmAddElement("user_text");
    EXPECT_EQ(editor.GetSelectedElementIndex(), 0);

    // Enter template mode: selection should reset to -1
    editor.SelectTemplateForEditing(5);
    EXPECT_TRUE(editor.IsEditingTemplate());
    EXPECT_EQ(editor.GetSelectedElementIndex(), -1);
    EXPECT_TRUE(editor.GetActiveElements().empty());

    // Add element into template
    editor.ClickAddElement();
    EXPECT_TRUE(editor.ConfirmAddElement("player_score"));
    EXPECT_EQ(editor.GetSelectedElementIndex(), 0);
    ASSERT_EQ(editor.GetActiveElements().size(), 1u);
    EXPECT_EQ(editor.GetActiveElements()[0].type, "player_score");

    // Done with template mode: selection should reset to -1, active elements reverts to window
    editor.DoneWithTemplate();
    EXPECT_FALSE(editor.IsEditingTemplate());
    EXPECT_EQ(editor.GetSelectedElementIndex(), -1);
    ASSERT_EQ(editor.GetActiveElements().size(), 1u);
    EXPECT_EQ(editor.GetActiveElements()[0].type, "user_text");
}
TEST(UIEditorWindowTest, RenderImGuiAfterCreatingTemplate) {
    IMGUI_CHECKVERSION();
    ImGuiContext* ctx = ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(800.0f, 600.0f);

    unsigned char* pixels;
    int width, height;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);

    UIConfig ui;
    WindowConfig w1{1, "Window 1", {0, 0, 800, 600}};
    ui.windows = {w1};

    UIEditorWindow editor(ui);

    // Frame 1: Normal editor
    ImGui::NewFrame();
    editor.RenderImGui();
    ImGui::Render();

    // Frame 2: Click new template
    editor.ClickNewTemplate();
    ImGui::NewFrame();
    editor.RenderImGui();
    ImGui::Render();

    // Frame 3: Confirm new template
    EXPECT_TRUE(editor.ConfirmNewTemplate("Template 1", "scorecard_row"));
    ImGui::NewFrame();
    editor.RenderImGui();
    ImGui::Render();

    // Frame 4: Next frame in template mode
    ImGui::NewFrame();
    editor.RenderImGui();
    ImGui::Render();

    ImGui::DestroyContext(ctx);
}

TEST(UIEditorWindowTest, EditTemplateAspectRatio) {
    UIConfig ui;
    TemplateConfig tmpl;
    tmpl.id = 1;
    tmpl.name = "Profile Template";
    tmpl.type = "player_profile";
    tmpl.aspect_ratio = {4.0f, 9.0f};
    ui.templates.push_back(tmpl);

    UIEditorWindow editor(ui);
    EXPECT_EQ(editor.GetActiveTemplate(), nullptr);
    EXPECT_FLOAT_EQ(editor.GetActiveTemplateAspectRatio()[0], 0.0f);

    editor.SelectTemplateForEditing(1);
    EXPECT_TRUE(editor.IsEditingTemplate());
    ASSERT_NE(editor.GetActiveTemplate(), nullptr);
    EXPECT_FLOAT_EQ(editor.GetActiveTemplateAspectRatio()[0], 4.0f);
    EXPECT_FLOAT_EQ(editor.GetActiveTemplateAspectRatio()[1], 9.0f);

    EXPECT_TRUE(editor.SetActiveTemplateAspectRatio(16.0f, 9.0f));
    EXPECT_FLOAT_EQ(editor.GetActiveTemplateAspectRatio()[0], 16.0f);
    EXPECT_FLOAT_EQ(editor.GetActiveTemplateAspectRatio()[1], 9.0f);
    EXPECT_FLOAT_EQ(editor.GetActiveTemplate()->aspect_ratio[0], 16.0f);
    EXPECT_FLOAT_EQ(editor.GetActiveTemplate()->aspect_ratio[1], 9.0f);

    // Rejects non-positive ratios
    EXPECT_FALSE(editor.SetActiveTemplateAspectRatio(-1.0f, 0.0f));
    EXPECT_FLOAT_EQ(editor.GetActiveTemplateAspectRatio()[0], 16.0f);
    EXPECT_FLOAT_EQ(editor.GetActiveTemplateAspectRatio()[1], 9.0f);

    editor.DoneWithTemplate();
    EXPECT_FALSE(editor.IsEditingTemplate());
    EXPECT_EQ(editor.GetActiveTemplate(), nullptr);
}

TEST(UIEditorWindowTest, WindowAspectRatioEditingAndNewWindow) {
    UIConfig ui;
    WindowConfig w1{1, "Main", {0, 0, 1280, 720}};
    ui.windows.push_back(w1);

    UIEditorWindow editor(ui);
    EXPECT_FALSE(editor.IsActiveWindowAspectRatioEnforced());
    EXPECT_FLOAT_EQ(editor.GetActiveWindowAspectRatio()[0], 0.0f);
    EXPECT_FLOAT_EQ(editor.GetActiveWindowAspectRatio()[1], 0.0f);

    // Invalid aspect ratios rejected
    EXPECT_FALSE(editor.SetActiveWindowAspectRatio(0.0f, 9.0f));
    EXPECT_FALSE(editor.SetActiveWindowAspectRatio(16.0f, -1.0f));
    EXPECT_FALSE(editor.IsActiveWindowAspectRatioEnforced());

    // Set 4:3 aspect ratio -> updates window dimensions to match
    EXPECT_TRUE(editor.SetActiveWindowAspectRatio(4.0f, 3.0f));
    EXPECT_TRUE(editor.IsActiveWindowAspectRatioEnforced());
    EXPECT_FLOAT_EQ(editor.GetActiveWindowAspectRatio()[0], 4.0f);
    EXPECT_FLOAT_EQ(editor.GetActiveWindowAspectRatio()[1], 3.0f);
    EXPECT_EQ(ui.windows[0].rect[2], 1280);
    EXPECT_EQ(ui.windows[0].rect[3], 960);

    // UpdateWindowDimensions updates matching window rect
    editor.UpdateWindowDimensions(1, 800, 600);
    EXPECT_EQ(ui.windows[0].rect[2], 800);
    EXPECT_EQ(ui.windows[0].rect[3], 600);

    // Clear aspect ratio
    editor.ClearActiveWindowAspectRatio();
    EXPECT_FALSE(editor.IsActiveWindowAspectRatioEnforced());
    EXPECT_FLOAT_EQ(ui.windows[0].aspect_ratio[0], 0.0f);
    EXPECT_FLOAT_EQ(ui.windows[0].aspect_ratio[1], 0.0f);

    // Create new window with aspect ratio
    editor.ClickNewWindow();
    EXPECT_FALSE(editor.ConfirmNewWindow("Invalid Ratio", 4.0f, 0.0f));
    EXPECT_TRUE(editor.IsNewWindowModalOpen());
    EXPECT_TRUE(editor.ConfirmNewWindow("Square Window", 1.0f, 1.0f));
    EXPECT_FALSE(editor.IsNewWindowModalOpen());
    ASSERT_EQ(ui.windows.size(), 2u);
    EXPECT_TRUE(ui.windows[1].HasAspectRatio());
    EXPECT_EQ(ui.windows[1].rect[2], 1280);
    EXPECT_EQ(ui.windows[1].rect[3], 1280);
}

TEST(UIEditorWindowTest, RenderImGuiWithWindowAspectRatio) {
    IMGUI_CHECKVERSION();
    ImGuiContext* ctx = ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(800.0f, 600.0f);

    unsigned char* pixels;
    int width, height;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);

    UIConfig ui;
    WindowConfig w1{1, "Window 1", {0, 0, 1280, 720}};
    w1.aspect_ratio = {16.0f, 9.0f};
    ui.windows = {w1};

    UIEditorWindow editor(ui);
    ImGui::NewFrame();
    editor.RenderImGui();
    ImGui::Render();

    ImGui::DestroyContext(ctx);
}

TEST(UIEditorWindowTest, PlayerProfileTemplateSupportsUserTextAndUserImage) {
    UIConfig ui;
    WindowConfig w1{1, "Window 1", {0, 0, 1280, 720}};
    ui.windows = {w1};

    UIEditorWindow editor(ui);
    EXPECT_TRUE(editor.ConfirmNewTemplate("Profile1", "player_profile"));

    const auto& types = editor.GetAvailableElementTypes();
    EXPECT_NE(
        std::find(types.begin(), types.end(), "user_text"), types.end());
    EXPECT_NE(
        std::find(types.begin(), types.end(), "user_image"), types.end());

    EXPECT_TRUE(editor.ConfirmAddElement("user_text"));
    EXPECT_TRUE(editor.ConfirmAddElement("user_image"));
    ASSERT_EQ(editor.GetActiveElements().size(), 2u);
    EXPECT_EQ(editor.GetActiveElements()[0].type, "user_text");
    EXPECT_EQ(editor.GetActiveElements()[1].type, "user_image");
}

TEST(UIEditorWindowTest, UndoElementAddMoveAndDelete) {
    UIConfig ui;
    WindowConfig w1{1, "Window 1", {0, 0, 1280, 720}};
    ui.windows = {w1};

    UIEditorWindow editor(ui);
    EXPECT_FALSE(editor.CanUndo());
    EXPECT_EQ(editor.GetUndoStackSize(), 0u);
    EXPECT_FALSE(editor.Undo());

    ASSERT_TRUE(editor.ConfirmAddElement("user_text"));
    ASSERT_TRUE(editor.ConfirmAddElement("game_timer"));
    ASSERT_EQ(editor.GetActiveElements().size(), 2u);
    EXPECT_EQ(editor.GetSelectedElementIndex(), 1);
    EXPECT_EQ(editor.GetUndoStackSize(), 2u);

    editor.MoveSelectedElementUp();
    EXPECT_EQ(editor.GetSelectedElementIndex(), 0);
    EXPECT_EQ(editor.GetActiveElements()[0].type, "game_timer");
    EXPECT_EQ(editor.GetActiveElements()[1].type, "user_text");
    EXPECT_EQ(editor.GetUndoStackSize(), 3u);

    editor.DeleteSelectedElement();
    ASSERT_EQ(editor.GetActiveElements().size(), 1u);
    EXPECT_EQ(editor.GetActiveElements()[0].type, "user_text");
    EXPECT_EQ(editor.GetUndoStackSize(), 4u);

    // Undo delete -> restores game_timer at index 0
    EXPECT_TRUE(editor.Undo());
    ASSERT_EQ(editor.GetActiveElements().size(), 2u);
    EXPECT_EQ(editor.GetActiveElements()[0].type, "game_timer");
    EXPECT_EQ(editor.GetSelectedElementIndex(), 0);

    // Undo move up -> game_timer back at index 1
    EXPECT_TRUE(editor.Undo());
    EXPECT_EQ(editor.GetActiveElements()[0].type, "user_text");
    EXPECT_EQ(editor.GetActiveElements()[1].type, "game_timer");
    EXPECT_EQ(editor.GetSelectedElementIndex(), 1);

    // Undo second add -> only user_text remains
    EXPECT_TRUE(editor.Undo());
    ASSERT_EQ(editor.GetActiveElements().size(), 1u);
    EXPECT_EQ(editor.GetActiveElements()[0].type, "user_text");
    EXPECT_EQ(editor.GetSelectedElementIndex(), 0);

    // Undo first add -> empty
    EXPECT_TRUE(editor.Undo());
    EXPECT_TRUE(editor.GetActiveElements().empty());
    EXPECT_EQ(editor.GetSelectedElementIndex(), -1);
    EXPECT_FALSE(editor.CanUndo());
}

TEST(UIEditorWindowTest, UndoRestoresWindowAndTemplateContextAndCallbacks) {
    UIConfig ui;
    WindowConfig w1{1, "Window 1", {0, 0, 1280, 720}};
    ui.windows = {w1};

    int last_win_cb = -99;
    int last_tmpl_cb = -99;
    UIEditorWindow editor(ui);
    editor.SetCallbacks({
        .on_save_and_back = nullptr,
        .on_active_window_changed = [&](int idx) { last_win_cb = idx; },
        .on_active_template_changed = [&](int id) { last_tmpl_cb = id; }
    });

    // New window + aspect ratio
    ASSERT_TRUE(editor.ConfirmNewWindow("Window 2"));
    EXPECT_EQ(editor.GetActiveWindowIndex(), 1);
    ASSERT_TRUE(editor.SetActiveWindowAspectRatio(4.0f, 3.0f));
    EXPECT_TRUE(ui.windows[1].HasAspectRatio());

    // Create template, add element, then exit template editing
    ASSERT_TRUE(editor.ConfirmNewTemplate("Row Tmpl", "scorecard_row"));
    const int tmpl_id = editor.GetSelectedTemplateId();
    ASSERT_GE(tmpl_id, 1);
    ASSERT_TRUE(editor.ConfirmAddElement("player_name"));
    editor.DoneWithTemplate();
    EXPECT_FALSE(editor.IsEditingTemplate());

    // Undo 1: restores editing template and removes added element
    EXPECT_TRUE(editor.Undo());
    EXPECT_TRUE(editor.IsEditingTemplate());
    EXPECT_EQ(editor.GetSelectedTemplateId(), tmpl_id);
    EXPECT_EQ(last_tmpl_cb, tmpl_id);
    ASSERT_EQ(ui.templates.size(), 1u);
    EXPECT_TRUE(ui.templates[0].elements.empty());

    // Undo 2: removes template and leaves template mode
    EXPECT_TRUE(editor.Undo());
    EXPECT_FALSE(editor.IsEditingTemplate());
    EXPECT_EQ(last_tmpl_cb, -1);
    EXPECT_TRUE(ui.templates.empty());

    // Undo 3: clears window aspect ratio on Window 2
    EXPECT_TRUE(editor.Undo());
    EXPECT_FALSE(ui.windows[1].HasAspectRatio());
    EXPECT_EQ(ui.windows[1].rect[2], 1280);
    EXPECT_EQ(ui.windows[1].rect[3], 720);

    // Undo 4: removes Window 2 and switches back to Window 1
    EXPECT_TRUE(editor.Undo());
    ASSERT_EQ(ui.windows.size(), 1u);
    EXPECT_EQ(editor.GetActiveWindowIndex(), 0);
    EXPECT_EQ(last_win_cb, 0);
}

TEST(UIEditorWindowTest, CoalescesInteractionEditsIntoSingleUndoStep) {
    UIConfig ui;
    SceneConfig s1{1, "Scene 1"};
    WindowConfig w1{1, "Window 1", {0, 0, 1280, 720}, -1, 1};
    ElementConfig el;
    el.type = "user_text";
    el.rect = {0.10f, 0.10f, 0.20f, 0.10f};
    s1.elements.push_back(el);
    ui.scenes = {s1};
    ui.windows = {w1};

    UIEditorWindow editor(ui);
    editor.SetSelectedElementIndex(0);

    // Click without mutation does not push undo entry
    editor.BeginInteractionEdit();
    EXPECT_TRUE(editor.IsInteractionEditActive());
    editor.EndInteractionEdit();
    EXPECT_FALSE(editor.IsInteractionEditActive());
    EXPECT_FALSE(editor.CanUndo());

    // Multi-step drag ends as a single undo entry
    editor.BeginInteractionEdit();
    ui.scenes[0].elements[0].rect[0] = 0.25f;
    ui.scenes[0].elements[0].rect[1] = 0.30f;
    ui.scenes[0].elements[0].rect[0] = 0.45f;
    editor.EndInteractionEdit();

    EXPECT_EQ(editor.GetUndoStackSize(), 1u);
    EXPECT_TRUE(editor.Undo());
    EXPECT_FLOAT_EQ(ui.scenes[0].elements[0].rect[0], 0.10f);
    EXPECT_FLOAT_EQ(ui.scenes[0].elements[0].rect[1], 0.10f);
    EXPECT_FALSE(editor.CanUndo());
}

TEST(UIEditorWindowTest, HandlesCtrlZShortcutWithGuardsAndResetsOnExit) {
    UIConfig ui;
    WindowConfig w1{1, "Window 1", {0, 0, 1280, 720}};
    ui.windows = {w1};

    UIEditorWindow editor(ui);
    ASSERT_TRUE(editor.ConfirmAddElement("game_timer"));
    ASSERT_EQ(editor.GetActiveElements().size(), 1u);

    SDL_Event ctrl_z{};
    ctrl_z.type = SDL_KEYDOWN;
    ctrl_z.key.keysym.sym = SDLK_z;
    ctrl_z.key.keysym.mod = KMOD_LCTRL;
    ctrl_z.key.repeat = 0;

    // Ignored when text input is active or a modal is open
    EXPECT_FALSE(editor.HandleSdlEvent(ctrl_z, true));
    EXPECT_EQ(editor.GetActiveElements().size(), 1u);

    editor.ClickNewWindow();
    EXPECT_TRUE(editor.IsAnyModalOpen());
    EXPECT_FALSE(editor.HandleSdlEvent(ctrl_z, false));
    editor.CancelNewWindow();

    // Ignored for Ctrl+Shift+Z and key repeat
    SDL_Event ctrl_shift_z = ctrl_z;
    ctrl_shift_z.key.keysym.mod = KMOD_LCTRL | KMOD_LSHIFT;
    EXPECT_FALSE(editor.HandleSdlEvent(ctrl_shift_z, false));

    SDL_Event repeated = ctrl_z;
    repeated.key.repeat = 1;
    EXPECT_FALSE(editor.HandleSdlEvent(repeated, false));

    // Valid Ctrl+Z undoes element addition
    EXPECT_TRUE(editor.HandleSdlEvent(ctrl_z, false));
    EXPECT_TRUE(editor.GetActiveElements().empty());
    EXPECT_FALSE(editor.CanUndo());

    // Saving clears undo history
    ASSERT_TRUE(editor.ConfirmAddElement("user_text"));
    EXPECT_TRUE(editor.CanUndo());
    EXPECT_TRUE(editor.SaveAndExit());
    EXPECT_FALSE(editor.CanUndo());
}

TEST(UIEditorWindowTest, RenderImGuiDetectsGlobalPropertyEditForUndo) {
    IMGUI_CHECKVERSION();
    ImGuiContext* ctx = ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(800.0f, 600.0f);

    unsigned char* pixels;
    int width, height;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);

    UIConfig ui;
    WindowConfig w1{1, "Window 1", {0, 0, 1280, 720}};
    ui.windows = {w1};

    UIEditorWindow editor(ui);
    ImGui::NewFrame();
    editor.RenderImGui();
    ImGui::Render();
    EXPECT_FALSE(editor.CanUndo());

    ImGui::NewFrame();
    ui.text_border_alpha = 0.25f;
    editor.RenderImGui();
    ImGui::Render();
    EXPECT_EQ(editor.GetUndoStackSize(), 1u);

    EXPECT_TRUE(editor.Undo());
    EXPECT_FLOAT_EQ(ui.text_border_alpha, 1.0f);

    ImGui::DestroyContext(ctx);
}

TEST(UIEditorWindowTest, PlayerHudTemplateTypeAndDowntimeBarElement) {
    UIConfig ui;
    UIEditorWindow editor(ui);

    EXPECT_TRUE(editor.ConfirmNewTemplate("Player HUD", "player_hud"));
    ASSERT_EQ(ui.templates.size(), 1u);
    EXPECT_EQ(ui.templates[0].type, "player_hud");
    EXPECT_FLOAT_EQ(ui.templates[0].aspect_ratio[0], 16.0f);
    EXPECT_FLOAT_EQ(ui.templates[0].aspect_ratio[1], 9.0f);

    const auto available = editor.GetAvailableElementTypes();
    EXPECT_NE(
        std::find(
            available.begin(), available.end(), "player_hud_downtime_bar"),
        available.end());
    EXPECT_NE(
        std::find(available.begin(), available.end(), "player_hud_border"),
        available.end());
    EXPECT_NE(
        std::find(
            available.begin(), available.end(), "player_hud_player_events"),
        available.end());
    for (const char* expected_type : {
             "user_text",
             "user_image",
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
             "nukes_detonated"}) {
        EXPECT_NE(
            std::find(available.begin(), available.end(), expected_type),
            available.end())
            << "Missing player_hud element type: " << expected_type;
    }

    EXPECT_TRUE(editor.ConfirmAddElement("player_hud_player_events"));
    EXPECT_TRUE(editor.ConfirmAddElement("player_hud_border"));
    ASSERT_EQ(ui.templates[0].elements.size(), 2u);
    EXPECT_EQ(ui.templates[0].elements[0].type, "player_hud_player_events");
    EXPECT_EQ(ui.templates[0].elements[1].type, "player_hud_border");
    EXPECT_FLOAT_EQ(ui.templates[0].elements[1].rect[0], 0.0f);
    EXPECT_FLOAT_EQ(ui.templates[0].elements[1].rect[1], 0.0f);
    EXPECT_FLOAT_EQ(ui.templates[0].elements[1].rect[2], 1.0f);
    EXPECT_FLOAT_EQ(ui.templates[0].elements[1].rect[3], 1.0f);

    EXPECT_TRUE(editor.ConfirmAddElement("player_hud_downtime_bar"));
    ASSERT_EQ(ui.templates[0].elements.size(), 3u);
    const auto& el = ui.templates[0].elements[2];
    EXPECT_EQ(el.type, "player_hud_downtime_bar");
    EXPECT_FLOAT_EQ(el.rect[0], 0.30f);
    EXPECT_FLOAT_EQ(el.rect[1], 0.14f);
    EXPECT_FLOAT_EQ(el.rect[2], 0.40f);
    EXPECT_FLOAT_EQ(el.rect[3], 0.03f);

    // Top-level window context exposes player_hud element
    editor.DoneWithTemplate();
    const auto top_types = editor.GetAvailableElementTypes();
    EXPECT_NE(
        std::find(top_types.begin(), top_types.end(), "player_hud"),
        top_types.end());
    EXPECT_TRUE(editor.ConfirmAddElement("player_hud"));
    ASSERT_NE(editor.GetActiveScene(), nullptr);
    ASSERT_FALSE(editor.GetActiveScene()->elements.empty());
    const auto& top_hud = editor.GetActiveScene()->elements.back();
    EXPECT_EQ(top_hud.type, "player_hud");
    EXPECT_FLOAT_EQ(top_hud.rect[0], 0.0f);
    EXPECT_FLOAT_EQ(top_hud.rect[1], 0.0f);
    EXPECT_FLOAT_EQ(top_hud.rect[2], 1.0f);
    EXPECT_FLOAT_EQ(top_hud.rect[3], 1.0f);
}

TEST(UIEditorWindowTest, CreateAndAssignScenesWithUndo) {
    UIConfig ui;
    UIEditorWindow editor(ui);
    ASSERT_EQ(ui.scenes.size(), 1u);
    ASSERT_EQ(ui.windows.size(), 1u);
    EXPECT_EQ(ui.windows[0].scene_id, ui.scenes[0].id);
    EXPECT_EQ(editor.GetActiveSceneId(), ui.scenes[0].id);

    editor.ClickNewScene();
    EXPECT_TRUE(editor.IsNewSceneModalOpen());
    EXPECT_FALSE(editor.ConfirmNewScene(""));
    EXPECT_TRUE(editor.ConfirmNewScene("Intermission Scene"));
    EXPECT_FALSE(editor.IsNewSceneModalOpen());
    ASSERT_EQ(ui.scenes.size(), 2u);
    const int intermission_id = ui.scenes[1].id;
    EXPECT_EQ(editor.GetActiveSceneId(), intermission_id);

    // Adding an element adds to the active scene
    EXPECT_TRUE(editor.ConfirmAddElement("user_text"));
    ASSERT_EQ(ui.scenes[1].elements.size(), 1u);
    EXPECT_TRUE(ui.scenes[0].elements.empty());

    // Assign the new scene to the active window
    EXPECT_TRUE(editor.SetActiveWindowScene(intermission_id));
    EXPECT_EQ(ui.windows[0].scene_id, intermission_id);

    // Undo restores window's previous scene assignment
    EXPECT_TRUE(editor.Undo());
    EXPECT_EQ(ui.windows[0].scene_id, ui.scenes[0].id);
}

TEST(UIEditorWindowTest, EligibleScenesCheckboxesAndUndo) {
    UIConfig ui;
    UIEditorWindow editor(ui);
    ASSERT_EQ(ui.scenes.size(), 1u);
    ASSERT_EQ(ui.windows.size(), 1u);
    const int scene1_id = ui.scenes[0].id;
    EXPECT_TRUE(editor.IsSceneEligibleForActiveWindow(scene1_id));

    // Cannot uncheck the sole remaining eligible scene on the window.
    EXPECT_FALSE(editor.SetSceneEligibleForActiveWindow(scene1_id, false));
    EXPECT_TRUE(editor.IsSceneEligibleForActiveWindow(scene1_id));

    // Create a second scene; initially it is not eligible for window 0.
    editor.ClickNewScene();
    ASSERT_TRUE(editor.ConfirmNewScene("Replay Scene"));
    ASSERT_EQ(ui.scenes.size(), 2u);
    const int scene2_id = ui.scenes[1].id;
    EXPECT_FALSE(editor.IsSceneEligibleForActiveWindow(scene2_id));

    // Mark scene2 as eligible and verify idempotency / unknown ID guard.
    EXPECT_TRUE(editor.SetSceneEligibleForActiveWindow(scene2_id, true));
    EXPECT_TRUE(editor.IsSceneEligibleForActiveWindow(scene2_id));
    EXPECT_FALSE(editor.SetSceneEligibleForActiveWindow(999, true));

    // Unchecking the currently shown scene switches win->scene_id to scene2.
    EXPECT_EQ(ui.windows[0].scene_id, scene1_id);
    EXPECT_TRUE(editor.SetSceneEligibleForActiveWindow(scene1_id, false));
    EXPECT_FALSE(editor.IsSceneEligibleForActiveWindow(scene1_id));
    EXPECT_TRUE(editor.IsSceneEligibleForActiveWindow(scene2_id));
    EXPECT_EQ(ui.windows[0].scene_id, scene2_id);

    // Undo restores scene1 eligibility and active window scene.
    EXPECT_TRUE(editor.Undo());
    EXPECT_TRUE(editor.IsSceneEligibleForActiveWindow(scene1_id));
    EXPECT_TRUE(editor.IsSceneEligibleForActiveWindow(scene2_id));
    EXPECT_EQ(ui.windows[0].scene_id, scene1_id);
}

TEST(UIEditorWindowTest, MultiSelectionToggleReorderDeleteAndUndo) {
    UIConfig ui;
    UIEditorWindow editor(ui);

    ASSERT_TRUE(editor.ConfirmAddElement("user_text"));
    ASSERT_TRUE(editor.ConfirmAddElement("game_timer"));
    ASSERT_TRUE(editor.ConfirmAddElement("team_name"));
    ASSERT_EQ(editor.GetActiveElements().size(), 3u);

    // Select element 0, then Ctrl+click (toggle) element 2
    editor.SetSelectedElementIndex(0);
    editor.ToggleElementSelection(2);
    EXPECT_TRUE(editor.HasMultiSelection());
    EXPECT_EQ(editor.GetSelectedElementIndices(), (std::vector<int>{0, 2}));
    EXPECT_EQ(editor.GetSelectedElementIndex(), 2);
    EXPECT_TRUE(editor.IsElementSelected(0));
    EXPECT_FALSE(editor.IsElementSelected(1));
    EXPECT_TRUE(editor.IsElementSelected(2));

    // Toggle element 0 off -> only element 2 remains selected
    editor.ToggleElementSelection(0);
    EXPECT_FALSE(editor.HasMultiSelection());
    EXPECT_EQ(editor.GetSelectedElementIndices(), (std::vector<int>{2}));
    EXPECT_EQ(editor.GetSelectedElementIndex(), 2);

    // Multi-select elements 1 and 2, move them up together
    editor.SetSelectedElementIndices({2, 1}, 1);
    EXPECT_EQ(editor.GetSelectedElementIndices(), (std::vector<int>{1, 2}));
    EXPECT_EQ(editor.GetSelectedElementIndex(), 1);
    editor.MoveSelectedElementUp();
    EXPECT_EQ(editor.GetSelectedElementIndices(), (std::vector<int>{0, 1}));
    EXPECT_EQ(editor.GetSelectedElementIndex(), 0);
    EXPECT_EQ(editor.GetActiveElements()[0].type, "game_timer");
    EXPECT_EQ(editor.GetActiveElements()[1].type, "team_name");
    EXPECT_EQ(editor.GetActiveElements()[2].type, "user_text");

    // Move them back down
    editor.MoveSelectedElementDown();
    EXPECT_EQ(editor.GetSelectedElementIndices(), (std::vector<int>{1, 2}));
    EXPECT_EQ(editor.GetActiveElements()[0].type, "user_text");
    EXPECT_EQ(editor.GetActiveElements()[1].type, "game_timer");
    EXPECT_EQ(editor.GetActiveElements()[2].type, "team_name");

    // Delete both selected elements at once
    editor.DeleteSelectedElement();
    ASSERT_EQ(editor.GetActiveElements().size(), 1u);
    EXPECT_EQ(editor.GetActiveElements()[0].type, "user_text");

    // Undo restores both elements and their multi-selection
    EXPECT_TRUE(editor.Undo());
    ASSERT_EQ(editor.GetActiveElements().size(), 3u);
    EXPECT_EQ(editor.GetSelectedElementIndices(), (std::vector<int>{1, 2}));
}

TEST(UIEditorWindowTest, GroupElementsSupportNestedAddMoveDeleteAndRender) {
    UIConfig cfg;
    WindowConfig win;
    win.id = 1;
    win.title = "Main";
    cfg.windows.push_back(win);

    UIEditorWindow editor(cfg, "");
    const auto avail = editor.GetAvailableElementTypes();
    EXPECT_NE(std::find(avail.begin(), avail.end(), "group"), avail.end());

    // Add group (flat 0) and top-level text (flat 1)
    ASSERT_TRUE(editor.ConfirmAddElement("group"));
    EXPECT_EQ(editor.GetSelectedElementIndex(), 0);
    editor.GetSelectedElement()->rect = {0.20f, 0.10f, 0.40f, 0.30f};

    ASSERT_TRUE(editor.ConfirmAddElement("user_text"));
    EXPECT_EQ(editor.GetSelectedElementIndex(), 1);
    editor.GetSelectedElement()->rect = {0.25f, 0.15f, 0.20f, 0.08f};

    // Move top-level text (flat 1) into group (flat 0), preserving screen position
    ASSERT_TRUE(editor.MoveElementToGroup(1, 0));
    EXPECT_EQ(editor.GetActiveElements().size(), 1u);
    ASSERT_EQ(editor.GetActiveElements()[0].elements.size(), 1u);
    EXPECT_EQ(editor.GetSelectedElementIndex(), 1);
    EXPECT_NEAR(editor.GetActiveElements()[0].elements[0].rect[0], 0.05f, 1e-5f);
    EXPECT_NEAR(editor.GetActiveElements()[0].elements[0].rect[1], 0.05f, 1e-5f);

    // Add a second child directly into group (flat 0)
    ASSERT_TRUE(editor.ConfirmAddElement("game_timer", 0));
    EXPECT_EQ(editor.GetSelectedElementIndex(), 2);
    ASSERT_EQ(editor.GetActiveElements()[0].elements.size(), 2u);

    // Move second child up within the group
    editor.MoveSelectedElementUp();
    EXPECT_EQ(editor.GetSelectedElementIndex(), 1);
    EXPECT_EQ(editor.GetActiveElements()[0].elements[0].type, "game_timer");
    EXPECT_EQ(editor.GetActiveElements()[0].elements[1].type, "user_text");

    // Deleting child removes only that child from group
    editor.DeleteSelectedElement();
    ASSERT_EQ(editor.GetActiveElements()[0].elements.size(), 1u);
    EXPECT_EQ(editor.GetActiveElements()[0].elements[0].type, "user_text");

    // Undo restores deleted child
    EXPECT_TRUE(editor.Undo());
    ASSERT_EQ(editor.GetActiveElements()[0].elements.size(), 2u);

    // Move child back out to top-level
    ASSERT_TRUE(editor.MoveElementToGroup(1, -1));
    EXPECT_EQ(editor.GetActiveElements().size(), 2u);
    EXPECT_EQ(editor.GetActiveElements()[0].elements.size(), 1u);

    // Cannot move group into itself or its own descendant
    EXPECT_FALSE(editor.MoveElementToGroup(0, 0));
}

TEST(UIEditorWindowTest, ArrowKeyNavigationInElementsListUpdatesSelection) {
    IMGUI_CHECKVERSION();
    ImGuiContext* ctx = ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.DisplaySize = ImVec2(1000.0f, 1600.0f);

    unsigned char* pixels;
    int width, height;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);

    UIConfig ui;
    SceneConfig scene;
    scene.id = 1;
    scene.name = "Main";
    ElementConfig el0;
    el0.type = "user_text";
    el0.text = "First";
    ElementConfig el1;
    el1.type = "game_timer";
    scene.elements = {el0, el1};
    ui.scenes.push_back(scene);

    WindowConfig win;
    win.id = 1;
    win.title = "Main";
    win.scene_id = 1;
    ui.windows.push_back(win);

    UIEditorWindow editor(ui, "");

    // Frame 1: Render initial UI
    io.DeltaTime = 1.0f / 60.0f;
    ImGui::NewFrame();
    editor.RenderImGui();
    ImGui::Render();

    // Find the last child window of "UI Editor Control" (the elements list box)
    ImGuiWindow* list_win = nullptr;
    for (ImGuiWindow* w : GImGui->Windows) {
        if (w && w->Name &&
            std::string(w->Name).find("UI Editor Control/") == 0) {
            list_win = w;
        }
    }
    ASSERT_NE(list_win, nullptr);

    // Frame 2: Click item 0 inside the elements list box to focus & select it.
    const ImVec2 item0_pos(list_win->Pos.x + 20.0f, list_win->Pos.y + 10.0f);
    io.AddMousePosEvent(item0_pos.x, item0_pos.y);
    io.AddMouseButtonEvent(0, true);
    ImGui::NewFrame();
    editor.RenderImGui();
    ImGui::Render();
    io.AddMouseButtonEvent(0, false);
    ImGui::NewFrame();
    editor.RenderImGui();
    ImGui::Render();
    ASSERT_EQ(editor.GetSelectedElementIndex(), 0);

    // Frame 3-4: Press DownArrow to move focus to item 1
    io.AddKeyEvent(ImGuiKey_DownArrow, true);
    ImGui::NewFrame();
    editor.RenderImGui();
    ImGui::Render();
    io.AddKeyEvent(ImGuiKey_DownArrow, false);
    ImGui::NewFrame();
    editor.RenderImGui();
    ImGui::Render();
    EXPECT_EQ(editor.GetSelectedElementIndex(), 1);

    // Frame 5-6: Press UpArrow to move focus back to item 0
    io.AddKeyEvent(ImGuiKey_UpArrow, true);
    ImGui::NewFrame();
    editor.RenderImGui();
    ImGui::Render();
    io.AddKeyEvent(ImGuiKey_UpArrow, false);
    ImGui::NewFrame();
    editor.RenderImGui();
    ImGui::Render();
    EXPECT_EQ(editor.GetSelectedElementIndex(), 0);

    ImGui::DestroyContext(ctx);
}

TEST(UIEditorWindowTest, WindowSpoutSupportAndSourceNameWithUndo) {
    UIConfig ui;
    UIEditorWindow editor(ui);
    ASSERT_EQ(ui.windows.size(), 1u);
    EXPECT_EQ(ui.windows[0].spout_support, SpoutSupport::kNone);
    EXPECT_TRUE(ui.windows[0].spout_source_name.empty());

    EXPECT_TRUE(editor.SetActiveWindowSpoutSupport(SpoutSupport::kTransparent));
    EXPECT_EQ(ui.windows[0].spout_support, SpoutSupport::kTransparent);

    EXPECT_TRUE(editor.SetActiveWindowSpoutSourceName("Overlay_Spout"));
    EXPECT_EQ(ui.windows[0].spout_source_name, "Overlay_Spout");

    ui.windows[0].spout_enabled = true;
    EXPECT_TRUE(editor.SetActiveWindowSpoutSupport(SpoutSupport::kNone));
    EXPECT_EQ(ui.windows[0].spout_support, SpoutSupport::kNone);
    EXPECT_FALSE(ui.windows[0].spout_enabled);

    EXPECT_TRUE(editor.Undo());
    EXPECT_EQ(ui.windows[0].spout_support, SpoutSupport::kTransparent);
    EXPECT_EQ(ui.windows[0].spout_source_name, "Overlay_Spout");
}
