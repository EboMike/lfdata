#include <gtest/gtest.h>
#include "live_renderer/render/rich_text_layout.hpp"

using namespace live_renderer;

TEST(RichTextLayoutTest, PlaceholderSubstitution) {
    GameStateSnapshot state;
    state.game_type = "Laserball";
    state.center_name = "Syracuse";

    std::string text = "Welcome to {game_type} at {center}!";
    std::string res = RichTextLayout::SubstitutePlaceholders(text, state);
    EXPECT_EQ(res, "Welcome to Laserball at Syracuse!");
}

TEST(RichTextLayoutTest, CompetitionPlaceholderSubstitution) {
    GameStateSnapshot state;
    state.competition_name = "LF World Championships 2026";
    state.competition_team_1_name = "Tigers";
    state.competition_team_2_name = "Lions";
    state.competition_team_1_short_name = "TIG";
    state.competition_team_2_short_name = "LIO";
    state.competition_team_1_wins = "3";
    state.competition_team_1_wins_this_round = "2";
    state.competition_team_1_losses = "1";
    state.competition_team_2_wins = "2";
    state.competition_team_2_wins_this_round = "1";
    state.competition_team_2_losses = "2";
    state.next_scheduled_game_team_1_name = "Wolves";
    state.next_scheduled_game_team_2_name = "Bears";
    state.current_competition_short_game_name = "R1 M3 G2";
    state.current_competition_long_game_name = "R1 M3 G2: Tigers vs Lions";
    state.current_competition_game_name_no_prefix = "Tigers vs Lions";
    state.next_scheduled_competition_short_game_name = "R1 M4 G1";
    state.next_scheduled_competition_long_game_name =
        "R1 M4 G1: Wolves vs Bears";
    state.next_scheduled_competition_game_name_no_prefix = "Wolves vs Bears";

    std::string text =
        "Tournament: {competition_name} | "
        "Now: {competition_team_1_name} ({competition_team_1_short_name} "
        "{competition_team_1_wins}-{competition_team_1_losses} "
        "[{competition_team_1_wins_this_round}]) vs "
        "{competition_team_2_name} ({competition_team_2_short_name} "
        "{competition_team_2_wins}-{competition_team_2_losses} "
        "[{competition_team_2_wins_this_round}]) "
        "({current_competition_short_game_name} / "
        "{current_competition_long_game_name} / "
        "{current_competition_game_name_no_prefix}) | "
        "Next: {next_scheduled_game_team_1_name} vs "
        "{next_scheduled_game_team_2_name} "
        "({next_scheduled_competition_short_game_name} / "
        "{next_scheduled_competition_long_game_name} / "
        "{next_scheduled_competition_game_name_no_prefix})";
    std::string res = RichTextLayout::SubstitutePlaceholders(text, state);
    EXPECT_EQ(
        res,
        "Tournament: LF World Championships 2026 | "
        "Now: Tigers (TIG 3-1 [2]) vs Lions (LIO 2-2 [1]) "
        "(R1 M3 G2 / R1 M3 G2: Tigers vs Lions / Tigers vs Lions) | "
        "Next: Wolves vs Bears "
        "(R1 M4 G1 / R1 M4 G1: Wolves vs Bears / Wolves vs Bears)");

    // Empty when none selected / available
    GameStateSnapshot empty_state;
    std::string empty_res = RichTextLayout::SubstitutePlaceholders(text, empty_state);
    EXPECT_EQ(
        empty_res,
        "Tournament:  | Now:  ( - []) vs  ( - []) ( /  / ) | "
        "Next:  vs  ( /  / )");
}

TEST(RichTextLayoutTest, ParseMarkupFontColors) {
    std::string raw = "<font color=\"#ff0000\">Alpha</font> zaps <font color=\"#00ff00\">Bravo</font>";
    auto runs = RichTextLayout::ParseMarkup(raw, "#ffffff");

    ASSERT_EQ(runs.size(), 3);
    EXPECT_EQ(runs[0].text, "Alpha");
    EXPECT_EQ(runs[0].hex_color, "#ff0000");

    EXPECT_EQ(runs[1].text, " zaps ");
    EXPECT_EQ(runs[1].hex_color, "#ffffff");

    EXPECT_EQ(runs[2].text, "Bravo");
    EXPECT_EQ(runs[2].hex_color, "#00ff00");
}

TEST(RichTextLayoutTest, ParseMarkupImages) {
    std::string raw = "[img:assets/sm5/commander.png] Alpha";
    auto runs = RichTextLayout::ParseMarkup(raw, "#ffffff");

    ASSERT_EQ(runs.size(), 2);
    EXPECT_TRUE(runs[0].is_image);
    EXPECT_EQ(runs[0].image_asset, "assets/sm5/commander.png");

    EXPECT_FALSE(runs[1].is_image);
    EXPECT_EQ(runs[1].text, " Alpha");
}

TEST(RichTextLayoutTest, FontSizeCalculation) {
    // A font size of 20 takes up 1/40 of an 800px window height
    float px800 = RichTextLayout::ComputePixelFontSize(20.0f, 800.0f);
    EXPECT_FLOAT_EQ(px800, 20.0f);

    float px1600 = RichTextLayout::ComputePixelFontSize(20.0f, 1600.0f);
    EXPECT_FLOAT_EQ(px1600, 40.0f);
}

TEST(RichTextLayoutTest, VerticalSpacingCalculation) {
    float sp800 = RichTextLayout::ComputePixelVerticalSpacing(5.0f, 800.0f);
    EXPECT_FLOAT_EQ(sp800, 5.0f);

    float sp1600 = RichTextLayout::ComputePixelVerticalSpacing(5.0f, 1600.0f);
    EXPECT_FLOAT_EQ(sp1600, 10.0f);

    float sp400 = RichTextLayout::ComputePixelVerticalSpacing(5.0f, 400.0f);
    EXPECT_FLOAT_EQ(sp400, 2.5f);
}

TEST(RichTextLayoutTest, TeamPointDiffPlaceholderAndLeadingColor) {
    GameStateSnapshot state;
    std::string leading_rgb;

    // Fewer than 2 teams -> empty
    EXPECT_EQ(RichTextLayout::ComputeTeamPointDiff(state, &leading_rgb), "");
    EXPECT_EQ(leading_rgb, "");

    TeamSnapshot t1{1, "Red", "#ff0000", 5000, 0, {}};
    state.teams[1] = t1;
    EXPECT_EQ(RichTextLayout::ComputeTeamPointDiff(state, &leading_rgb), "");

    // Tied teams -> empty
    TeamSnapshot t2{2, "Blue", "#0000ff", 5000, 0, {}};
    state.teams[2] = t2;
    EXPECT_EQ(RichTextLayout::ComputeTeamPointDiff(state, &leading_rgb), "");
    EXPECT_EQ(leading_rgb, "");
    EXPECT_EQ(
        RichTextLayout::SubstitutePlaceholders("Lead: {team_point_diff}", state),
        "Lead: ");

    // Team 2 ahead -> positive diff + Team 2 color
    state.teams[2].score = 6250;
    EXPECT_EQ(
        RichTextLayout::ComputeTeamPointDiff(state, &leading_rgb), "1250");
    EXPECT_EQ(leading_rgb, "#0000ff");
    EXPECT_EQ(
        RichTextLayout::SubstitutePlaceholders("+{team_point_diff}", state),
        "+1250");

    // Team 1 ahead -> positive diff + Team 1 color
    state.teams[1].score = 7000;
    EXPECT_EQ(
        RichTextLayout::ComputeTeamPointDiff(state, &leading_rgb), "750");
    EXPECT_EQ(leading_rgb, "#ff0000");
}

TEST(RichTextLayoutTest, ParseMarkupBoldAndItalic) {
    const std::string raw =
        "Plain <b>Bold</b> <i>Italic</i> <b><i>BoldItalic</i></b> "
        "<font color=\"#00ff00\"><b>GreenBold</b></font> "
        "<B>Upper</B> <i>Unclosed";
    const auto runs = RichTextLayout::ParseMarkup(raw, "#ffffff");

    ASSERT_EQ(runs.size(), 12u);

    EXPECT_EQ(runs[0].text, "Plain ");
    EXPECT_FALSE(runs[0].bold);
    EXPECT_FALSE(runs[0].italic);
    EXPECT_EQ(runs[0].hex_color, "#ffffff");

    EXPECT_EQ(runs[1].text, "Bold");
    EXPECT_TRUE(runs[1].bold);
    EXPECT_FALSE(runs[1].italic);

    EXPECT_EQ(runs[2].text, " ");
    EXPECT_FALSE(runs[2].bold);
    EXPECT_FALSE(runs[2].italic);

    EXPECT_EQ(runs[3].text, "Italic");
    EXPECT_FALSE(runs[3].bold);
    EXPECT_TRUE(runs[3].italic);

    EXPECT_EQ(runs[4].text, " ");
    EXPECT_FALSE(runs[4].bold);
    EXPECT_FALSE(runs[4].italic);

    EXPECT_EQ(runs[5].text, "BoldItalic");
    EXPECT_TRUE(runs[5].bold);
    EXPECT_TRUE(runs[5].italic);

    EXPECT_EQ(runs[6].text, " ");
    EXPECT_FALSE(runs[6].bold);
    EXPECT_FALSE(runs[6].italic);

    EXPECT_EQ(runs[7].text, "GreenBold");
    EXPECT_TRUE(runs[7].bold);
    EXPECT_FALSE(runs[7].italic);
    EXPECT_EQ(runs[7].hex_color, "#00ff00");

    EXPECT_EQ(runs[8].text, " ");
    EXPECT_EQ(runs[8].hex_color, "#ffffff");

    EXPECT_EQ(runs[9].text, "Upper");
    EXPECT_TRUE(runs[9].bold);
    EXPECT_FALSE(runs[9].italic);

    EXPECT_EQ(runs[10].text, " ");
    EXPECT_FALSE(runs[10].bold);
    EXPECT_FALSE(runs[10].italic);

    EXPECT_EQ(runs[11].text, "Unclosed");
    EXPECT_FALSE(runs[11].bold);
    EXPECT_TRUE(runs[11].italic);
}

