#include <gtest/gtest.h>
#include "live_renderer/windows/ui_editor_interaction.hpp"

using namespace live_renderer;

class UIEditorInteractionTest : public ::testing::Test {
protected:
    void SetUp() override {
        elements_.clear();

        // Element 0: top-left region [100, 100, 200, 200] in 1000x1000 window
        ElementConfig el0;
        el0.type = "user_text";
        el0.rect = {0.10f, 0.10f, 0.20f, 0.20f};
        el0.z_position = 1;
        elements_.push_back(el0);

        // Element 1: region [800, 450, 480, 180] in 1000x900 window
        ElementConfig el1;
        el1.type = "game_timer";
        el1.rect = {0.50f, 0.50f, 0.30f, 0.20f};
        el1.z_position = 2;
        elements_.push_back(el1);
    }

    std::vector<ElementConfig> elements_;
    // Non-16:9 window: 1000x900. Height 900 -> unit_w = 900*16/9 = 1600.
    const int win_w_ = 1000;
    const int win_h_ = 900;
};

TEST_F(UIEditorInteractionTest, SelectsElementOnClickWhenNoneSelected) {
    UIEditorInteraction interaction;
    int selected_index = -1;

    // Element 0: [160, 90, 320, 180]. Click inside at (200, 150)
    bool handled = interaction.HandleMouseDown(
        200, 150, win_w_, win_h_, elements_, selected_index);

    EXPECT_TRUE(handled);
    EXPECT_EQ(selected_index, 0);
    EXPECT_EQ(interaction.GetDragMode(), DragMode::Move);
}

TEST_F(UIEditorInteractionTest, DoesNotSwitchSelectionWhenClickingAlreadySelectedElement) {
    UIEditorInteraction interaction;

    // Add overlapping element 2 with higher Z over element 0
    // el2 is {0.15, 0.15, 0.20, 0.20} -> [240, 135, 320, 180]
    ElementConfig el2;
    el2.type = "player_name";
    el2.rect = {0.15f, 0.15f, 0.20f, 0.20f};
    el2.z_position = 10;
    elements_.push_back(el2);

    // Element 0 is currently selected
    int selected_index = 0;

    // Click at (260, 160) which is inside BOTH element 0 and element 2
    bool handled = interaction.HandleMouseDown(
        260, 160, win_w_, win_h_, elements_, selected_index);

    EXPECT_TRUE(handled);
    // Should NOT switch to element 2 because element 0 was already selected at that position
    EXPECT_EQ(selected_index, 0);
    EXPECT_EQ(interaction.GetDragMode(), DragMode::Move);
}

TEST_F(UIEditorInteractionTest, SwitchesSelectionWhenClickingOutsideSelectedElement) {
    UIEditorInteraction interaction;
    int selected_index = 0;

    // Element 1 is {0.50, 0.50, 0.30, 0.20} -> [800, 450, 480, 180]
    // Click inside element 1 at (850, 500), which is outside element 0
    bool handled = interaction.HandleMouseDown(
        850, 500, win_w_, win_h_, elements_, selected_index);

    EXPECT_TRUE(handled);
    EXPECT_EQ(selected_index, 1);
    EXPECT_EQ(interaction.GetDragMode(), DragMode::Move);
}

TEST_F(UIEditorInteractionTest, DragsToMoveElement) {
    UIEditorInteraction interaction;
    int selected_index = 0;

    // Mouse down on element 0 at (200, 150)
    interaction.HandleMouseDown(
        200, 150, win_w_, win_h_, elements_, selected_index);

    // Drag by (+160px, +90px) to (360, 240)
    bool moved = interaction.HandleMouseMove(
        360, 240, win_w_, win_h_, elements_, selected_index);

    EXPECT_TRUE(moved);
    // Element 0 initial rect was {0.10, 0.10, 0.20, 0.20} -> should now be {0.20, 0.20, 0.20, 0.20}
    EXPECT_NEAR(elements_[0].rect[0], 0.20f, 0.001f);
    EXPECT_NEAR(elements_[0].rect[1], 0.20f, 0.001f);
    EXPECT_NEAR(elements_[0].rect[2], 0.20f, 0.001f);
    EXPECT_NEAR(elements_[0].rect[3], 0.20f, 0.001f);

    // Mouse up concludes drag
    interaction.HandleMouseUp(360, 240);
    EXPECT_EQ(interaction.GetDragMode(), DragMode::None);
}

TEST_F(UIEditorInteractionTest, DragsBottomRightCornerToResize) {
    UIEditorInteraction interaction;
    int selected_index = 0;

    // Element 0 bounds are [160, 90, 320, 180], so bottom-right corner is at (480, 270)
    // Click within resize handle margin (e.g. at 478, 268)
    bool handled = interaction.HandleMouseDown(
        478, 268, win_w_, win_h_, elements_, selected_index);

    EXPECT_TRUE(handled);
    EXPECT_EQ(selected_index, 0);
    EXPECT_EQ(interaction.GetDragMode(), DragMode::Resize);

    // Drag corner from (480, 270) to (640, 360)
    bool resized = interaction.HandleMouseMove(
        640, 360, win_w_, win_h_, elements_, selected_index);

    EXPECT_TRUE(resized);
    // Top-left stays at {0.10, 0.10}
    EXPECT_NEAR(elements_[0].rect[0], 0.10f, 0.001f);
    EXPECT_NEAR(elements_[0].rect[1], 0.10f, 0.001f);
    // New width = (640 - 160) / 1600 = 0.30f, height = (360 - 90) / 900 = 0.30f
    EXPECT_NEAR(elements_[0].rect[2], 0.30f, 0.001f);
    EXPECT_NEAR(elements_[0].rect[3], 0.30f, 0.001f);

    interaction.HandleMouseUp(640, 360);
    EXPECT_EQ(interaction.GetDragMode(), DragMode::None);
}

TEST_F(UIEditorInteractionTest, SelectsTopmostElementWhenOverlapping) {
    // Add two overlapping elements at the same position with different Z
    elements_.clear();

    ElementConfig bottom_el;
    bottom_el.type = "bottom";
    bottom_el.rect = {0.1f, 0.1f, 0.3f, 0.3f};
    bottom_el.z_position = 1;
    elements_.push_back(bottom_el);

    ElementConfig top_el;
    top_el.type = "top";
    top_el.rect = {0.1f, 0.1f, 0.3f, 0.3f};
    top_el.z_position = 10;
    elements_.push_back(top_el);

    UIEditorInteraction interaction;
    int selected_index = -1;

    // Bounds are [160, 90, 480, 270]. Click at (200, 150)
    interaction.HandleMouseDown(
        200, 150, win_w_, win_h_, elements_, selected_index);

    // Should select top_el (index 1) because of higher Z
    EXPECT_EQ(selected_index, 1);
}

TEST_F(UIEditorInteractionTest, HandleSdlEventDispatchesCorrectly) {
    UIEditorInteraction interaction;
    int selected_index = -1;

    // 1. Mouse down event inside element 0 [160, 90, 320, 180]
    SDL_Event down_event;
    down_event.type = SDL_MOUSEBUTTONDOWN;
    down_event.button.button = SDL_BUTTON_LEFT;
    down_event.button.x = 200;
    down_event.button.y = 150;

    EXPECT_TRUE(interaction.HandleSdlEvent(
        down_event, win_w_, win_h_, elements_, selected_index));
    EXPECT_EQ(selected_index, 0);

    // 2. Mouse motion event
    SDL_Event motion_event;
    motion_event.type = SDL_MOUSEMOTION;
    motion_event.motion.state = SDL_BUTTON_LMASK;
    motion_event.motion.x = 220;
    motion_event.motion.y = 170;

    EXPECT_TRUE(interaction.HandleSdlEvent(
        motion_event, win_w_, win_h_, elements_, selected_index));

    // 3. Mouse up event
    SDL_Event up_event;
    up_event.type = SDL_MOUSEBUTTONUP;
    up_event.button.button = SDL_BUTTON_LEFT;
    up_event.button.x = 220;
    up_event.button.y = 170;

    EXPECT_TRUE(interaction.HandleSdlEvent(
        up_event, win_w_, win_h_, elements_, selected_index));
    EXPECT_EQ(interaction.GetDragMode(), DragMode::None);
}

TEST_F(UIEditorInteractionTest, SelectsElementInMarginArea) {
    UIEditorInteraction interaction;
    int selected_index = -1;

    // Base rect [0.10, 0.10, 0.20, 0.20] -> [160, 90, 320, 180]
    // Margin left 0.05 * 1600 = 80px -> extents start at x=80
    // Margin up 0.05 * 900 = 45px -> extents start at y=45
    elements_[0].margin.left = 0.05f;
    elements_[0].margin.up = 0.05f;

    // Click at (100, 60): outside content rect [160, 90], but inside margin
    bool handled = interaction.HandleMouseDown(
        100, 60, win_w_, win_h_, elements_, selected_index);

    EXPECT_TRUE(handled);
    EXPECT_EQ(selected_index, 0);
}

TEST_F(UIEditorInteractionTest, AllowsOutOfBoundsMoveAndResize) {
    UIEditorInteraction interaction;
    int selected_index = 0;

    // Element 0 starts at [160, 90, 320, 180] in 1000x900 (unit_w=1600, unit_h=900)
    // Grab at (200, 150) -> drag offset (40, 60)
    ASSERT_TRUE(interaction.HandleMouseDown(
        200, 150, win_w_, win_h_, elements_, selected_index));

    // Drag to (-120, -30) -> top-left at (-160, -90) => rel (-0.10, -0.10)
    ASSERT_TRUE(interaction.HandleMouseMove(
        -120, -30, win_w_, win_h_, elements_, selected_index));
    EXPECT_NEAR(elements_[0].rect[0], -0.10f, 0.001f);
    EXPECT_NEAR(elements_[0].rect[1], -0.10f, 0.001f);

    // Drag past bottom-right to (1800, 960) -> top-left at (1760, 900) => rel (1.10, 1.00)
    ASSERT_TRUE(interaction.HandleMouseMove(
        1800, 960, win_w_, win_h_, elements_, selected_index));
    EXPECT_NEAR(elements_[0].rect[0], 1.10f, 0.001f);
    EXPECT_NEAR(elements_[0].rect[1], 1.00f, 0.001f);
    interaction.HandleMouseUp(1800, 960);

    // Reset element 0 to [0.5, 0.5, 0.2, 0.2] -> [800, 450, 320, 180]
    elements_[0].rect = {0.5f, 0.5f, 0.2f, 0.2f};
    // Grab bottom-right corner (1120, 630) and resize past bottom-right (1920, 1080)
    ASSERT_TRUE(interaction.HandleMouseDown(
        1118, 628, win_w_, win_h_, elements_, selected_index));
    ASSERT_EQ(interaction.GetDragMode(), DragMode::Resize);
    ASSERT_TRUE(interaction.HandleMouseMove(
        1920, 1080, win_w_, win_h_, elements_, selected_index));
    // width = (1920 - 800)/1600 = 0.70, height = (1080 - 450)/900 = 0.70 (total y+h = 1.20 > 1.0)
    EXPECT_NEAR(elements_[0].rect[2], 0.70f, 0.001f);
    EXPECT_NEAR(elements_[0].rect[3], 0.70f, 0.001f);
    interaction.HandleMouseUp(1920, 1080);
}

TEST_F(UIEditorInteractionTest, DragsAllMultiSelectedElementsBySameOffset) {
    UIEditorInteraction interaction;
    std::vector<int> selected_indices = {0, 1};
    int primary_index = 1;

    // Click inside element 0 at (200, 150) while both 0 and 1 are selected
    ASSERT_TRUE(interaction.HandleMouseDown(
        200, 150, win_w_, win_h_, elements_, selected_indices, primary_index));
    EXPECT_EQ(interaction.GetDragMode(), DragMode::Move);
    EXPECT_EQ(selected_indices, (std::vector<int>{0, 1}));

    // Drag by (+160px, +90px) -> (+0.10, +0.10) in 1600x900 unit space
    ASSERT_TRUE(interaction.HandleMouseMove(
        360, 240, win_w_, win_h_, elements_, selected_indices, primary_index));

    // Both elements moved by (+0.10, +0.10)
    EXPECT_NEAR(elements_[0].rect[0], 0.20f, 0.001f);
    EXPECT_NEAR(elements_[0].rect[1], 0.20f, 0.001f);
    EXPECT_NEAR(elements_[1].rect[0], 0.60f, 0.001f);
    EXPECT_NEAR(elements_[1].rect[1], 0.60f, 0.001f);

    // Sizes remain unchanged
    EXPECT_NEAR(elements_[0].rect[2], 0.20f, 0.001f);
    EXPECT_NEAR(elements_[0].rect[3], 0.20f, 0.001f);
    EXPECT_NEAR(elements_[1].rect[2], 0.30f, 0.001f);
    EXPECT_NEAR(elements_[1].rect[3], 0.20f, 0.001f);

    interaction.HandleMouseUp(360, 240);
    EXPECT_EQ(interaction.GetDragMode(), DragMode::None);
}

TEST_F(UIEditorInteractionTest, MultiSelectionDoesNotResizeAndCollapsesOnOutsideClick) {
    UIEditorInteraction interaction;
    // Add element 2 outside elements 0 and 1
    ElementConfig el2;
    el2.type = "team_name";
    el2.rect = {0.02f, 0.70f, 0.15f, 0.10f};
    elements_.push_back(el2);

    std::vector<int> selected_indices = {0, 1};
    int primary_index = 0;

    // Clicking bottom-right corner of element 0 (478, 268) during multi-select
    // should start Move (not Resize) and keep multi-selection intact.
    ASSERT_TRUE(interaction.HandleMouseDown(
        478, 268, win_w_, win_h_, elements_, selected_indices, primary_index));
    EXPECT_EQ(interaction.GetDragMode(), DragMode::Move);
    EXPECT_EQ(selected_indices, (std::vector<int>{0, 1}));
    interaction.HandleMouseUp(478, 268);

    // Clicking inside unselected element 2 at (50, 650) collapses selection to {2}
    ASSERT_TRUE(interaction.HandleMouseDown(
        50, 650, win_w_, win_h_, elements_, selected_indices, primary_index));
    EXPECT_EQ(selected_indices, (std::vector<int>{2}));
    EXPECT_EQ(primary_index, 2);
}

TEST_F(UIEditorInteractionTest, HitTestsAndDragsChildElementInsideGroup) {
    UIEditorInteraction interaction;

    ElementConfig group;
    group.type = "group";
    group.rect = {0.20f, 0.20f, 0.50f, 0.50f};

    ElementConfig child;
    child.type = "user_text";
    // Relative to group: abs = (0.30, 0.30), size = (0.20, 0.10)
    // With win_h_ = 900 -> unit_w = 1600: x = 480, y = 270, w = 320, h = 90
    child.rect = {0.10f, 0.10f, 0.20f, 0.10f};
    group.elements.push_back(child);

    std::vector<ElementConfig> tree = {group};
    std::vector<int> selected_indices;
    int primary_index = -1;

    // Click inside child at (500, 300) -> selects flat index 1 (the child)
    ASSERT_TRUE(interaction.HandleMouseDown(
        500, 300, win_w_, win_h_, tree, selected_indices, primary_index));
    EXPECT_EQ(selected_indices, (std::vector<int>{1}));
    EXPECT_EQ(primary_index, 1);

    // Drag right by 160px (0.10) and down by 90px (0.10)
    ASSERT_TRUE(interaction.HandleMouseMove(
        660, 390, win_w_, win_h_, tree, selected_indices, primary_index));
    interaction.HandleMouseUp(660, 390);

    // Group stays at (0.20, 0.20), child relative rect updates to (0.20, 0.20)
    EXPECT_NEAR(tree[0].rect[0], 0.20f, 1e-4f);
    EXPECT_NEAR(tree[0].rect[1], 0.20f, 1e-4f);
    EXPECT_NEAR(tree[0].elements[0].rect[0], 0.20f, 1e-4f);
    EXPECT_NEAR(tree[0].elements[0].rect[1], 0.20f, 1e-4f);

    // Dragging group + child together moves group once without double-moving child
    // Group starts at (320, 180) in 1600x900
    selected_indices = {0, 1};
    primary_index = 0;
    ASSERT_TRUE(interaction.HandleMouseDown(
        340, 200, win_w_, win_h_, tree, selected_indices, primary_index));
    ASSERT_TRUE(interaction.HandleMouseMove(
        500, 290, win_w_, win_h_, tree, selected_indices, primary_index));
    interaction.HandleMouseUp(500, 290);

    EXPECT_NEAR(tree[0].rect[0], 0.30f, 1e-4f);
    EXPECT_NEAR(tree[0].rect[1], 0.30f, 1e-4f);
    EXPECT_NEAR(tree[0].elements[0].rect[0], 0.20f, 1e-4f);
    EXPECT_NEAR(tree[0].elements[0].rect[1], 0.20f, 1e-4f);
}


