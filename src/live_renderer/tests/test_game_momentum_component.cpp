/**
 * @file test_game_momentum_component.cpp
 * @brief Unit tests for GameMomentumComponent and momentum history tracking.
 */

#include <gtest/gtest.h>
#include <cmath>
#include "live_renderer/components/game_momentum_component.hpp"
#include "live_renderer/network/protocol_parser.hpp"
#include "live_renderer/state/live_state_store.hpp"

namespace live_renderer {

TEST(GameMomentumComponentTest, ParseScaleDefaultsToLinear) {
    EXPECT_EQ(
        GameMomentumComponent::ParseScale("linear"),
        MomentumScale::Linear);
    EXPECT_EQ(
        GameMomentumComponent::ParseScale(""),
        MomentumScale::Linear);
    EXPECT_EQ(
        GameMomentumComponent::ParseScale("logarithmic"),
        MomentumScale::Logarithmic);
    EXPECT_EQ(
        GameMomentumComponent::ParseScale("LOGARITHMIC"),
        MomentumScale::Logarithmic);
}

TEST(GameMomentumComponentTest, NormalizedHeightLinearAndLogarithmic) {
    EXPECT_FLOAT_EQ(
        GameMomentumComponent::ComputeNormalizedHeight(
            0, 30000, MomentumScale::Linear),
        0.0f);
    EXPECT_FLOAT_EQ(
        GameMomentumComponent::ComputeNormalizedHeight(
            15000, 30000, MomentumScale::Linear),
        0.5f);
    EXPECT_FLOAT_EQ(
        GameMomentumComponent::ComputeNormalizedHeight(
            -45000, 30000, MomentumScale::Linear),
        1.0f);

    EXPECT_FLOAT_EQ(
        GameMomentumComponent::ComputeNormalizedHeight(
            0, 30000, MomentumScale::Logarithmic),
        0.0f);
    EXPECT_FLOAT_EQ(
        GameMomentumComponent::ComputeNormalizedHeight(
            30000, 30000, MomentumScale::Logarithmic),
        1.0f);
    const float log_mid = GameMomentumComponent::ComputeNormalizedHeight(
        1000, 30000, MomentumScale::Logarithmic);
    const float lin_mid = GameMomentumComponent::ComputeNormalizedHeight(
        1000, 30000, MomentumScale::Linear);
    EXPECT_GT(log_mid, lin_mid);
    EXPECT_LT(log_mid, 1.0f);
}

TEST(GameMomentumComponentTest, LiveStateStoreRecordsMomentumHistory) {
    LiveStateStore store;
    ProtocolParser parser(store);

    EXPECT_TRUE(parser.ParseLine("17\t0\tSM5\t900\r\n"));
    EXPECT_TRUE(parser.ParseLine("15\t0\t1\tRed\t#ff0000\t101\r\n"));
    EXPECT_TRUE(parser.ParseLine("15\t0\t2\tBlue\t#0000ff\t102\r\n"));
    EXPECT_TRUE(parser.ParseLine("1\t60000\t1\t5000\r\n"));
    EXPECT_TRUE(parser.ParseLine("1\t120000\t2\t8000\r\n"));

    auto snap = store.GetSnapshot();
    ASSERT_EQ(snap.momentum_history.size(), 3u);
    EXPECT_EQ(snap.momentum_history[0].time_ms, 0);
    EXPECT_EQ(snap.momentum_history[0].score_diff, 0);
    EXPECT_EQ(snap.momentum_history[1].time_ms, 60000);
    EXPECT_EQ(snap.momentum_history[1].score_diff, 5000);
    EXPECT_EQ(snap.momentum_history[2].time_ms, 120000);
    EXPECT_EQ(snap.momentum_history[2].score_diff, -3000);
}

TEST(GameMomentumComponentTest, RendersTiedTeam1AndTeam2BarsCorrectly) {
    GameStateSnapshot state;
    state.in_session = true;
    state.game_over = true;
    state.max_game_length_seconds = 100;
    state.latest_event_time_ms = 75000;  // 75% of game played
    state.teams[1] = TeamSnapshot{1, "Red", "#ff0000", 0, 0, {}};
    state.teams[2] = TeamSnapshot{2, "Blue", "#0000ff", 30000, 0, {}};
    // 0-25s: tied (0), 25-50s: Team 1 +30000 (top), 50-75s: Team 2 +15000 (half down)
    state.momentum_history = {
        {0, 0},
        {25000, 30000},
        {50000, -15000},
    };

    ElementConfig el;
    el.type = "game_momentum";
    el.momentum_max_diff = 30000;
    el.momentum_scale = "linear";

    RenderBatch batch;
    GameMomentumComponent::GenerateCommands(
        el, state, {0.0f, 100.0f, 100.0f, 200.0f}, 0, batch);

    // Expect 3 coalesced SolidQuad segments covering x=[0,25), [25,50), [50,75)
    ASSERT_EQ(batch.commands.size(), 3u);

    // Segment 1: tied -> 1px tall centered at mid_y = 200.0 (y = 199.5, h = 1.0) in gray
    EXPECT_EQ(batch.commands[0].type, RenderCommand::Type::SolidQuad);
    EXPECT_FLOAT_EQ(batch.commands[0].pixel_rect[0], 0.0f);
    EXPECT_FLOAT_EQ(batch.commands[0].pixel_rect[1], 199.5f);
    EXPECT_FLOAT_EQ(batch.commands[0].pixel_rect[2], 25.0f);
    EXPECT_FLOAT_EQ(batch.commands[0].pixel_rect[3], 1.0f);
    EXPECT_EQ(batch.commands[0].hex_color, "#808080");
    EXPECT_NEAR(batch.commands[0].color_rgba[0], 128.0f / 255.0f, 0.01f);
    EXPECT_NEAR(batch.commands[0].color_rgba[1], 128.0f / 255.0f, 0.01f);
    EXPECT_NEAR(batch.commands[0].color_rgba[2], 128.0f / 255.0f, 0.01f);
    EXPECT_FLOAT_EQ(batch.commands[0].color_rgba[3], 1.0f);

    // Segment 2: Team 1 +30000 -> goes to top (y = 100.0) and includes center pixel (bottom = 200.5)
    EXPECT_FLOAT_EQ(batch.commands[1].pixel_rect[0], 25.0f);
    EXPECT_FLOAT_EQ(batch.commands[1].pixel_rect[1], 100.0f);
    EXPECT_FLOAT_EQ(batch.commands[1].pixel_rect[2], 25.0f);
    EXPECT_FLOAT_EQ(batch.commands[1].pixel_rect[3], 100.5f);
    EXPECT_EQ(batch.commands[1].hex_color, "#ff0000");
    EXPECT_FLOAT_EQ(batch.commands[1].color_rgba[0], 1.0f);
    EXPECT_FLOAT_EQ(batch.commands[1].color_rgba[1], 0.0f);
    EXPECT_FLOAT_EQ(batch.commands[1].color_rgba[2], 0.0f);
    EXPECT_FLOAT_EQ(batch.commands[1].color_rgba[3], 1.0f);

    // Segment 3: Team 2 +15000 -> includes center pixel (y = 199.5) down to 250.0 (h = 50.5)
    EXPECT_FLOAT_EQ(batch.commands[2].pixel_rect[0], 50.0f);
    EXPECT_FLOAT_EQ(batch.commands[2].pixel_rect[1], 199.5f);
    EXPECT_FLOAT_EQ(batch.commands[2].pixel_rect[2], 25.0f);
    EXPECT_FLOAT_EQ(batch.commands[2].pixel_rect[3], 50.5f);
    EXPECT_EQ(batch.commands[2].hex_color, "#0000ff");
    EXPECT_FLOAT_EQ(batch.commands[2].color_rgba[0], 0.0f);
    EXPECT_FLOAT_EQ(batch.commands[2].color_rgba[1], 0.0f);
    EXPECT_FLOAT_EQ(batch.commands[2].color_rgba[2], 1.0f);
    EXPECT_FLOAT_EQ(batch.commands[2].color_rgba[3], 1.0f);
}

TEST(GameMomentumComponentTest, SmallValuesIncludeCenterPixelAndApplyOpacity) {
    GameStateSnapshot state;
    state.in_session = true;
    state.game_over = true;
    state.max_game_length_seconds = 100;
    state.latest_event_time_ms = 75000;
    state.teams[1] = TeamSnapshot{1, "Red", "#ff0000", 10, 0, {}};
    state.teams[2] = TeamSnapshot{2, "Blue", "#0000ff", 0, 0, {}};
    // Very small leads (10 pts out of 30000) and tied
    state.momentum_history = {
        {0, 0},
        {25000, 10},
        {50000, -10},
    };

    ElementConfig el;
    el.type = "game_momentum";
    el.color = "#ffffff";  // Default element color must not override gray tied color
    el.momentum_max_diff = 30000;
    el.momentum_scale = "linear";
    el.opacity = 0.4f;

    RenderBatch batch;
    GameMomentumComponent::GenerateCommands(
        el, state, {0.0f, 100.0f, 100.0f, 200.0f}, 0, batch);

    ASSERT_EQ(batch.commands.size(), 3u);
    for (const auto& cmd : batch.commands) {
        // Every segment covers the exact center pixel [199.5, 200.5]
        EXPECT_FLOAT_EQ(cmd.pixel_rect[1], 199.5f);
        EXPECT_FLOAT_EQ(cmd.pixel_rect[3], 1.0f);
        EXPECT_FLOAT_EQ(cmd.opacity, 0.4f);
        EXPECT_FLOAT_EQ(cmd.color_rgba[3], 0.4f);
    }
    EXPECT_EQ(batch.commands[0].hex_color, "#808080");
    EXPECT_EQ(batch.commands[1].hex_color, "#ff0000");
    EXPECT_EQ(batch.commands[2].hex_color, "#0000ff");
}

}  // namespace live_renderer
