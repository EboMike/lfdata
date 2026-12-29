#include <gtest/gtest.h>
#include "live_renderer/components/text_component.hpp"
#include "live_renderer/iplaylaserforce/center_short_names.hpp"
#include "live_renderer/render/font_renderer.hpp"
#include "live_renderer/state/mock_game_state.hpp"

using namespace live_renderer;

TEST(TextComponentTest, PlaceholderSubstitution) {
    GameStateSnapshot state;
    state.game_type = "Laserball";
    state.center_name = "Syracuse";

    ElementConfig el;
    el.type = "user_text";
    el.text = "Center: {center} | Type: {game_type}";
    el.font_size = 24.0f;
    el.rect = {0.1f, 0.1f, 0.8f, 0.1f};

    RenderBatch batch;
    TextComponent::GenerateUserTextCommands(el, state, {100.0f, 100.0f, 800.0f, 60.0f}, 800.0f, batch);

    ASSERT_EQ(batch.commands.size(), 1u);
    EXPECT_EQ(batch.commands[0].type, RenderCommand::Type::Text);
    EXPECT_EQ(batch.commands[0].text, "Center: Syracuse | Type: Laserball");
    EXPECT_FLOAT_EQ(batch.commands[0].font_size_px, 24.0f);
    EXPECT_TRUE(batch.commands[0].black_outline);
}

TEST(TextComponentTest, CompetitionPlaceholderSubstitution) {
    GameStateSnapshot state;
    state.competition_name = "Brisbane Cup 2026";
    state.competition_team_1_name = "Thunder";
    state.competition_team_2_name = "Lightning";
    state.next_scheduled_game_team_1_name = "Storm";
    state.next_scheduled_game_team_2_name = "Hail";

    ElementConfig el;
    el.type = "user_text";
    el.text = "{competition_name}: {competition_team_1_name} vs {competition_team_2_name} (Next: {next_scheduled_game_team_1_name} vs {next_scheduled_game_team_2_name})";
    el.font_size = 20.0f;
    el.rect = {0.0f, 0.0f, 1.0f, 0.1f};

    RenderBatch batch;
    TextComponent::GenerateUserTextCommands(el, state, {0.0f, 0.0f, 800.0f, 40.0f}, 800.0f, batch);

    ASSERT_EQ(batch.commands.size(), 1u);
    EXPECT_EQ(batch.commands[0].type, RenderCommand::Type::Text);
    EXPECT_EQ(
        batch.commands[0].text,
        "Brisbane Cup 2026: Thunder vs Lightning (Next: Storm vs Hail)");
}

TEST(TextComponentTest, ResolvePlayerTextValues) {
    PlayerSnapshot p;
    p.name = "BravoScout";
    p.role = "Scout";
    p.score = 5400;
    p.lives = 8;
    p.shots = 95;
    p.missiles = 2;
    p.special_points = 3;
    p.goals = 1;
    p.assists = 4;
    p.clears = 2;
    p.steals = 6;
    p.blocks = 9;

    EXPECT_EQ(TextComponent::ResolvePlayerText("player_name", p), "BravoScout");
    EXPECT_EQ(TextComponent::ResolvePlayerText("player_score", p), "5400");
    EXPECT_EQ(TextComponent::ResolvePlayerText("player_lives", p), "8");
    EXPECT_EQ(TextComponent::ResolvePlayerText("player_ammo", p), "95");
    EXPECT_EQ(TextComponent::ResolvePlayerText("player_missiles", p), "2");
    EXPECT_EQ(TextComponent::ResolvePlayerText("player_special_points", p), "3");
    EXPECT_EQ(TextComponent::ResolvePlayerText("player_goals", p), "1");
    EXPECT_EQ(TextComponent::ResolvePlayerText("player_assists", p), "4");
    EXPECT_EQ(TextComponent::ResolvePlayerText("player_clears", p), "2");
    EXPECT_EQ(TextComponent::ResolvePlayerText("player_steals", p), "6");
    EXPECT_EQ(TextComponent::ResolvePlayerText("player_zaps", p), "9");
    EXPECT_EQ(TextComponent::ResolvePlayerText("player_role", p), "Scout");

    // Dummy totals player leaves name, role, and special_points blank
    PlayerSnapshot dummy;
    dummy.is_dummy = true;
    dummy.score = 25000;
    dummy.special_points = 45;
    dummy.role = "commander";
    EXPECT_EQ(TextComponent::ResolvePlayerText("player_name", dummy), "");
    EXPECT_EQ(TextComponent::ResolvePlayerText("player_role", dummy), "");
    EXPECT_EQ(
        TextComponent::ResolvePlayerText("player_special_points", dummy), "");
    EXPECT_EQ(TextComponent::ResolvePlayerText("player_score", dummy), "25000");
    EXPECT_EQ(
        TextComponent::ResolvePlayerText(
            "custom", dummy, "{name}|{role}|{special_points}|{score}"),
        "|||25000");

    // Custom text substitution
    std::string custom = "{name} [{role}]: {score} pts, {lives} lives";
    EXPECT_EQ(
        TextComponent::ResolvePlayerText("custom", p, custom),
        "BravoScout [Scout]: 5400 pts, 8 lives");
}

TEST(TextComponentTest, ResolveNewStatsAndPlaceholders) {
    PlayerSnapshot p;
    p.name = "CommanderAlpha";
    p.role = "Commander";
    p.medic_hits = "10/3/-2";
    p.shots_fired = 400;
    p.shots_hit = 100;
    p.accuracy = "25.0%";
    p.missiles_fired = 10;
    p.missiles_landed = 4;
    p.nukes_activated = 2;
    p.nukes_detonated = 1;

    EXPECT_EQ(
        TextComponent::ResolvePlayerText("player_medic_hits", p),
        "10/3/-2");
    EXPECT_EQ(
        TextComponent::ResolvePlayerText("medic_hits_string", p),
        "10/3/-2");
    EXPECT_EQ(
        TextComponent::ResolvePlayerText("custom", p, "{medic_hits_string}"),
        "10/3/-2");
    EXPECT_EQ(
        TextComponent::ResolvePlayerText("player_shots_fired", p),
        "400");
    EXPECT_EQ(
        TextComponent::ResolvePlayerText("player_shots_landed", p),
        "100");
    EXPECT_EQ(
        TextComponent::ResolvePlayerText("player_accuracy", p),
        "25.0%");
    EXPECT_EQ(
        TextComponent::ResolvePlayerText("player_accuracy_string", p),
        "100/400 (25.0%)");
    EXPECT_EQ(
        TextComponent::ResolvePlayerText("nukes_activated", p),
        "2");
    EXPECT_EQ(
        TextComponent::ResolvePlayerText("nukes_detonated", p),
        "1");
    EXPECT_EQ(
        TextComponent::ResolvePlayerText("missiles_fired", p),
        "10");
    EXPECT_EQ(
        TextComponent::ResolvePlayerText("missiles_landed", p),
        "4");
    EXPECT_EQ(
        TextComponent::ResolvePlayerText("missile_accuracy_string", p),
        "4/10");
    EXPECT_EQ(
        TextComponent::ResolvePlayerText("nuke_accuracy_string", p),
        "1/2");

    // Heavy role should return empty nuke_accuracy_string
    PlayerSnapshot heavy;
    heavy.role = "Heavy";
    heavy.nukes_activated = 2;
    heavy.nukes_detonated = 1;
    EXPECT_EQ(
        TextComponent::ResolvePlayerText("nuke_accuracy_string", heavy),
        "");

    // Scout role should return empty missile_accuracy_string and nuke_accuracy_string
    PlayerSnapshot scout;
    scout.role = "Scout";
    scout.missiles_fired = 5;
    scout.missiles_landed = 2;
    scout.nukes_activated = 1;
    EXPECT_EQ(
        TextComponent::ResolvePlayerText("missile_accuracy_string", scout),
        "");
    EXPECT_EQ(
        TextComponent::ResolvePlayerText("nuke_accuracy_string", scout),
        "");

    // Dummy totals player should return missile and nuke accuracy strings
    PlayerSnapshot dummy;
    dummy.is_dummy = true;
    dummy.missiles_fired = 20;
    dummy.missiles_landed = 8;
    dummy.nukes_activated = 3;
    dummy.nukes_detonated = 2;
    EXPECT_EQ(
        TextComponent::ResolvePlayerText("missile_accuracy_string", dummy),
        "8/20");
    EXPECT_EQ(
        TextComponent::ResolvePlayerText("nuke_accuracy_string", dummy),
        "2/3");

    // Custom placeholders test
    std::string template_str =
        "Hits: {medic_hits} | Shots: {shots_landed}/{shots_fired} ({accuracy}) "
        "| Nukes: {nukes_activated}/{nukes_detonated} ({nuke_accuracy_string}) "
        "| Missiles: {missiles_landed}/{missiles_fired}";
    EXPECT_EQ(
        TextComponent::ResolvePlayerText("custom", p, template_str),
        "Hits: 10/3/-2 | Shots: 100/400 (25.0%) "
        "| Nukes: 2/1 (1/2) | Missiles: 4/10");
}

TEST(TextComponentTest, PlayerStateColorsAndRapidFire) {
    ElementConfig el;
    el.type = "player_name";
    el.font_size = 20.0f;

    // 1. Alive player
    PlayerSnapshot p_alive;
    p_alive.name = "Warrior";
    p_alive.state = 0; // Up
    p_alive.lives = 5;
    p_alive.has_rapid_fire = true;

    RenderBatch b1;
    TextComponent::GeneratePlayerElementCommands(
        el, p_alive, "#ff0000", {0.0f, 0.0f, 200.0f, 30.0f}, 800.0f, b1);
    ASSERT_EQ(b1.commands.size(), 1u);
    EXPECT_EQ(b1.commands[0].hex_color, "#ff0000");
    EXPECT_TRUE(b1.commands[0].rapid_fire_effect);

    // 2. Dead player (state 4 or out of lives) -> gray
    PlayerSnapshot p_dead;
    p_dead.name = "Ghost";
    p_dead.state = 4;
    p_dead.lives = 0;
    p_dead.has_rapid_fire = false;

    RenderBatch b2;
    TextComponent::GeneratePlayerElementCommands(
        el, p_dead, "#ff0000", {0.0f, 0.0f, 200.0f, 30.0f}, 800.0f, b2);
    ASSERT_EQ(b2.commands.size(), 1u);
    EXPECT_EQ(b2.commands[0].hex_color, "#808080");
    EXPECT_FALSE(b2.commands[0].rapid_fire_effect);

    // 3. Down player (state 3) -> darkened color, no rapid fire even if active
    PlayerSnapshot p_down;
    p_down.name = "Downed";
    p_down.state = 3;
    p_down.lives = 3;
    p_down.has_rapid_fire = true;

    RenderBatch b3;
    TextComponent::GeneratePlayerElementCommands(
        el, p_down, "#ff0000", {0.0f, 0.0f, 200.0f, 30.0f}, 800.0f, b3);
    ASSERT_EQ(b3.commands.size(), 1u);
    EXPECT_EQ(b3.commands[0].hex_color, "#7f0000"); // Darkened #ff0000
    EXPECT_FALSE(b3.commands[0].rapid_fire_effect);

    // 4. Resettable player (state 2) -> no rapid fire even if active
    PlayerSnapshot p_resettable;
    p_resettable.name = "Reset";
    p_resettable.state = 2;
    p_resettable.lives = 2;
    p_resettable.has_rapid_fire = true;

    RenderBatch b4;
    TextComponent::GeneratePlayerElementCommands(
        el, p_resettable, "#ff0000", {0.0f, 0.0f, 200.0f, 30.0f}, 800.0f, b4);
    ASSERT_EQ(b4.commands.size(), 1u);
    EXPECT_FALSE(b4.commands[0].rapid_fire_effect);

    // 5. Dead player (state 4) with rapid fire -> no rapid fire effect
    PlayerSnapshot p_dead_rf;
    p_dead_rf.name = "DeadRF";
    p_dead_rf.state = 4;
    p_dead_rf.lives = 0;
    p_dead_rf.has_rapid_fire = true;

    RenderBatch b5;
    TextComponent::GeneratePlayerElementCommands(
        el, p_dead_rf, "#ff0000", {0.0f, 0.0f, 200.0f, 30.0f}, 800.0f, b5);
    ASSERT_EQ(b5.commands.size(), 1u);
    EXPECT_FALSE(b5.commands[0].rapid_fire_effect);
}

TEST(TextComponentTest, RichTextMarkupMultiRunLayout) {
    ElementConfig el;
    el.type = "user_text";
    el.font_size = 20.0f;
    el.alignment = "center";

    // Text with markup
    std::string markup = "<font color=\"#ff0000\">RED</font> vs <font color=\"#00ff00\">GREEN</font>";

    RenderBatch batch;
    TextComponent::GenerateCommands(
        el, markup, {100.0f, 50.0f, 500.0f, 40.0f}, "#ffffff", false, 800.0f, batch);

    ASSERT_EQ(batch.commands.size(), 3u);

    EXPECT_EQ(batch.commands[0].type, RenderCommand::Type::Text);
    EXPECT_EQ(batch.commands[0].text, "RED");
    EXPECT_EQ(batch.commands[0].hex_color, "#ff0000");

    EXPECT_EQ(batch.commands[1].type, RenderCommand::Type::Text);
    EXPECT_EQ(batch.commands[1].text, " vs ");
    EXPECT_EQ(batch.commands[1].hex_color, "#ffffff");

    EXPECT_EQ(batch.commands[2].type, RenderCommand::Type::Text);
    EXPECT_EQ(batch.commands[2].text, "GREEN");
    EXPECT_EQ(batch.commands[2].hex_color, "#00ff00");

    // Centered layout should place runs sequentially with start x > 100.0f
    EXPECT_GT(batch.commands[0].pixel_rect[0], 100.0f);
    EXPECT_GT(batch.commands[1].pixel_rect[0], batch.commands[0].pixel_rect[0]);
    EXPECT_GT(batch.commands[2].pixel_rect[0], batch.commands[1].pixel_rect[0]);
}

TEST(TextComponentTest, InlineImageRunInText) {
    ElementConfig el;
    el.type = "user_text";
    el.font_size = 20.0f;
    el.alignment = "left";

    std::string text_with_img = "Star [img:assets/star.png] Rank";

    RenderBatch batch;
    TextComponent::GenerateCommands(
        el, text_with_img, {0.0f, 0.0f, 400.0f, 40.0f}, "#ffffff", false, 800.0f, batch);

    ASSERT_EQ(batch.commands.size(), 3u);

    EXPECT_EQ(batch.commands[0].type, RenderCommand::Type::Text);
    EXPECT_EQ(batch.commands[0].text, "Star ");

    EXPECT_EQ(batch.commands[1].type, RenderCommand::Type::TexturedQuad);
    EXPECT_EQ(batch.commands[1].texture_asset, "assets/star.png");

    EXPECT_EQ(batch.commands[2].type, RenderCommand::Type::Text);
    EXPECT_EQ(batch.commands[2].text, " Rank");
}

TEST(TextComponentTest, PlayerRoleVisualizesAsImageInSM5) {
    EXPECT_EQ(
        TextComponent::GetRoleImageAsset("Commander"),
        "assets/sm5/commander.png");
    EXPECT_EQ(
        TextComponent::GetRoleImageAsset("heavy"),
        "assets/sm5/heavy.png");
    EXPECT_EQ(
        TextComponent::GetRoleImageAsset("Scout"),
        "assets/sm5/scout.png");
    EXPECT_EQ(
        TextComponent::GetRoleImageAsset("Medic"),
        "assets/sm5/medic.png");
    EXPECT_EQ(
        TextComponent::GetRoleImageAsset("Ammo Carrier"),
        "assets/sm5/ammo.png");
    EXPECT_EQ(
        TextComponent::GetRoleImageAsset("ammo"),
        "assets/sm5/ammo.png");
    EXPECT_EQ(
        TextComponent::GetRoleImageAsset(""),
        "assets/sm5/commander.png");

    ElementConfig el;
    el.type = "player_role";
    el.font_size = 20.0f;
    el.opacity = 0.95f;

    PlayerSnapshot p;
    p.role = "heavy";
    p.lives = 3;
    p.state = 0;

    RenderBatch batch;
    TextComponent::GeneratePlayerElementCommands(
        el, p, "#FF5000", {50.0f, 100.0f, 60.0f, 30.0f}, 720.0f, batch);

    ASSERT_EQ(batch.commands.size(), 1u);
    EXPECT_EQ(batch.commands[0].type, RenderCommand::Type::TexturedQuad);
    EXPECT_EQ(batch.commands[0].texture_asset, "assets/sm5/heavy.png");

    // Dummy totals row leaves player_role blank (no role icon command)
    PlayerSnapshot dummy_p;
    dummy_p.is_dummy = true;
    dummy_p.role = "commander";
    RenderBatch dummy_batch;
    TextComponent::GeneratePlayerElementCommands(
        el, dummy_p, "#FF5000", {50.0f, 100.0f, 60.0f, 30.0f}, 720.0f,
        dummy_batch);
    EXPECT_TRUE(dummy_batch.commands.empty());
    EXPECT_FLOAT_EQ(batch.commands[0].opacity, 0.95f);
    // At 720p height, font size 20 is 18px
    EXPECT_FLOAT_EQ(batch.commands[0].pixel_rect[2], 18.0f);
    EXPECT_FLOAT_EQ(batch.commands[0].pixel_rect[3], 18.0f);
    // Active player is tinted with team color
    EXPECT_FLOAT_EQ(batch.commands[0].color_rgba[0], 1.0f);
    EXPECT_FLOAT_EQ(batch.commands[0].color_rgba[1], 80.0f / 255.0f);
    EXPECT_FLOAT_EQ(batch.commands[0].color_rgba[2], 0.0f);
}

TEST(TextComponentTest, PlayerRoleTintMatchesPlayerState) {
    ElementConfig el;
    el.type = "player_role";
    el.font_size = 20.0f;

    // 1. Down player (state 3) -> darkened team color
    PlayerSnapshot down_p;
    down_p.role = "medic";
    down_p.lives = 2;
    down_p.state = 3;

    RenderBatch batch_down;
    TextComponent::GeneratePlayerElementCommands(
        el, down_p, "#00FF00", {0.0f, 0.0f, 100.0f, 30.0f}, 800.0f,
        batch_down);
    ASSERT_EQ(batch_down.commands.size(), 1u);
    EXPECT_FLOAT_EQ(batch_down.commands[0].pixel_rect[2], 20.0f);
    EXPECT_FLOAT_EQ(batch_down.commands[0].pixel_rect[3], 20.0f);
    EXPECT_FLOAT_EQ(batch_down.commands[0].color_rgba[0], 0.0f);
    EXPECT_FLOAT_EQ(batch_down.commands[0].color_rgba[1], 127.0f / 255.0f);
    EXPECT_FLOAT_EQ(batch_down.commands[0].color_rgba[2], 0.0f);

    // 2. Dead player (lives 0 or state 4) -> gray #808080
    PlayerSnapshot dead_p;
    dead_p.role = "scout";
    dead_p.lives = 0;
    dead_p.state = 4;

    RenderBatch batch_dead;
    TextComponent::GeneratePlayerElementCommands(
        el, dead_p, "#00FF00", {0.0f, 0.0f, 100.0f, 30.0f}, 800.0f,
        batch_dead);
    ASSERT_EQ(batch_dead.commands.size(), 1u);
    EXPECT_FLOAT_EQ(batch_dead.commands[0].color_rgba[0], 128.0f / 255.0f);
    EXPECT_FLOAT_EQ(batch_dead.commands[0].color_rgba[1], 128.0f / 255.0f);
    EXPECT_FLOAT_EQ(batch_dead.commands[0].color_rgba[2], 128.0f / 255.0f);
}

TEST(TextComponentTest, MultilineTextWithVerticalSpacing) {
    ElementConfig el;
    el.type = "user_text";
    el.font_size = 20.0f;
    el.vertical_spacing = 5.0f;

    RenderBatch batch;
    TextComponent::GenerateCommands(
        el,
        "Line 1\nLine 2\nLine 3",
        {10.0f, 100.0f, 200.0f, 100.0f},
        "#ffffff",
        false,
        800.0f,
        batch);

    ASSERT_EQ(batch.commands.size(), 3u);
    EXPECT_EQ(batch.commands[0].text, "Line 1");
    EXPECT_EQ(batch.commands[1].text, "Line 2");
    EXPECT_EQ(batch.commands[2].text, "Line 3");

    // Default vertical_alignment is "middle": total_h = 3*20 + 2*5 = 70,
    // offset = (100 - 70) * 0.5 = 15 -> 115, 140, 165.
    EXPECT_FLOAT_EQ(batch.commands[0].pixel_rect[1], 115.0f);
    EXPECT_FLOAT_EQ(batch.commands[1].pixel_rect[1], 140.0f);
    EXPECT_FLOAT_EQ(batch.commands[2].pixel_rect[1], 165.0f);
}

TEST(TextComponentTest,
     MultilineTextWithVerticalSpacingScalesWithWindowHeight) {
    ElementConfig el;
    el.type = "user_text";
    el.font_size = 20.0f;
    el.vertical_spacing = 5.0f;

    RenderBatch batch;
    TextComponent::GenerateCommands(
        el,
        "Line 1\nLine 2\nLine 3",
        {10.0f, 100.0f, 200.0f, 100.0f},
        "#ffffff",
        false,
        1600.0f,
        batch);

    ASSERT_EQ(batch.commands.size(), 3u);
    EXPECT_EQ(batch.commands[0].text, "Line 1");
    EXPECT_EQ(batch.commands[1].text, "Line 2");
    EXPECT_EQ(batch.commands[2].text, "Line 3");

    // At 1600px window height:
    // font_size_px = 40.0f, scaled vertical_spacing = 10.0f
    // step_y = 40.0f + 10.0f = 50.0f
    EXPECT_FLOAT_EQ(batch.commands[0].pixel_rect[1], 100.0f);
    EXPECT_FLOAT_EQ(batch.commands[1].pixel_rect[1], 150.0f);
    EXPECT_FLOAT_EQ(batch.commands[2].pixel_rect[1], 200.0f);
}

TEST(TextComponentTest, MultiRunSegmentsAlignWithFontMetrics) {
    ElementConfig el;
    el.type = "user_text";
    el.font = "Anton-Regular";
    el.font_size = 20.0f;
    el.alignment = "left";

    std::string msg =
        "<font color=\"#ff0000\">PlayerA</font> zaps "
        "<font color=\"#0000ff\">PlayerB</font>";

    RenderBatch batch;
    TextComponent::GenerateCommands(
        el,
        msg,
        {50.0f, 100.0f, 600.0f, 30.0f},
        "#ffffff",
        false,
        800.0f,
        batch);

    ASSERT_EQ(batch.commands.size(), 3u);
    EXPECT_EQ(batch.commands[0].text, "PlayerA");
    EXPECT_EQ(batch.commands[1].text, " zaps ");
    EXPECT_EQ(batch.commands[2].text, "PlayerB");

    float w_playera = FontRenderer::MeasureText(
        "PlayerA", "Anton-Regular", 20.0f);
    float w_zaps = FontRenderer::MeasureText(
        " zaps ", "Anton-Regular", 20.0f);

    EXPECT_GT(w_playera, 0.0f);
    EXPECT_GT(w_zaps, 0.0f);

    EXPECT_FLOAT_EQ(batch.commands[0].pixel_rect[0], 50.0f);
    EXPECT_FLOAT_EQ(batch.commands[1].pixel_rect[0], 50.0f + w_playera);
    EXPECT_FLOAT_EQ(
        batch.commands[2].pixel_rect[0], 50.0f + w_playera + w_zaps);
}

TEST(TextComponentTest, VerticalAlignmentSingleAndMultiLine) {
    ElementConfig el;
    el.type = "user_text";
    el.font = "Anton-Regular";
    el.font_size = 20.0f;
    el.vertical_spacing = 0.0f;

    // Single-line propagates vertical_alignment to RenderCommand
    el.vertical_alignment = "top";
    RenderBatch top_batch;
    TextComponent::GenerateCommands(
        el, "Hello", {0.0f, 100.0f, 200.0f, 80.0f}, "#ffffff", false, 800.0f,
        top_batch);
    ASSERT_EQ(top_batch.commands.size(), 1u);
    EXPECT_EQ(top_batch.commands[0].vertical_alignment, "top");

    // Multi-line top/middle/bottom shifts line block Y within container
    el.vertical_alignment = "top";
    RenderBatch multi_top;
    TextComponent::GenerateCommands(
        el, "Line1\nLine2", {0.0f, 100.0f, 200.0f, 80.0f}, "#ffffff", false,
        800.0f, multi_top);
    ASSERT_EQ(multi_top.commands.size(), 2u);
    EXPECT_FLOAT_EQ(multi_top.commands[0].pixel_rect[1], 100.0f);
    EXPECT_FLOAT_EQ(multi_top.commands[1].pixel_rect[1], 120.0f);

    el.vertical_alignment = "middle";
    RenderBatch multi_mid;
    TextComponent::GenerateCommands(
        el, "Line1\nLine2", {0.0f, 100.0f, 200.0f, 80.0f}, "#ffffff", false,
        800.0f, multi_mid);
    ASSERT_EQ(multi_mid.commands.size(), 2u);
    // total_h = 40 -> (80 - 40) * 0.5 = 20 -> 120, 140
    EXPECT_FLOAT_EQ(multi_mid.commands[0].pixel_rect[1], 120.0f);
    EXPECT_FLOAT_EQ(multi_mid.commands[1].pixel_rect[1], 140.0f);

    el.vertical_alignment = "bottom";
    RenderBatch multi_bot;
    TextComponent::GenerateCommands(
        el, "Line1\nLine2", {0.0f, 100.0f, 200.0f, 80.0f}, "#ffffff", false,
        800.0f, multi_bot);
    ASSERT_EQ(multi_bot.commands.size(), 2u);
    // 100 + (80 - 40) = 140 -> 140, 160
    EXPECT_FLOAT_EQ(multi_bot.commands[0].pixel_rect[1], 140.0f);
    EXPECT_FLOAT_EQ(multi_bot.commands[1].pixel_rect[1], 160.0f);

    // Multi-run with inline image respects vertical_alignment
    el.vertical_alignment = "bottom";
    RenderBatch img_bot;
    TextComponent::GenerateCommands(
        el, "Hi [img:assets/sm5/scout.png]", {0.0f, 100.0f, 200.0f, 80.0f},
        "#ffffff", false, 800.0f, img_bot);
    ASSERT_EQ(img_bot.commands.size(), 2u);
    EXPECT_EQ(img_bot.commands[0].vertical_alignment, "bottom");
    EXPECT_FLOAT_EQ(img_bot.commands[1].pixel_rect[1], 160.0f);
}

TEST(TextComponentTest, PlayerHitpointsAndCircleModeDelegation) {
    PlayerSnapshot p;
    p.name = "CommanderAlpha";
    p.role = "Commander";
    p.lives = 12;
    p.hitpoints = 2;

    EXPECT_EQ(TextComponent::ResolvePlayerText("player_hitpoints", p), "2");
    EXPECT_EQ(
        TextComponent::ResolvePlayerText("custom", p, "HP: {hitpoints}"),
        "HP: 2");

    // Circle mode delegates to CounterComponent (Arc + TexturedQuad + Text)
    ElementConfig circle_el;
    circle_el.type = "player_hitpoints";
    circle_el.render_mode = "circle";
    circle_el.font_size = 18.0f;

    RenderBatch circle_batch;
    TextComponent::GeneratePlayerElementCommands(
        circle_el, p, "#ff0000", {0.0f, 0.0f, 160.0f, 40.0f}, 800.0f,
        circle_batch);
    // Commander HP 2/3 with interval 1 -> 2 Arcs + 1 Icon + 1 Text = 4
    ASSERT_EQ(circle_batch.commands.size(), 4u);
    EXPECT_EQ(circle_batch.commands[0].type, RenderCommand::Type::Arc);
    EXPECT_EQ(circle_batch.commands[1].type, RenderCommand::Type::Arc);
    EXPECT_EQ(
        circle_batch.commands[2].type, RenderCommand::Type::TexturedQuad);
    EXPECT_EQ(circle_batch.commands[2].texture_asset, "assets/shields.png");
    EXPECT_EQ(circle_batch.commands[3].type, RenderCommand::Type::Text);
    EXPECT_EQ(circle_batch.commands[3].text, "2/3");

    // Dummy totals row falls back to plain number even in Circle mode
    PlayerSnapshot dummy;
    dummy.is_dummy = true;
    dummy.hitpoints = 8;
    RenderBatch dummy_batch;
    TextComponent::GeneratePlayerElementCommands(
        circle_el, dummy, "#ff0000", {0.0f, 0.0f, 160.0f, 40.0f}, 800.0f,
        dummy_batch);
    ASSERT_EQ(dummy_batch.commands.size(), 1u);
    EXPECT_EQ(dummy_batch.commands[0].type, RenderCommand::Type::Text);
    EXPECT_EQ(dummy_batch.commands[0].text, "8");

    // Heavy shows hitpoints in both number and circle modes
    PlayerSnapshot heavy;
    heavy.name = "HeavyBravo";
    heavy.role = "Heavy";
    heavy.lives = 10;
    heavy.hitpoints = 3;
    EXPECT_EQ(TextComponent::ResolvePlayerText("player_hitpoints", heavy), "3");
    RenderBatch heavy_circle_batch;
    TextComponent::GeneratePlayerElementCommands(
        circle_el, heavy, "#00ff00", {0.0f, 0.0f, 160.0f, 40.0f}, 800.0f,
        heavy_circle_batch);
    EXPECT_FALSE(heavy_circle_batch.commands.empty());

    // Roles that cannot have > 1 hitpoint render nothing for player_hitpoints
    ElementConfig number_el;
    number_el.type = "player_hitpoints";
    number_el.render_mode = "number";
    number_el.font_size = 18.0f;

    for (const char* role_name : {"Scout", "Medic", "Ammo Carrier"}) {
        PlayerSnapshot single_hp;
        single_hp.name = "SingleHpPlayer";
        single_hp.role = role_name;
        single_hp.hitpoints = 1;

        EXPECT_EQ(
            TextComponent::ResolvePlayerText("player_hitpoints", single_hp),
            "");

        RenderBatch num_batch;
        TextComponent::GeneratePlayerElementCommands(
            number_el, single_hp, "#ff0000", {0.0f, 0.0f, 160.0f, 40.0f},
            800.0f, num_batch);
        EXPECT_TRUE(num_batch.commands.empty());

        RenderBatch circ_batch;
        TextComponent::GeneratePlayerElementCommands(
            circle_el, single_hp, "#ff0000", {0.0f, 0.0f, 160.0f, 40.0f},
            800.0f, circ_batch);
        EXPECT_TRUE(circ_batch.commands.empty());
    }

    // Number mode while resettable with custom color shows accurate HP dimmed
    PlayerSnapshot resettable_cmd;
    resettable_cmd.name = "CommanderAlpha";
    resettable_cmd.role = "Commander";
    resettable_cmd.lives = 12;
    resettable_cmd.state = 2;
    resettable_cmd.hitpoints = 2;

    ElementConfig custom_num_el;
    custom_num_el.type = "player_hitpoints";
    custom_num_el.render_mode = "number";
    custom_num_el.color = "#4caf50";
    custom_num_el.font_size = 18.0f;

    RenderBatch num_res_batch;
    TextComponent::GeneratePlayerElementCommands(
        custom_num_el, resettable_cmd, "#ff0000",
        {0.0f, 0.0f, 160.0f, 40.0f}, 800.0f, num_res_batch);
    ASSERT_EQ(num_res_batch.commands.size(), 1u);
    EXPECT_EQ(num_res_batch.commands[0].text, "2");
    EXPECT_EQ(num_res_batch.commands[0].hex_color, "#265728");
}

TEST(TextComponentTest, EscapedNewlineForcesLineBreak) {
    ElementConfig el;
    el.type = "user_text";
    el.font_size = 20.0f;
    el.vertical_spacing = 5.0f;
    el.vertical_alignment = "top";

    RenderBatch batch;
    TextComponent::GenerateCommands(
        el,
        "Line 1\\nLine 2\\nLine 3",
        {10.0f, 100.0f, 200.0f, 100.0f},
        "#ffffff",
        false,
        800.0f,
        batch);

    ASSERT_EQ(batch.commands.size(), 3u);
    EXPECT_EQ(batch.commands[0].text, "Line 1");
    EXPECT_EQ(batch.commands[1].text, "Line 2");
    EXPECT_EQ(batch.commands[2].text, "Line 3");
    EXPECT_FLOAT_EQ(batch.commands[0].pixel_rect[1], 100.0f);
    EXPECT_FLOAT_EQ(batch.commands[1].pixel_rect[1], 125.0f);
    EXPECT_FLOAT_EQ(batch.commands[2].pixel_rect[1], 150.0f);
}

TEST(TextComponentTest, EscapedNewlineEmptyLinePreservesSpacing) {
    ElementConfig el;
    el.type = "user_text";
    el.font_size = 20.0f;
    el.vertical_spacing = 5.0f;
    el.vertical_alignment = "top";

    RenderBatch batch;
    TextComponent::GenerateCommands(
        el,
        "Top\\n\\nBottom",
        {0.0f, 100.0f, 200.0f, 100.0f},
        "#ffffff",
        false,
        800.0f,
        batch);

    ASSERT_EQ(batch.commands.size(), 2u);
    EXPECT_EQ(batch.commands[0].text, "Top");
    EXPECT_EQ(batch.commands[1].text, "Bottom");
    EXPECT_FLOAT_EQ(batch.commands[0].pixel_rect[1], 100.0f);
    EXPECT_FLOAT_EQ(batch.commands[1].pixel_rect[1], 150.0f);
}

TEST(TextComponentTest, EscapedNewlineInUserTextAndPlayerElement) {
    GameStateSnapshot state;
    state.center_name = "Syracuse";
    state.game_type = "SM5";

    ElementConfig user_el;
    user_el.type = "user_text";
    user_el.text = "{center}\\n{game_type}";
    user_el.font_size = 20.0f;
    user_el.vertical_alignment = "top";

    RenderBatch user_batch;
    TextComponent::GenerateUserTextCommands(
        user_el, state, {0.0f, 50.0f, 200.0f, 80.0f}, 800.0f, user_batch);
    ASSERT_EQ(user_batch.commands.size(), 2u);
    EXPECT_EQ(user_batch.commands[0].text, "Syracuse");
    EXPECT_EQ(user_batch.commands[1].text, "SM5");
    EXPECT_FLOAT_EQ(user_batch.commands[0].pixel_rect[1], 50.0f);
    EXPECT_FLOAT_EQ(user_batch.commands[1].pixel_rect[1], 70.0f);

    PlayerSnapshot p;
    p.name = "AlphaScout";
    p.score = 1234;

    ElementConfig player_el;
    player_el.type = "custom";
    player_el.text = "{name}\\n{score}";
    player_el.font_size = 20.0f;
    player_el.vertical_alignment = "top";

    RenderBatch player_batch;
    TextComponent::GeneratePlayerElementCommands(
        player_el, p, "#ff0000", {0.0f, 50.0f, 200.0f, 80.0f}, 800.0f,
        player_batch);
    ASSERT_EQ(player_batch.commands.size(), 2u);
    EXPECT_EQ(player_batch.commands[0].text, "AlphaScout");
    EXPECT_EQ(player_batch.commands[1].text, "1234");
    EXPECT_FLOAT_EQ(player_batch.commands[0].pixel_rect[1], 50.0f);
    EXPECT_FLOAT_EQ(player_batch.commands[1].pixel_rect[1], 70.0f);
}

TEST(TextComponentTest, PlayerTextTintTeamColorDefaultAndOverrides) {
    PlayerSnapshot p;
    p.name = "Ace";
    p.lives = 5;
    p.state = 0;

    // Default (unset, color empty): 100% team color (#ff0000)
    ElementConfig el_default;
    el_default.type = "player_name";
    RenderBatch b_default;
    TextComponent::GeneratePlayerElementCommands(
        el_default, p, "#ff0000", {0.0f, 0.0f, 100.0f, 30.0f}, 800.0f,
        b_default);
    ASSERT_EQ(b_default.commands.size(), 1u);
    EXPECT_EQ(b_default.commands[0].hex_color, "#ff0000");

    // 0.0 tint: pure base color (#ffffff)
    ElementConfig el_zero = el_default;
    el_zero.text_tint_team_color = 0.0f;
    RenderBatch b_zero;
    TextComponent::GeneratePlayerElementCommands(
        el_zero, p, "#ff0000", {0.0f, 0.0f, 100.0f, 30.0f}, 800.0f, b_zero);
    ASSERT_EQ(b_zero.commands.size(), 1u);
    EXPECT_EQ(b_zero.commands[0].hex_color, "#ffffff");

    // 0.5 tint: 50% blend between #ffffff and #ff0000 -> #ff8080
    ElementConfig el_half = el_default;
    el_half.text_tint_team_color = 0.5f;
    RenderBatch b_half;
    TextComponent::GeneratePlayerElementCommands(
        el_half, p, "#ff0000", {0.0f, 0.0f, 100.0f, 30.0f}, 800.0f, b_half);
    ASSERT_EQ(b_half.commands.size(), 1u);
    EXPECT_EQ(b_half.commands[0].hex_color, "#ff8080");
}

TEST(TextComponentTest, BoldAndItalicMarkupInUserTextAndMultiline) {
    GameStateSnapshot state;
    ElementConfig el;
    el.type = "user_text";
    el.font_size = 20.0f;
    el.text = "A <b>B</b> <i>C</i>";
    RenderBatch batch;
    TextComponent::GenerateUserTextCommands(
        el, state, {0.0f, 0.0f, 400.0f, 40.0f}, 800.0f, batch);

    ASSERT_EQ(batch.commands.size(), 4u);
    EXPECT_EQ(batch.commands[0].text, "A ");
    EXPECT_FALSE(batch.commands[0].bold);
    EXPECT_FALSE(batch.commands[0].italic);

    EXPECT_EQ(batch.commands[1].text, "B");
    EXPECT_TRUE(batch.commands[1].bold);
    EXPECT_FALSE(batch.commands[1].italic);

    EXPECT_EQ(batch.commands[2].text, " ");
    EXPECT_FALSE(batch.commands[2].bold);
    EXPECT_FALSE(batch.commands[2].italic);

    EXPECT_EQ(batch.commands[3].text, "C");
    EXPECT_FALSE(batch.commands[3].bold);
    EXPECT_TRUE(batch.commands[3].italic);

    // Tag spanning across newline preserves bold on both lines
    el.text = "<b>Line1\nLine2</b>";
    RenderBatch ml_batch;
    TextComponent::GenerateUserTextCommands(
        el, state, {0.0f, 0.0f, 400.0f, 80.0f}, 800.0f, ml_batch);
    ASSERT_EQ(ml_batch.commands.size(), 2u);
    EXPECT_EQ(ml_batch.commands[0].text, "Line1");
    EXPECT_TRUE(ml_batch.commands[0].bold);
    EXPECT_EQ(ml_batch.commands[1].text, "Line2");
    EXPECT_TRUE(ml_batch.commands[1].bold);

    // Player custom text with bold & italic
    PlayerSnapshot p;
    p.name = "Nova";
    p.score = 1200;
    ElementConfig pel;
    pel.type = "custom";
    pel.text = "<b>{name}</b> <i>{score}</i>";
    RenderBatch p_batch;
    TextComponent::GeneratePlayerElementCommands(
        pel, p, "#00ff00", {0.0f, 0.0f, 300.0f, 30.0f}, 800.0f, p_batch);
    ASSERT_EQ(p_batch.commands.size(), 3u);
    EXPECT_EQ(p_batch.commands[0].text, "Nova");
    EXPECT_TRUE(p_batch.commands[0].bold);
    EXPECT_FALSE(p_batch.commands[0].italic);
    EXPECT_EQ(p_batch.commands[2].text, "1200");
    EXPECT_FALSE(p_batch.commands[2].bold);
    EXPECT_TRUE(p_batch.commands[2].italic);
}

TEST(TextComponentTest, UserTextInPlayerContextTintTeamColor) {
    PlayerSnapshot p;
    p.name = "Nova";
    p.lives = 5;
    p.state = 0;

    // Default (unset, white color): 100% team color (#ff0000)
    ElementConfig el_default;
    el_default.type = "user_text";
    el_default.text = "Player: {name}";
    RenderBatch b_default;
    TextComponent::GeneratePlayerElementCommands(
        el_default, p, "#ff0000", {0.0f, 0.0f, 200.0f, 30.0f}, 800.0f,
        b_default);
    ASSERT_EQ(b_default.commands.size(), 1u);
    EXPECT_EQ(b_default.commands[0].text, "Player: Nova");
    EXPECT_EQ(b_default.commands[0].hex_color, "#ff0000");

    // Explicit 0.0 tint: pure base color (#ffffff)
    ElementConfig el_zero = el_default;
    el_zero.text_tint_team_color = 0.0f;
    RenderBatch b_zero;
    TextComponent::GeneratePlayerElementCommands(
        el_zero, p, "#ff0000", {0.0f, 0.0f, 200.0f, 30.0f}, 800.0f, b_zero);
    ASSERT_EQ(b_zero.commands.size(), 1u);
    EXPECT_EQ(b_zero.commands[0].hex_color, "#ffffff");

    // Explicit 0.5 tint: 50% blend between #ffffff and #ff0000 -> #ff8080
    ElementConfig el_half = el_default;
    el_half.text_tint_team_color = 0.5f;
    RenderBatch b_half;
    TextComponent::GeneratePlayerElementCommands(
        el_half, p, "#ff0000", {0.0f, 0.0f, 200.0f, 30.0f}, 800.0f, b_half);
    ASSERT_EQ(b_half.commands.size(), 1u);
    EXPECT_EQ(b_half.commands[0].hex_color, "#ff8080");
}

TEST(TextComponentTest, ResolvesPlayerTopCentersSortedByMissions) {
    PlayerSnapshot p;
    p.name = "EboMike";

    // Without member_details, all top center placeholders resolve to empty
    EXPECT_EQ(TextComponent::ResolvePlayerText("player_top_center_1", p), "");
    EXPECT_EQ(
        TextComponent::ResolvePlayerText(
            "user_text",
            p,
            "{player_top_center_1}|{player_top_center_2}|{player_top_center_3}"),
        "||");

    MemberDetails details;
    details.request_id = 1;
    details.centres = {
        {.name = "Syracuse", .missions = 182},
        {.name = "San Marcos", .missions = 1610},
        {.name = "Darmstadt", .missions = 5},
        {.name = "Loveland", .missions = 108},
    };
    p.member_details = details;

    EXPECT_EQ(
        TextComponent::ResolvePlayerText("player_top_center_1", p),
        "San Marcos (1610)");
    EXPECT_EQ(
        TextComponent::ResolvePlayerText("player_top_center_2", p),
        "Syracuse (182)");
    EXPECT_EQ(
        TextComponent::ResolvePlayerText("player_top_center_3", p),
        "Loveland (108)");
    EXPECT_EQ(
        TextComponent::ResolvePlayerText(
            "user_text",
            p,
            "{player_top_center_1} / {player_top_center_2} / "
            "{player_top_center_3}"),
        "San Marcos (1610) / Syracuse (182) / Loveland (108)");

    // With only 2 centers, #3 is empty
    p.member_details->centres = {
        {.name = "Center A", .missions = 10},
        {.name = "Center B", .missions = 25},
    };
    EXPECT_EQ(
        TextComponent::ResolvePlayerText(
            "user_text",
            p,
            "{player_top_center_1}|{player_top_center_2}|{player_top_center_3}"),
        "Center B (25)|Center A (10)|");

    // Dummy players always resolve to empty
    p.is_dummy = true;
    EXPECT_EQ(TextComponent::ResolvePlayerText("player_top_center_1", p), "");
}

TEST(TextComponentTest, ResolvesPlayerTotalGamesFromMemberDetails) {
    PlayerSnapshot p;
    p.name = "EboMike";

    // Without member_details, resolves to empty
    EXPECT_EQ(TextComponent::ResolvePlayerText("player_total_games", p), "");
    EXPECT_EQ(
        TextComponent::ResolvePlayerText(
            "user_text", p, "Games: {player_total_games}"),
        "Games: ");

    // With empty centres, resolves to empty
    MemberDetails details;
    details.request_id = 1;
    p.member_details = details;
    EXPECT_EQ(TextComponent::ResolvePlayerText("player_total_games", p), "");

    // Sums missions across all centres
    p.member_details->centres = {
        {.name = "Invasion Laser Tag, San Marcos, CA, US", .missions = 1610},
        {.name = "The Fun Warehouse, Syracuse", .missions = 182},
        {.name = "Loveland Laser Tag Fun Center", .missions = 108},
    };
    EXPECT_EQ(
        TextComponent::ResolvePlayerText("player_total_games", p), "1900");
    EXPECT_EQ(
        TextComponent::ResolvePlayerText(
            "user_text", p, "Total: {player_total_games}"),
        "Total: 1900");

    // Dummy players always resolve to empty
    p.is_dummy = true;
    EXPECT_EQ(TextComponent::ResolvePlayerText("player_total_games", p), "");
    EXPECT_EQ(
        TextComponent::ResolvePlayerText(
            "user_text", p, "Total: {player_total_games}"),
        "Total: ");
}

TEST(TextComponentTest, ResolvesPlayerTopCentersUsingShortNamesDatabase) {
    const struct {
        const char* full_name;
        const char* expected_short;
    } kCases[] = {
        {"The Fun Warehouse, Syracuse", "Syracuse"},
        {"Invasion Laser Tag, San Marcos, CA, US", "San Marcos"},
        {"Loveland Laser Tag Fun Center", "Loveland"},
        {"Lost Worlds Entertainment, City of Industry, CA", "Lost Worlds LA"},
        {"Lasertag Deutschland 1, Darmstadt, Germany", "Darmstadt"},
        {"Lasertag Deutschland 2, Darmstadt, Germany", "Darmstadt"},
        {"Lazertag Extreme, CA, USA", "Simi Valley"},
        {"Ricany Lasergame, Ricany, CZ", "Ricany"},
        {"Laserforce Brisbane, QLD, AU", "Brisbane"},
        {"Laserforce Wellington, NZ", "Wellington"},
        {"Laserforce Auckland", "Auckland"},
        {"Lasertag Of Carmichael", "Sacramento"},
        {"Revolution Laser Tag & Arcade, MI, USA", "Detroit"},
        {"Atlantis Laser Tag, San Diego", "Atlantis"},
        {"Laser Mania, St George, UT, USA", "St. George"},
    };
    EXPECT_EQ(CenterShortNames::GetMap().size(), 15u);
    for (const auto& c : kCases) {
        EXPECT_EQ(CenterShortNames::GetShortName(c.full_name), c.expected_short);
    }
    EXPECT_EQ(
        CenterShortNames::GetShortName("Unknown Arena, Mars"),
        "Unknown Arena, Mars");

    PlayerSnapshot p;
    p.name = "EboMike";
    MemberDetails details;
    details.request_id = 1;
    details.centres = {
        {.name = "The Fun Warehouse, Syracuse", .missions = 182},
        {.name = "Invasion Laser Tag, San Marcos, CA, US", .missions = 1610},
        {.name = "Lost Worlds Entertainment, City of Industry, CA",
         .missions = 300},
        {.name = "Unmapped Center", .missions = 50},
    };
    p.member_details = details;

    EXPECT_EQ(
        TextComponent::ResolvePlayerText("player_top_center_1", p),
        "San Marcos (1610)");
    EXPECT_EQ(
        TextComponent::ResolvePlayerText("player_top_center_2", p),
        "Lost Worlds LA (300)");
    EXPECT_EQ(
        TextComponent::ResolvePlayerText("player_top_center_3", p),
        "Syracuse (182)");
    EXPECT_EQ(
        TextComponent::ResolvePlayerText(
            "user_text",
            p,
            "{player_top_center_1} / {player_top_center_2} / "
            "{player_top_center_3}"),
        "San Marcos (1610) / Lost Worlds LA (300) / Syracuse (182)");
}

TEST(TextComponentTest, ResolvesPlayerTopSm5RolesSortedByGames) {
    PlayerSnapshot p;
    p.name = "EboMike";

    // Without sm5_role_stats, all top SM5 role placeholders resolve to empty
    EXPECT_EQ(TextComponent::ResolvePlayerText("player_top_sm5_role_1", p), "");
    EXPECT_EQ(
        TextComponent::ResolvePlayerText(
            "user_text",
            p,
            "{player_top_sm5_role_1}|{player_top_sm5_role_2}|"
            "{player_top_sm5_role_3}"),
        "||");

    PlayerSm5RoleStats stats;
    stats.ipl_id = "#1234567";
    stats.roles = {
        {.role = "ammo", .games = 45},
        {.role = "commander", .games = 300},
        {.role = "medic", .games = 12},
        {.role = "scout", .games = 180},
        {.role = "heavy", .games = 90},
    };
    p.sm5_role_stats = stats;

    EXPECT_EQ(
        TextComponent::ResolvePlayerText("player_top_sm5_role_1", p),
        "Commander (300)");
    EXPECT_EQ(
        TextComponent::ResolvePlayerText("player_top_sm5_role_2", p),
        "Scout (180)");
    EXPECT_EQ(
        TextComponent::ResolvePlayerText("player_top_sm5_role_3", p),
        "Heavy (90)");
    EXPECT_EQ(
        TextComponent::ResolvePlayerText(
            "user_text",
            p,
            "{player_top_sm5_role_1} / {player_top_sm5_role_2} / "
            "{player_top_sm5_role_3}"),
        "Commander (300) / Scout (180) / Heavy (90)");

    // With only 1 role (plus a 0-game entry), #2 and #3 are empty
    p.sm5_role_stats->roles = {
        {.role = "medic", .games = 75},
        {.role = "ammo", .games = 0},
    };
    EXPECT_EQ(
        TextComponent::ResolvePlayerText(
            "user_text",
            p,
            "{player_top_sm5_role_1}|{player_top_sm5_role_2}|"
            "{player_top_sm5_role_3}"),
        "Medic (75)||");

    // With 2 roles, #3 is empty
    p.sm5_role_stats->roles = {
        {.role = "ammo", .games = 50},
        {.role = "heavy", .games = 120},
    };
    EXPECT_EQ(
        TextComponent::ResolvePlayerText(
            "user_text",
            p,
            "{player_top_sm5_role_1}|{player_top_sm5_role_2}|"
            "{player_top_sm5_role_3}"),
        "Heavy (120)|Ammo (50)|");

    // Dummy players always resolve to empty
    p.is_dummy = true;
    EXPECT_EQ(TextComponent::ResolvePlayerText("player_top_sm5_role_1", p), "");
}

TEST(TextComponentTest, ResolvesPlayerCompetitionRoleStatsPlaceholders) {
    PlayerSnapshot p;
    p.name = "Shrapnel";
    p.role = "Commander";

    // Without competition_role_stats, both placeholders resolve to empty
    EXPECT_EQ(
        TextComponent::ResolvePlayerText(
            "player_competition_role_avg_hit_diff", p),
        "");
    EXPECT_EQ(
        TextComponent::ResolvePlayerText(
            "player_competition_role_highest_score", p),
        "");
    EXPECT_EQ(
        TextComponent::ResolvePlayerText(
            "user_text",
            p,
            "{player_competition_role_avg_hit_diff}|"
            "{player_competition_role_highest_score}"),
        "|");

    PlayerCompetitionRoleStats stats;
    stats.competition_slug = "internationals_2026";
    stats.role = "commander";
    stats.games = 5;
    stats.avg_hit_diff = 1.674;
    stats.highest_score = 13450;
    p.competition_role_stats = stats;

    EXPECT_EQ(
        TextComponent::ResolvePlayerText(
            "player_competition_role_avg_hit_diff", p),
        "1.67");
    EXPECT_EQ(
        TextComponent::ResolvePlayerText(
            "player_competition_role_highest_score", p),
        "13450");
    EXPECT_EQ(
        TextComponent::ResolvePlayerText(
            "user_text",
            p,
            "HD: {player_competition_role_avg_hit_diff} / "
            "High: {player_competition_role_highest_score}"),
        "HD: 1.67 / High: 13450");

    // Partial/missing values resolve to empty
    p.competition_role_stats->avg_hit_diff.reset();
    p.competition_role_stats->highest_score.reset();
    EXPECT_EQ(
        TextComponent::ResolvePlayerText(
            "player_competition_role_avg_hit_diff", p),
        "");
    EXPECT_EQ(
        TextComponent::ResolvePlayerText(
            "player_competition_role_highest_score", p),
        "");

    // Role mismatch resolves to empty
    p.competition_role_stats->avg_hit_diff = 1.25;
    p.competition_role_stats->highest_score = 9900;
    p.role = "Scout";
    EXPECT_EQ(
        TextComponent::ResolvePlayerText(
            "player_competition_role_avg_hit_diff", p),
        "");
    EXPECT_EQ(
        TextComponent::ResolvePlayerText(
            "player_competition_role_highest_score", p),
        "");

    // Dummy players always resolve to empty
    p.role = "Commander";
    p.is_dummy = true;
    EXPECT_EQ(
        TextComponent::ResolvePlayerText(
            "player_competition_role_avg_hit_diff", p),
        "");
    EXPECT_EQ(
        TextComponent::ResolvePlayerText(
            "player_competition_role_highest_score", p),
        "");
}

TEST(
    TextComponentTest,
    ResolvePlayerTotalGamesThisFormatAndCenterAndPlayerPrefixedAliases) {
    PlayerSnapshot p;
    p.name = "Alpha";
    p.role = "Commander";
    p.score = 1234;
    p.lives = 7;
    p.shots = 42;
    p.missiles = 3;
    p.special_points = 15;
    p.goals = 2;
    p.assists = 1;
    p.clears = 4;
    p.steals = 5;
    p.blocks = 6;
    p.medic_hits = "8";
    p.shots_fired = 100;
    p.shots_hit = 50;
    p.accuracy = "50%";
    p.missiles_fired = 4;
    p.missiles_landed = 3;

    MemberDetails details;
    MemberCentreDetails c1;
    c1.name = "The Fun Warehouse, Syracuse";
    c1.missions = 300;
    c1.summary.push_back({"Space Marines", 155, "", 0, 0});
    c1.summary.push_back({"Laserball", 45, "", 0, 0});

    MemberCentreDetails c2;
    c2.name = "Loveland Laser Tag Fun Center";
    c2.missions = 500;
    c2.summary.push_back({"Space Marines", 400, "", 0, 0});
    details.centres = {c1, c2};
    p.member_details = details;

    // Element types directly
    EXPECT_EQ(
        TextComponent::ResolvePlayerText(
            "player_total_games_this_format", p, "", "SM5", "Syracuse"),
        "555");
    EXPECT_EQ(
        TextComponent::ResolvePlayerText(
            "player_total_games_this_format_center", p, "", "SM5", "Syracuse"),
        "155");
    EXPECT_EQ(
        TextComponent::ResolvePlayerText(
            "player_total_games_this_format_center",
            p,
            "",
            "Laserball",
            "Syracuse"),
        "45");

    // Placeholders in user_text pattern
    const std::string pattern =
        "{player_total_games_this_format}|"
        "{player_total_games_this_format_center}|"
        "{player_lives}|{player_ammo}|{player_missiles}|"
        "{player_special_points}|{player_role}|{player_goals}|"
        "{player_assists}|{player_clears}|{player_steals}|{player_zaps}|"
        "{player_medic_hits}|{player_shots_fired}|{player_shots_landed}|"
        "{player_accuracy}|{player_missiles_fired}|{player_missiles_landed}";
    EXPECT_EQ(
        TextComponent::ResolvePlayerText(
            "user_text", p, pattern, "SM5", "Syracuse"),
        "555|155|7|42|3|15|Commander|2|1|4|5|6|8|100|50|50%|4|3");
}


