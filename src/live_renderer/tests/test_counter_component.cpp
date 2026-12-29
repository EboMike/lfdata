#include <gtest/gtest.h>
#include <cmath>
#include "live_renderer/components/counter_component.hpp"
#include "live_renderer/render/font_renderer.hpp"

using namespace live_renderer;

TEST(CounterComponentTest, IdentifiesBoundedNumericElements) {
    EXPECT_TRUE(CounterComponent::IsBoundedNumericElement("player_lives"));
    EXPECT_TRUE(CounterComponent::IsBoundedNumericElement("player_ammo"));
    EXPECT_TRUE(CounterComponent::IsBoundedNumericElement("player_missiles"));
    EXPECT_TRUE(CounterComponent::IsBoundedNumericElement("player_hitpoints"));
    EXPECT_TRUE(
        CounterComponent::IsBoundedNumericElement("player_special_points"));

    EXPECT_FALSE(CounterComponent::IsBoundedNumericElement("player_score"));
    EXPECT_FALSE(CounterComponent::IsBoundedNumericElement("player_name"));
    EXPECT_FALSE(CounterComponent::IsBoundedNumericElement("player_role"));
    EXPECT_FALSE(CounterComponent::IsBoundedNumericElement("user_text"));
}

TEST(CounterComponentTest, ParsesRenderModeCaseInsensitively) {
    EXPECT_EQ(
        CounterComponent::ParseRenderMode("number"),
        CounterRenderMode::Number);
    EXPECT_EQ(
        CounterComponent::ParseRenderMode(""),
        CounterRenderMode::Number);
    EXPECT_EQ(
        CounterComponent::ParseRenderMode("circle"),
        CounterRenderMode::Circle);
    EXPECT_EQ(
        CounterComponent::ParseRenderMode("Circle"),
        CounterRenderMode::Circle);

    ElementConfig el;
    EXPECT_FALSE(CounterComponent::IsCircleMode(el));
    el.render_mode = "circle";
    EXPECT_TRUE(CounterComponent::IsCircleMode(el));
}

TEST(CounterComponentTest, ResolvesRoleMaxValuesAndIntervals) {
    PlayerSnapshot commander;
    commander.role = "Commander";
    commander.lives = 15;
    commander.shots = 30;
    commander.missiles = 3;
    commander.hitpoints = 2;
    commander.special_points = 40;

    auto lives = CounterComponent::ResolveCounterSpec("player_lives", commander);
    EXPECT_TRUE(lives.applicable);
    EXPECT_EQ(lives.current, 15);
    EXPECT_EQ(lives.max, 30);
    EXPECT_EQ(lives.indicator_interval, 0);
    EXPECT_EQ(lives.icon_asset, "assets/lives.png");
    EXPECT_FALSE(lives.always_green);

    auto ammo = CounterComponent::ResolveCounterSpec("player_ammo", commander);
    EXPECT_TRUE(ammo.applicable);
    EXPECT_EQ(ammo.max, 60);
    EXPECT_EQ(ammo.indicator_interval, 0);
    EXPECT_EQ(ammo.icon_asset, "assets/shots.png");

    auto missiles =
        CounterComponent::ResolveCounterSpec("player_missiles", commander);
    EXPECT_TRUE(missiles.applicable);
    EXPECT_EQ(missiles.max, 5);
    EXPECT_EQ(missiles.indicator_interval, 1);
    EXPECT_EQ(missiles.icon_asset, "assets/missiles.png");

    auto hp =
        CounterComponent::ResolveCounterSpec("player_hitpoints", commander);
    EXPECT_TRUE(hp.applicable);
    EXPECT_EQ(hp.max, 3);
    EXPECT_EQ(hp.indicator_interval, 1);
    EXPECT_EQ(hp.icon_asset, "assets/shields.png");

    auto sp = CounterComponent::ResolveCounterSpec(
        "player_special_points", commander);
    EXPECT_TRUE(sp.applicable);
    EXPECT_EQ(sp.max, 99);
    EXPECT_EQ(sp.indicator_interval, 20);
    EXPECT_EQ(sp.icon_asset, "assets/sp.png");
    EXPECT_TRUE(sp.always_green);

    PlayerSnapshot heavy;
    heavy.role = "heavy";
    EXPECT_EQ(CounterComponent::ResolveCounterSpec("player_lives", heavy).max, 20);
    EXPECT_EQ(CounterComponent::ResolveCounterSpec("player_ammo", heavy).max, 40);
    EXPECT_EQ(CounterComponent::ResolveCounterSpec("player_missiles", heavy).max, 5);
    EXPECT_EQ(CounterComponent::ResolveCounterSpec("player_hitpoints", heavy).max, 3);
    EXPECT_EQ(
        CounterComponent::ResolveCounterSpec("player_special_points", heavy)
            .indicator_interval,
        0);

    PlayerSnapshot scout;
    scout.role = "scout";
    EXPECT_EQ(CounterComponent::ResolveCounterSpec("player_lives", scout).max, 30);
    EXPECT_EQ(CounterComponent::ResolveCounterSpec("player_ammo", scout).max, 60);
    EXPECT_FALSE(
        CounterComponent::ResolveCounterSpec("player_missiles", scout)
            .applicable);
    EXPECT_FALSE(
        CounterComponent::ResolveCounterSpec("player_hitpoints", scout)
            .applicable);
    EXPECT_EQ(CounterComponent::ResolveCounterSpec("player_hitpoints", scout).max, 1);
    EXPECT_EQ(
        CounterComponent::ResolveCounterSpec("player_special_points", scout)
            .indicator_interval,
        15);

    PlayerSnapshot medic;
    medic.role = "medic";
    EXPECT_EQ(CounterComponent::ResolveCounterSpec("player_lives", medic).max, 20);
    EXPECT_EQ(CounterComponent::ResolveCounterSpec("player_ammo", medic).max, 30);
    EXPECT_EQ(
        CounterComponent::ResolveCounterSpec("player_special_points", medic)
            .indicator_interval,
        10);

    PlayerSnapshot ammo_role;
    ammo_role.role = "ammo";
    EXPECT_FALSE(
        CounterComponent::ResolveCounterSpec("player_ammo", ammo_role)
            .applicable);
    EXPECT_EQ(
        CounterComponent::ResolveCounterSpec("player_special_points", ammo_role)
            .indicator_interval,
        15);
}

TEST(CounterComponentTest, ComputesColorSchema) {
    EXPECT_EQ(
        CounterComponent::ComputeCounterColorHex(0.0f, false), "#ff4d4d");
    EXPECT_EQ(
        CounterComponent::ComputeCounterColorHex(0.19f, false), "#ff4d4d");
    EXPECT_EQ(
        CounterComponent::ComputeCounterColorHex(0.20f, false), "#ffeb3b");
    EXPECT_EQ(
        CounterComponent::ComputeCounterColorHex(0.49f, false), "#ffeb3b");
    EXPECT_EQ(
        CounterComponent::ComputeCounterColorHex(0.50f, false), "#4caf50");
    EXPECT_EQ(
        CounterComponent::ComputeCounterColorHex(1.0f, false), "#4caf50");

    // Special points are always green even at 0%
    EXPECT_EQ(
        CounterComponent::ComputeCounterColorHex(0.0f, true), "#4caf50");
    EXPECT_EQ(
        CounterComponent::ComputeCounterColorHex(0.1f, true), "#4caf50");

    // Dead players always render in gray (#808080)
    EXPECT_EQ(
        CounterComponent::ComputeCounterColorHex(1.0f, false, 1.0f, true),
        "#808080");
    EXPECT_EQ(
        CounterComponent::ComputeCounterColorHex(1.0f, true, 1.0f, true),
        "#808080");
    const auto dead_rgba =
        CounterComponent::ComputeCounterColorRgba(1.0f, true, 0.5f, true);
    EXPECT_NEAR(dead_rgba[0], 128.0f / 255.0f, 0.005f);
    EXPECT_NEAR(dead_rgba[1], 128.0f / 255.0f, 0.005f);
    EXPECT_NEAR(dead_rgba[2], 128.0f / 255.0f, 0.005f);
    EXPECT_FLOAT_EQ(dead_rgba[3], 0.5f);
}

TEST(CounterComponentTest, ComputesArcSegmentsWithAndWithoutGaps) {
    // 0% -> invisible (empty)
    EXPECT_TRUE(CounterComponent::ComputeArcSegments(0.0f, 30, 0).empty());
    EXPECT_TRUE(CounterComponent::ComputeArcSegments(0.0f, 99, 20).empty());

    // 100% without intervals -> full circle 135..495
    auto full = CounterComponent::ComputeArcSegments(1.0f, 30, 0);
    ASSERT_EQ(full.size(), 1u);
    EXPECT_FLOAT_EQ(full[0].start_deg, 135.0f);
    EXPECT_FLOAT_EQ(full[0].end_deg, 495.0f);

    // 50% without intervals -> 135..315
    auto half = CounterComponent::ComputeArcSegments(0.5f, 30, 0);
    ASSERT_EQ(half.size(), 1u);
    EXPECT_FLOAT_EQ(half[0].start_deg, 135.0f);
    EXPECT_FLOAT_EQ(half[0].end_deg, 315.0f);

    // Commander SP (max 99, interval 20) at 45/99 -> gaps at 0, 20, 40 => 3 segs
    auto sp_45 = CounterComponent::ComputeArcSegments(45.0f / 99.0f, 99, 20);
    ASSERT_EQ(sp_45.size(), 3u);
    EXPECT_NEAR(sp_45[0].start_deg, 141.0f, 0.01f);
    EXPECT_LT(sp_45[0].end_deg, sp_45[1].start_deg);
    EXPECT_LT(sp_45[1].end_deg, sp_45[2].start_deg);

    // Commander SP at 99/99 -> gaps at 0, 20, 40, 60, 80 => 5 segments
    auto sp_full = CounterComponent::ComputeArcSegments(1.0f, 99, 20);
    ASSERT_EQ(sp_full.size(), 5u);

    // Commander missiles (max 5, interval 1) at 3/5 -> 3 segments
    auto m_3 = CounterComponent::ComputeArcSegments(3.0f / 5.0f, 5, 1);
    ASSERT_EQ(m_3.size(), 3u);
}

TEST(CounterComponentTest, GeneratesArcIconAndTextCommands) {
    ElementConfig el;
    el.type = "player_special_points";
    el.render_mode = "circle";
    el.font_size = 18.0f;
    el.alignment = "left";

    PlayerSnapshot p;
    p.role = "Commander";
    p.lives = 15;
    p.special_points = 45;

    RenderBatch batch;
    CounterComponent::GenerateCommands(
        el, p, {10.0f, 20.0f, 160.0f, 40.0f}, 800.0f, batch);

    // 3 arc segments + 1 icon + 1 text = 5 commands
    ASSERT_EQ(batch.commands.size(), 5u);
    EXPECT_EQ(batch.commands[0].type, RenderCommand::Type::Arc);
    EXPECT_EQ(batch.commands[1].type, RenderCommand::Type::Arc);
    EXPECT_EQ(batch.commands[2].type, RenderCommand::Type::Arc);
    EXPECT_EQ(batch.commands[3].type, RenderCommand::Type::TexturedQuad);
    EXPECT_EQ(batch.commands[3].texture_asset, "assets/sp.png");
    EXPECT_EQ(batch.commands[4].type, RenderCommand::Type::Text);
    EXPECT_EQ(batch.commands[4].text, "45/99");
    EXPECT_EQ(batch.commands[4].hex_color, "#4caf50");

    // Low lives (< 20%, still alive): red arc + red "3/30" text
    ElementConfig lives_el;
    lives_el.type = "player_lives";
    lives_el.render_mode = "circle";
    p.lives = 3;

    RenderBatch low_batch;
    CounterComponent::GenerateCommands(
        lives_el, p, {10.0f, 20.0f, 160.0f, 40.0f}, 800.0f, low_batch);
    ASSERT_EQ(low_batch.commands.size(), 3u);
    EXPECT_EQ(low_batch.commands[0].type, RenderCommand::Type::Arc);
    EXPECT_EQ(low_batch.commands[1].type, RenderCommand::Type::TexturedQuad);
    EXPECT_EQ(low_batch.commands[2].type, RenderCommand::Type::Text);
    EXPECT_EQ(low_batch.commands[2].text, "3/30");
    EXPECT_EQ(low_batch.commands[2].hex_color, "#ff4d4d");

    // Zero value (out of lives / dead): no arc, gray icon + gray "0/30" text
    p.lives = 0;

    RenderBatch zero_batch;
    CounterComponent::GenerateCommands(
        lives_el, p, {10.0f, 20.0f, 160.0f, 40.0f}, 800.0f, zero_batch);
    ASSERT_EQ(zero_batch.commands.size(), 2u);
    EXPECT_EQ(zero_batch.commands[0].type, RenderCommand::Type::TexturedQuad);
    EXPECT_EQ(zero_batch.commands[0].texture_asset, "assets/lives.png");
    EXPECT_NEAR(zero_batch.commands[0].color_rgba[0], 128.0f / 255.0f, 0.005f);
    EXPECT_EQ(zero_batch.commands[1].type, RenderCommand::Type::Text);
    EXPECT_EQ(zero_batch.commands[1].text, "0/30");
    EXPECT_EQ(zero_batch.commands[1].hex_color, "#808080");

    // Non-applicable role emits nothing
    PlayerSnapshot scout;
    scout.role = "Scout";
    ElementConfig missiles_el;
    missiles_el.type = "player_missiles";
    missiles_el.render_mode = "circle";
    RenderBatch empty_batch;
    CounterComponent::GenerateCommands(
        missiles_el, scout, {0.0f, 0.0f, 100.0f, 40.0f}, 800.0f, empty_batch);
    EXPECT_TRUE(empty_batch.commands.empty());
}

TEST(CounterComponentTest, ParsesLabelModeCaseInsensitively) {
    EXPECT_EQ(
        CounterComponent::ParseLabelMode("center"),
        CounterLabelMode::Center);
    EXPECT_EQ(
        CounterComponent::ParseLabelMode("CENTER"),
        CounterLabelMode::Center);
    EXPECT_EQ(
        CounterComponent::ParseLabelMode("right_short"),
        CounterLabelMode::RightShort);
    EXPECT_EQ(
        CounterComponent::ParseLabelMode("Right_Short"),
        CounterLabelMode::RightShort);
    EXPECT_EQ(
        CounterComponent::ParseLabelMode("right_full"),
        CounterLabelMode::RightFull);
    EXPECT_EQ(
        CounterComponent::ParseLabelMode(""),
        CounterLabelMode::RightFull);
    EXPECT_EQ(
        CounterComponent::ParseLabelMode("unknown"),
        CounterLabelMode::RightFull);
}

TEST(CounterComponentTest, GeneratesRightShortAndCenterLabelModes) {
    PlayerSnapshot p;
    p.role = "Commander";
    p.lives = 18;
    p.special_points = 45;

    // right_short: icon + current value only to the right of circle
    ElementConfig short_el;
    short_el.type = "player_lives";
    short_el.render_mode = "circle";
    short_el.label = "right_short";
    short_el.font_size = 18.0f;

    RenderBatch short_batch;
    CounterComponent::GenerateCommands(
        short_el, p, {10.0f, 20.0f, 160.0f, 40.0f}, 800.0f, short_batch);
    ASSERT_EQ(short_batch.commands.size(), 3u);
    EXPECT_EQ(short_batch.commands[0].type, RenderCommand::Type::Arc);
    EXPECT_EQ(short_batch.commands[1].type, RenderCommand::Type::TexturedQuad);
    EXPECT_EQ(short_batch.commands[2].type, RenderCommand::Type::Text);
    EXPECT_EQ(short_batch.commands[2].text, "18");
    EXPECT_EQ(short_batch.commands[2].alignment, "left");
    EXPECT_GT(short_batch.commands[2].pixel_rect[0], 50.0f);

    // center: no icon, current value only centered inside circle, fits inside
    ElementConfig center_el;
    center_el.type = "player_special_points";
    center_el.render_mode = "circle";
    center_el.label = "center";
    center_el.alignment = "center";

    RenderBatch center_batch;
    CounterComponent::GenerateCommands(
        center_el, p, {0.0f, 0.0f, 160.0f, 80.0f}, 800.0f, center_batch);
    // 3 arc segments + 1 text (no TexturedQuad icon)
    ASSERT_EQ(center_batch.commands.size(), 4u);
    for (int i = 0; i < 3; ++i) {
        EXPECT_EQ(center_batch.commands[i].type, RenderCommand::Type::Arc);
    }
    const RenderCommand& text_cmd = center_batch.commands[3];
    EXPECT_EQ(text_cmd.type, RenderCommand::Type::Text);
    EXPECT_EQ(text_cmd.text, "45");
    EXPECT_EQ(text_cmd.alignment, "center");
    EXPECT_EQ(text_cmd.vertical_alignment, "middle");
    // Circle centered horizontally in [0, 160] with diameter 80 -> x = 40
    EXPECT_FLOAT_EQ(text_cmd.pixel_rect[0], 40.0f);
    EXPECT_FLOAT_EQ(text_cmd.pixel_rect[1], 0.0f);
    EXPECT_FLOAT_EQ(text_cmd.pixel_rect[2], 80.0f);
    EXPECT_FLOAT_EQ(text_cmd.pixel_rect[3], 80.0f);

    // Verify font size fits strictly inside the inner circle radius
    const float diameter = 80.0f;
    const float thickness = diameter * 0.1f;
    const float inner_r = diameter * 0.5f - thickness;
    const float text_w = FontRenderer::MeasureText(
        text_cmd.text, text_cmd.font, text_cmd.font_size_px);
    const float half_diag = 0.5f * std::sqrt(
        text_w * text_w + text_cmd.font_size_px * text_cmd.font_size_px);
    EXPECT_GT(text_cmd.font_size_px, 0.0f);
    EXPECT_LT(half_diag + 1.5f, inner_r);

    // center_logo: icon centered inside circle, no text commands
    EXPECT_EQ(
        CounterComponent::ParseLabelMode("center_logo"),
        CounterLabelMode::CenterLogo);
    EXPECT_EQ(
        CounterComponent::ParseLabelMode("CENTER_LOGO"),
        CounterLabelMode::CenterLogo);

    ElementConfig logo_el;
    logo_el.type = "player_ammo";
    logo_el.render_mode = "circle";
    logo_el.label = "center_logo";
    logo_el.alignment = "center";
    p.shots = 30;

    RenderBatch logo_batch;
    CounterComponent::GenerateCommands(
        logo_el, p, {0.0f, 0.0f, 160.0f, 80.0f}, 800.0f, logo_batch);
    // 1 arc segment + 1 icon TexturedQuad (no Text command)
    ASSERT_EQ(logo_batch.commands.size(), 2u);
    EXPECT_EQ(logo_batch.commands[0].type, RenderCommand::Type::Arc);
    EXPECT_EQ(logo_batch.commands[0].pixel_rect[0], 40.0f);
    EXPECT_EQ(logo_batch.commands[1].type, RenderCommand::Type::TexturedQuad);
    EXPECT_EQ(logo_batch.commands[1].texture_asset, "assets/shots.png");
    const float expected_icon_size = 80.0f * 0.55f;
    const float expected_icon_x = 40.0f + (80.0f - expected_icon_size) * 0.5f;
    const float expected_icon_y = (80.0f - expected_icon_size) * 0.5f;
    EXPECT_FLOAT_EQ(logo_batch.commands[1].pixel_rect[0], expected_icon_x);
    EXPECT_FLOAT_EQ(logo_batch.commands[1].pixel_rect[1], expected_icon_y);
    EXPECT_FLOAT_EQ(logo_batch.commands[1].pixel_rect[2], expected_icon_size);
    EXPECT_FLOAT_EQ(logo_batch.commands[1].pixel_rect[3], expected_icon_size);

    // left_logo: icon to the left of circle, current value centered inside circle
    EXPECT_EQ(
        CounterComponent::ParseLabelMode("left_logo"),
        CounterLabelMode::LeftLogo);
    EXPECT_EQ(
        CounterComponent::ParseLabelMode("LEFT_LOGO"),
        CounterLabelMode::LeftLogo);

    ElementConfig left_logo_el;
    left_logo_el.type = "player_ammo";
    left_logo_el.render_mode = "circle";
    left_logo_el.label = "left_logo";
    left_logo_el.alignment = "left";
    p.shots = 30;

    RenderBatch left_batch;
    CounterComponent::GenerateCommands(
        left_logo_el, p, {10.0f, 20.0f, 200.0f, 80.0f}, 800.0f, left_batch);
    // 1 arc segment + 1 icon TexturedQuad + 1 centered Text command
    ASSERT_EQ(left_batch.commands.size(), 3u);
    EXPECT_EQ(left_batch.commands[0].type, RenderCommand::Type::Arc);
    EXPECT_EQ(left_batch.commands[1].type, RenderCommand::Type::TexturedQuad);
    EXPECT_EQ(left_batch.commands[1].texture_asset, "assets/shots.png");
    EXPECT_EQ(left_batch.commands[2].type, RenderCommand::Type::Text);
    EXPECT_EQ(left_batch.commands[2].text, "30");
    EXPECT_EQ(left_batch.commands[2].alignment, "center");

    const float spacing = 80.0f * 0.2f;
    // Icon is at start_x (10.0), vertically centered
    EXPECT_FLOAT_EQ(left_batch.commands[1].pixel_rect[0], 10.0f);
    EXPECT_FLOAT_EQ(
        left_batch.commands[1].pixel_rect[1],
        20.0f + (80.0f - expected_icon_size) * 0.5f);
    EXPECT_FLOAT_EQ(left_batch.commands[1].pixel_rect[2], expected_icon_size);
    EXPECT_FLOAT_EQ(left_batch.commands[1].pixel_rect[3], expected_icon_size);

    // Circle and text are to the right of the icon + spacing
    const float expected_circle_x = 10.0f + expected_icon_size + spacing;
    EXPECT_FLOAT_EQ(left_batch.commands[0].pixel_rect[0], expected_circle_x);
    EXPECT_FLOAT_EQ(left_batch.commands[0].pixel_rect[1], 20.0f);
    EXPECT_FLOAT_EQ(left_batch.commands[0].pixel_rect[2], 80.0f);
    EXPECT_FLOAT_EQ(left_batch.commands[0].pixel_rect[3], 80.0f);
    EXPECT_EQ(left_batch.commands[2].pixel_rect, left_batch.commands[0].pixel_rect);
}

TEST(CounterComponentTest, TicksModeRendersFullAndEmptyImagesInLine) {
    EXPECT_EQ(
        CounterComponent::ParseRenderMode("ticks"),
        CounterRenderMode::Ticks);
    EXPECT_EQ(
        CounterComponent::ParseRenderMode("TICKS"),
        CounterRenderMode::Ticks);

    ElementConfig el;
    el.type = "player_lives";
    el.render_mode = "ticks";
    el.orientation = "horizontal";
    el.tick_full_image = "assets/full.png";
    el.tick_empty_image = "assets/empty.png";
    el.tick_minimum = 3;
    el.tick_maximum = 6;
    el.tick_frequency = 1;
    el.tick_scale = 0.5f;
    el.alignment = "left";
    el.vertical_alignment = "top";
    EXPECT_TRUE(CounterComponent::IsTicksMode(el));

    PlayerSnapshot p;
    p.role = "scout";

    auto check_values = [&](int lives,
                            const std::array<std::string, 3>& expected) {
        p.lives = lives;
        RenderBatch batch;
        CounterComponent::GenerateCommands(
            el, p, {10.0f, 20.0f, 300.0f, 80.0f}, 800.0f, batch);
        ASSERT_EQ(batch.commands.size(), 3u);
        for (size_t i = 0; i < 3; ++i) {
            EXPECT_EQ(batch.commands[i].type, RenderCommand::Type::TexturedQuad);
            EXPECT_EQ(batch.commands[i].texture_asset, expected[i]);
            EXPECT_EQ(batch.commands[i].fit, "scale");
        }
        // Horizontal layout with tick_scale = 0.5: base_size = 80, item_size = 40
        EXPECT_FLOAT_EQ(batch.commands[0].pixel_rect[0], 10.0f);
        EXPECT_FLOAT_EQ(batch.commands[0].pixel_rect[1], 20.0f);
        EXPECT_FLOAT_EQ(batch.commands[0].pixel_rect[2], 40.0f);
        EXPECT_FLOAT_EQ(batch.commands[0].pixel_rect[3], 40.0f);
        // Second item at x = 10 + 40 + 4 = 54
        EXPECT_FLOAT_EQ(batch.commands[1].pixel_rect[0], 54.0f);
        EXPECT_FLOAT_EQ(batch.commands[2].pixel_rect[0], 98.0f);
    };

    check_values(3, {"assets/empty.png", "assets/empty.png", "assets/empty.png"});
    check_values(4, {"assets/full.png", "assets/empty.png", "assets/empty.png"});
    check_values(5, {"assets/full.png", "assets/full.png", "assets/empty.png"});
    check_values(6, {"assets/full.png", "assets/full.png", "assets/full.png"});

    // Vertical orientation with tick_frequency = 2 (range 0..6 -> 3 ticks)
    el.orientation = "vertical";
    el.tick_minimum = 0;
    el.tick_maximum = 6;
    el.tick_frequency = 2;
    el.tick_scale = 1.0f;
    p.lives = 4;
    RenderBatch v_batch;
    CounterComponent::GenerateCommands(
        el, p, {0.0f, 0.0f, 50.0f, 300.0f}, 800.0f, v_batch);
    ASSERT_EQ(v_batch.commands.size(), 3u);
    EXPECT_EQ(v_batch.commands[0].texture_asset, "assets/full.png");
    EXPECT_EQ(v_batch.commands[1].texture_asset, "assets/full.png");
    EXPECT_EQ(v_batch.commands[2].texture_asset, "assets/empty.png");
    EXPECT_FLOAT_EQ(v_batch.commands[0].pixel_rect[0], 0.0f);
    EXPECT_FLOAT_EQ(v_batch.commands[0].pixel_rect[1], 0.0f);
    EXPECT_FLOAT_EQ(v_batch.commands[1].pixel_rect[1], 55.0f);
    EXPECT_FLOAT_EQ(v_batch.commands[2].pixel_rect[1], 110.0f);
}

TEST(CounterComponentTest, DeadPlayerGraysOutCircleArcIconAndText) {
    ElementConfig sp_el;
    sp_el.type = "player_special_points";
    sp_el.render_mode = "circle";
    sp_el.font_size = 18.0f;

    // 1. Dead via lives == 0 (even with non-zero special points)
    PlayerSnapshot dead_by_lives;
    dead_by_lives.role = "Commander";
    dead_by_lives.lives = 0;
    dead_by_lives.special_points = 45;
    dead_by_lives.state = 0;

    RenderBatch batch1;
    CounterComponent::GenerateCommands(
        sp_el, dead_by_lives, {0.0f, 0.0f, 160.0f, 40.0f}, 800.0f, batch1);
    ASSERT_EQ(batch1.commands.size(), 5u);
    for (int i = 0; i < 3; ++i) {
        EXPECT_EQ(batch1.commands[i].type, RenderCommand::Type::Arc);
        EXPECT_NEAR(
            batch1.commands[i].color_rgba[0], 128.0f / 255.0f, 0.005f);
        EXPECT_NEAR(
            batch1.commands[i].color_rgba[1], 128.0f / 255.0f, 0.005f);
        EXPECT_NEAR(
            batch1.commands[i].color_rgba[2], 128.0f / 255.0f, 0.005f);
    }
    EXPECT_EQ(batch1.commands[3].type, RenderCommand::Type::TexturedQuad);
    EXPECT_NEAR(batch1.commands[3].color_rgba[0], 128.0f / 255.0f, 0.005f);
    EXPECT_NEAR(batch1.commands[3].color_rgba[1], 128.0f / 255.0f, 0.005f);
    EXPECT_NEAR(batch1.commands[3].color_rgba[2], 128.0f / 255.0f, 0.005f);
    EXPECT_FLOAT_EQ(batch1.commands[3].color_rgba[3], 1.0f);
    EXPECT_EQ(batch1.commands[4].type, RenderCommand::Type::Text);
    EXPECT_EQ(batch1.commands[4].hex_color, "#808080");

    // 2. Dead via state == 4 (even if lives > 0)
    ElementConfig ammo_el;
    ammo_el.type = "player_ammo";
    ammo_el.render_mode = "circle";
    ammo_el.font_size = 18.0f;

    PlayerSnapshot dead_by_state;
    dead_by_state.role = "Scout";
    dead_by_state.lives = 10;
    dead_by_state.shots = 45;
    dead_by_state.state = 4;

    RenderBatch batch2;
    CounterComponent::GenerateCommands(
        ammo_el, dead_by_state, {0.0f, 0.0f, 160.0f, 40.0f}, 800.0f, batch2);
    ASSERT_EQ(batch2.commands.size(), 3u);
    EXPECT_EQ(batch2.commands[0].type, RenderCommand::Type::Arc);
    EXPECT_NEAR(batch2.commands[0].color_rgba[0], 128.0f / 255.0f, 0.005f);
    EXPECT_NEAR(batch2.commands[0].color_rgba[1], 128.0f / 255.0f, 0.005f);
    EXPECT_NEAR(batch2.commands[0].color_rgba[2], 128.0f / 255.0f, 0.005f);
    EXPECT_EQ(batch2.commands[1].type, RenderCommand::Type::TexturedQuad);
    EXPECT_NEAR(batch2.commands[1].color_rgba[0], 128.0f / 255.0f, 0.005f);
    EXPECT_EQ(batch2.commands[2].type, RenderCommand::Type::Text);
    EXPECT_EQ(batch2.commands[2].hex_color, "#808080");
}

TEST(CounterComponentTest, CircleLogoAppliesTeamTintWhenAliveAndGrayWhenDead) {
    PlayerSnapshot alive;
    alive.role = "Commander";
    alive.lives = 15;
    alive.shots = 30;
    alive.state = 0;

    // 1. left_logo with default Tint Team Color (unset, white base) -> 100% team tint
    ElementConfig left_logo_el;
    left_logo_el.type = "player_ammo";
    left_logo_el.render_mode = "circle";
    left_logo_el.label = "left_logo";

    RenderBatch alive_full_batch;
    CounterComponent::GenerateCommands(
        left_logo_el, alive, {0.0f, 0.0f, 160.0f, 40.0f}, 800.0f,
        alive_full_batch, "#ff0000");
    ASSERT_EQ(alive_full_batch.commands.size(), 3u);
    EXPECT_EQ(
        alive_full_batch.commands[1].type, RenderCommand::Type::TexturedQuad);
    EXPECT_FLOAT_EQ(alive_full_batch.commands[1].color_rgba[0], 1.0f);
    EXPECT_FLOAT_EQ(alive_full_batch.commands[1].color_rgba[1], 0.0f);
    EXPECT_FLOAT_EQ(alive_full_batch.commands[1].color_rgba[2], 0.0f);
    EXPECT_FLOAT_EQ(alive_full_batch.commands[1].color_rgba[3], 1.0f);

    // 2. Partial text_tint_team_color = 0.5 -> 50% blend with #ff0000
    left_logo_el.text_tint_team_color = 0.5f;
    RenderBatch alive_half_batch;
    CounterComponent::GenerateCommands(
        left_logo_el, alive, {0.0f, 0.0f, 160.0f, 40.0f}, 800.0f,
        alive_half_batch, "#ff0000");
    ASSERT_EQ(alive_half_batch.commands.size(), 3u);
    EXPECT_NEAR(alive_half_batch.commands[1].color_rgba[0], 1.0f, 0.001f);
    EXPECT_NEAR(alive_half_batch.commands[1].color_rgba[1], 0.5f, 0.001f);
    EXPECT_NEAR(alive_half_batch.commands[1].color_rgba[2], 0.5f, 0.001f);

    // 3. Explicit 0.0 tint -> stays white untinted
    left_logo_el.text_tint_team_color = 0.0f;
    RenderBatch alive_zero_batch;
    CounterComponent::GenerateCommands(
        left_logo_el, alive, {0.0f, 0.0f, 160.0f, 40.0f}, 800.0f,
        alive_zero_batch, "#ff0000");
    ASSERT_EQ(alive_zero_batch.commands.size(), 3u);
    EXPECT_FLOAT_EQ(alive_zero_batch.commands[1].color_rgba[0], 1.0f);
    EXPECT_FLOAT_EQ(alive_zero_batch.commands[1].color_rgba[1], 1.0f);
    EXPECT_FLOAT_EQ(alive_zero_batch.commands[1].color_rgba[2], 1.0f);

    // 4. tint_team_color fallback when text_tint_team_color is unset
    ElementConfig center_logo_el;
    center_logo_el.type = "player_lives";
    center_logo_el.render_mode = "circle";
    center_logo_el.label = "center_logo";
    center_logo_el.tint_team_color = 0.5f;

    RenderBatch center_half_batch;
    CounterComponent::GenerateCommands(
        center_logo_el, alive, {0.0f, 0.0f, 160.0f, 40.0f}, 800.0f,
        center_half_batch, "#0000ff");
    ASSERT_EQ(center_half_batch.commands.size(), 2u);
    EXPECT_NEAR(center_half_batch.commands[1].color_rgba[0], 0.5f, 0.001f);
    EXPECT_NEAR(center_half_batch.commands[1].color_rgba[1], 0.5f, 0.001f);
    EXPECT_NEAR(center_half_batch.commands[1].color_rgba[2], 1.0f, 0.001f);

    // 5. Dead player overrides team tint to gray (#808080) for left_logo
    PlayerSnapshot dead = alive;
    dead.state = 4;
    left_logo_el.text_tint_team_color = 1.0f;

    RenderBatch dead_batch;
    CounterComponent::GenerateCommands(
        left_logo_el, dead, {0.0f, 0.0f, 160.0f, 40.0f}, 800.0f,
        dead_batch, "#ff0000");
    ASSERT_EQ(dead_batch.commands.size(), 3u);
    EXPECT_EQ(dead_batch.commands[1].type, RenderCommand::Type::TexturedQuad);
    EXPECT_NEAR(dead_batch.commands[1].color_rgba[0], 128.0f / 255.0f, 0.005f);
    EXPECT_NEAR(dead_batch.commands[1].color_rgba[1], 128.0f / 255.0f, 0.005f);
    EXPECT_NEAR(dead_batch.commands[1].color_rgba[2], 128.0f / 255.0f, 0.005f);
    EXPECT_FLOAT_EQ(dead_batch.commands[1].color_rgba[3], 1.0f);
    EXPECT_EQ(dead_batch.commands[2].hex_color, "#808080");
}

TEST(CounterComponentTest, HitpointsDimmedWhenDownOrResettable) {
    ElementConfig circle_el;
    circle_el.type = "player_hitpoints";
    circle_el.render_mode = "circle";
    circle_el.label = "left_logo";
    circle_el.text_tint_team_color = 1.0f;

    PlayerSnapshot up;
    up.role = "Commander";
    up.lives = 15;
    up.hitpoints = 3;
    up.state = 0;

    RenderBatch up_batch;
    CounterComponent::GenerateCommands(
        circle_el, up, {0.0f, 0.0f, 160.0f, 40.0f}, 800.0f,
        up_batch, "#ff0000");
    ASSERT_FALSE(up_batch.commands.empty());
    // Arc color (green #4caf50) at full brightness, icon at full red
    EXPECT_NEAR(up_batch.commands[0].color_rgba[1], 175.0f / 255.0f, 0.005f);
    const auto& up_icon = up_batch.commands[up_batch.commands.size() - 2];
    EXPECT_NEAR(up_icon.color_rgba[0], 1.0f, 0.005f);

    // Resettable (state 2): arc, icon, and text at half brightness
    PlayerSnapshot resettable = up;
    resettable.state = 2;
    RenderBatch res_batch;
    CounterComponent::GenerateCommands(
        circle_el, resettable, {0.0f, 0.0f, 160.0f, 40.0f}, 800.0f,
        res_batch, "#ff0000");
    ASSERT_FALSE(res_batch.commands.empty());
    EXPECT_NEAR(
        res_batch.commands[0].color_rgba[1], (175.0f / 255.0f) * 0.5f, 0.005f);
    const auto& res_icon = res_batch.commands[res_batch.commands.size() - 2];
    EXPECT_NEAR(res_icon.color_rgba[0], 0.5f, 0.005f);

    // Ticks mode when Down (state 3): TexturedQuad color_rgba halved
    ElementConfig ticks_el;
    ticks_el.type = "player_hitpoints";
    ticks_el.render_mode = "ticks";
    ticks_el.tick_minimum = 0;
    ticks_el.tick_maximum = 3;
    ticks_el.tick_frequency = 1;
    ticks_el.tick_full_image = "assets/shield_full.png";
    ticks_el.tick_empty_image = "assets/shield_empty.png";

    PlayerSnapshot down = up;
    down.state = 3;
    down.hitpoints = 0;
    RenderBatch ticks_batch;
    CounterComponent::GenerateCommands(
        ticks_el, down, {0.0f, 0.0f, 120.0f, 40.0f}, 800.0f,
        ticks_batch, "#ff0000");
    ASSERT_EQ(ticks_batch.commands.size(), 3u);
    EXPECT_FLOAT_EQ(ticks_batch.commands[0].color_rgba[0], 0.5f);
    EXPECT_FLOAT_EQ(ticks_batch.commands[0].color_rgba[1], 0.5f);
    EXPECT_FLOAT_EQ(ticks_batch.commands[0].color_rgba[2], 0.5f);
    EXPECT_FLOAT_EQ(ticks_batch.commands[0].color_rgba[3], 1.0f);

    // Resettable Commander zapped by Scout -> 2/3 HP and still dimmed
    PlayerSnapshot resettable_damaged = up;
    resettable_damaged.state = 2;
    resettable_damaged.hitpoints = 2;

    RenderBatch res_dmg_circle;
    CounterComponent::GenerateCommands(
        circle_el, resettable_damaged, {0.0f, 0.0f, 160.0f, 40.0f}, 800.0f,
        res_dmg_circle, "#ff0000");
    // 2 arcs + 1 icon + 1 text ("2") = 4 commands
    ASSERT_EQ(res_dmg_circle.commands.size(), 4u);
    EXPECT_EQ(res_dmg_circle.commands[3].type, RenderCommand::Type::Text);
    EXPECT_EQ(res_dmg_circle.commands[3].text, "2");
    EXPECT_NEAR(
        res_dmg_circle.commands[0].color_rgba[1],
        (175.0f / 255.0f) * 0.5f,
        0.005f);
    EXPECT_NEAR(res_dmg_circle.commands[2].color_rgba[0], 0.5f, 0.005f);

    RenderBatch res_dmg_ticks;
    CounterComponent::GenerateCommands(
        ticks_el, resettable_damaged, {0.0f, 0.0f, 120.0f, 40.0f}, 800.0f,
        res_dmg_ticks, "#ff0000");
    ASSERT_EQ(res_dmg_ticks.commands.size(), 3u);
    EXPECT_EQ(res_dmg_ticks.commands[0].texture_asset, "assets/shield_full.png");
    EXPECT_EQ(res_dmg_ticks.commands[1].texture_asset, "assets/shield_full.png");
    EXPECT_EQ(
        res_dmg_ticks.commands[2].texture_asset, "assets/shield_empty.png");
    EXPECT_FLOAT_EQ(res_dmg_ticks.commands[0].color_rgba[0], 0.5f);
    EXPECT_FLOAT_EQ(res_dmg_ticks.commands[2].color_rgba[0], 0.5f);
}
