#include <gtest/gtest.h>
#include "live_renderer/components/counter_component.hpp"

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

    // Zero value: no arc, icon + red "0/30" text for lives
    ElementConfig lives_el;
    lives_el.type = "player_lives";
    lives_el.render_mode = "circle";
    p.lives = 0;

    RenderBatch zero_batch;
    CounterComponent::GenerateCommands(
        lives_el, p, {10.0f, 20.0f, 160.0f, 40.0f}, 800.0f, zero_batch);
    ASSERT_EQ(zero_batch.commands.size(), 2u);
    EXPECT_EQ(zero_batch.commands[0].type, RenderCommand::Type::TexturedQuad);
    EXPECT_EQ(zero_batch.commands[0].texture_asset, "assets/lives.png");
    EXPECT_EQ(zero_batch.commands[1].type, RenderCommand::Type::Text);
    EXPECT_EQ(zero_batch.commands[1].text, "0/30");
    EXPECT_EQ(zero_batch.commands[1].hex_color, "#ff4d4d");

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
