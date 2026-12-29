#include <gtest/gtest.h>
#include "live_renderer/network/protocol_parser.hpp"
#include "live_renderer/state/live_state_store.hpp"

using namespace live_renderer;

TEST(ProtocolParserTest, ParsesCenterAndGameType) {
    LiveStateStore store;
    ProtocolParser parser(store);

    EXPECT_TRUE(parser.ParseLine("28\t100\t4-43\tLoveland\r\n"));
    EXPECT_TRUE(parser.ParseLine("17\t100\tSM5\t900\r\n"));

    auto s = store.GetSnapshot();
    EXPECT_EQ(s.center_id, "4-43");
    EXPECT_EQ(s.center_name, "Loveland");
    EXPECT_EQ(s.game_type, "SM5");
    EXPECT_EQ(s.max_game_length_seconds, 900);
}

TEST(ProtocolParserTest, ParsesTeamAndDummyPlayer) {
    LiveStateStore store;
    ProtocolParser parser(store);

    EXPECT_TRUE(parser.ParseLine("15\t50\t1\tFire\t#FF5000\t101\r\n"));
    EXPECT_TRUE(parser.ParseLine("1\t200\t1\t1200\r\n"));

    auto s = store.GetSnapshot();
    ASSERT_TRUE(s.teams.contains(1));
    EXPECT_EQ(s.teams[1].name, "Fire");
    EXPECT_EQ(s.teams[1].rgb, "#FF5000");
    EXPECT_EQ(s.teams[1].dummy_player_id, 101);
    EXPECT_EQ(s.teams[1].score, 1200);

    ASSERT_TRUE(s.players.contains(101));
    EXPECT_TRUE(s.players[101].is_dummy);
}

TEST(ProtocolParserTest, ParsesPlayerStatsAndState) {
    LiveStateStore store;
    ProtocolParser parser(store);

    EXPECT_TRUE(parser.ParseLine("16\t100\t11\tAlpha\t#101\t1\tcommander\r\n"));
    EXPECT_TRUE(parser.ParseLine("3\t150\t11\t5400\r\n"));
    EXPECT_TRUE(parser.ParseLine("4\t150\t11\t12\r\n"));
    EXPECT_TRUE(parser.ParseLine("5\t150\t11\t25\r\n"));
    EXPECT_TRUE(parser.ParseLine("6\t150\t11\t20\r\n"));
    EXPECT_TRUE(parser.ParseLine("7\t150\t11\t3\r\n"));
    EXPECT_TRUE(parser.ParseLine("9\t160\t11\t3\r\n")); // Down
    EXPECT_TRUE(parser.ParseLine("10\t160\t11\t4\r\n")); // Missiles
    EXPECT_TRUE(parser.ParseLine("23\t170\t11\t1\r\n")); // Rapid fire

    auto s = store.GetSnapshot();
    ASSERT_TRUE(s.players.contains(11));
    const auto& p = s.players[11];
    EXPECT_EQ(p.name, "Alpha");
    EXPECT_EQ(p.role, "commander");
    EXPECT_EQ(p.score, 5400);
    EXPECT_EQ(p.lives, 12);
    EXPECT_EQ(p.shots, 25);
    EXPECT_EQ(p.special_points, 20);
    EXPECT_EQ(p.hitpoints, 0);  // Down (state 3) forces hitpoints to 0
    EXPECT_EQ(p.state, 3);
    EXPECT_EQ(p.missiles, 4);
    EXPECT_TRUE(p.has_rapid_fire);

    // Hitpoints updates while down remain 0 until player is back up (state 0)
    EXPECT_TRUE(parser.ParseLine("7\t165\t11\t3\r\n"));
    EXPECT_EQ(store.GetSnapshot().players[11].hitpoints, 0);

    EXPECT_TRUE(parser.ParseLine("9\t170\t11\t0\r\n"));
    EXPECT_TRUE(parser.ParseLine("7\t170\t11\t3\r\n"));
    EXPECT_EQ(store.GetSnapshot().players[11].hitpoints, 3);

    // Dead (state 4) also forces hitpoints to 0
    EXPECT_TRUE(parser.ParseLine("9\t180\t11\t4\r\n"));
    EXPECT_EQ(store.GetSnapshot().players[11].hitpoints, 0);
}

TEST(ProtocolParserTest, ParsesRankingsAndEvents) {
    LiveStateStore store;
    ProtocolParser parser(store);

    EXPECT_TRUE(parser.ParseLine("26\t500\t1\t11,12,13\r\n"));
    EXPECT_TRUE(parser.ParseLine("27\t500\t1,2\r\n"));
    EXPECT_TRUE(parser.ParseLine("8\t600\t<font color=\"#FF5000\">Alpha</font> zapped Bravo\r\n"));
    EXPECT_TRUE(parser.ParseLine("25\t610\t1\tAlpha detonates nuke\r\n"));

    auto s = store.GetSnapshot();
    ASSERT_TRUE(s.player_rankings_by_team.contains(1));
    EXPECT_EQ(s.player_rankings_by_team[1], (std::vector<int>{11, 12, 13}));
    EXPECT_EQ(s.team_rankings, (std::vector<int>{1, 2}));
    ASSERT_EQ(s.event_scroller.size(), 1);
    EXPECT_EQ(s.event_scroller[0].formatted_message, "<font color=\"#FF5000\">Alpha</font> zapped Bravo");
    ASSERT_EQ(s.important_events.size(), 1);
    EXPECT_EQ(s.important_events[0].id, 1);
    EXPECT_EQ(s.important_events[0].timestamp_ms, 610);
    EXPECT_EQ(s.important_events[0].formatted_message, "Alpha detonates nuke");
}

TEST(ProtocolParserTest, ParsesImportantEventsWithReplacementAndRejection) {
    LiveStateStore store;
    ProtocolParser parser(store);

    EXPECT_TRUE(parser.ParseLine("25\t600\t10\tCommander activates nuke\r\n"));
    EXPECT_TRUE(parser.ParseLine("25\t610\t11\tMedic has been eliminated\r\n"));

    auto s = store.GetSnapshot();
    ASSERT_EQ(s.important_events.size(), 2);
    EXPECT_EQ(s.important_events[0].id, 10);
    EXPECT_EQ(
        s.important_events[0].formatted_message,
        "Commander activates nuke"
    );
    EXPECT_EQ(s.important_events[1].id, 11);
    EXPECT_EQ(
        s.important_events[1].formatted_message,
        "Medic has been eliminated"
    );

    // Replacement of ID 10
    EXPECT_TRUE(parser.ParseLine("25\t620\t10\tCommander detonates nuke\r\n"));
    s = store.GetSnapshot();
    ASSERT_EQ(s.important_events.size(), 2);
    EXPECT_EQ(s.important_events[0].id, 10);
    EXPECT_EQ(s.important_events[0].timestamp_ms, 620);
    EXPECT_EQ(
        s.important_events[0].formatted_message,
        "Commander detonates nuke"
    );

    // Additional nuke defense and prevention messages
    EXPECT_TRUE(parser.ParseLine(
        "25\t620\t12\tCommander <font color=\"#ff0000\">Alpha</font> "
        "defends nuke against <font color=\"#0000ff\">Bravo</font>\r\n"));
    EXPECT_TRUE(parser.ParseLine(
        "25\t620\t13\t<font color=\"#ff0000\">Mate</font> defends "
        "<font color=\"#ff0000\">Alpha</font>'s nuke against "
        "<font color=\"#0000ff\">Bravo</font>\r\n"));
    EXPECT_TRUE(parser.ParseLine(
        "25\t620\t14\t<font color=\"#0000ff\">Friend</font> prevents "
        "<font color=\"#0000ff\">Bravo</font> from stopping "
        "<font color=\"#ff0000\">Alpha</font>'s nuke\r\n"));
    s = store.GetSnapshot();
    ASSERT_EQ(s.important_events.size(), 5);
    EXPECT_EQ(s.important_events[2].id, 12);
    EXPECT_EQ(
        s.important_events[2].formatted_message,
        "Commander <font color=\"#ff0000\">Alpha</font> defends nuke "
        "against <font color=\"#0000ff\">Bravo</font>"
    );
    EXPECT_EQ(
        s.important_events[3].formatted_message,
        "<font color=\"#ff0000\">Mate</font> defends "
        "<font color=\"#ff0000\">Alpha</font>'s nuke against "
        "<font color=\"#0000ff\">Bravo</font>"
    );
    EXPECT_EQ(
        s.important_events[4].formatted_message,
        "<font color=\"#0000ff\">Friend</font> prevents "
        "<font color=\"#0000ff\">Bravo</font> from stopping "
        "<font color=\"#ff0000\">Alpha</font>'s nuke"
    );

    // Malformed lines with missing fields rejected
    EXPECT_FALSE(parser.ParseLine("25\t630\r\n"));
    EXPECT_FALSE(parser.ParseLine("25\t630\t12\r\n"));
}

TEST(ProtocolParserTest, HandlesResetAndGameOver) {
    LiveStateStore store;
    ProtocolParser parser(store);

    EXPECT_TRUE(parser.ParseLine("16\t100\t11\tAlpha\t#101\t1\tcommander\r\n"));
    EXPECT_TRUE(parser.ParseLine("99\t900000\r\n"));
    EXPECT_TRUE(store.GetSnapshot().game_over);

    EXPECT_TRUE(parser.ParseLine("98\t0\r\n")); // Reset
    auto s = store.GetSnapshot();
    EXPECT_FALSE(s.game_over);
    EXPECT_TRUE(s.in_session);
    EXPECT_TRUE(s.players.empty());
}

TEST(ProtocolParserTest, ParsesNewStatsAndDataTypes) {
    LiveStateStore store;
    ProtocolParser parser(store);

    EXPECT_TRUE(
        parser.ParseLine("16\t100\t11\tAlpha\t#101\t1\tcommander\r\n"));
    EXPECT_TRUE(
        parser.ParseLine("5\t150\t11\t25\t100\t54\t54.0%\r\n"));
    EXPECT_TRUE(
        parser.ParseLine("10\t160\t11\t4\t5\t3\r\n"));
    EXPECT_TRUE(
        parser.ParseLine("29\t170\t11\t2\r\n"));
    EXPECT_TRUE(
        parser.ParseLine("30\t180\t11\t1\r\n"));
    EXPECT_TRUE(
        parser.ParseLine("31\t190\t11\t1/3/-1\r\n"));

    auto s = store.GetSnapshot();
    ASSERT_TRUE(s.players.contains(11));
    const auto& p = s.players[11];
    EXPECT_EQ(p.shots, 25);
    EXPECT_EQ(p.shots_fired, 100);
    EXPECT_EQ(p.shots_hit, 54);
    EXPECT_EQ(p.accuracy, "54.0%");
    EXPECT_EQ(p.missiles, 4);
    EXPECT_EQ(p.missiles_fired, 5);
    EXPECT_EQ(p.missiles_landed, 3);
    EXPECT_EQ(p.nukes_activated, 2);
    EXPECT_EQ(p.nukes_detonated, 1);
    EXPECT_EQ(p.medic_hits, "1/3/-1");
}

TEST(ProtocolParserTest, PlayerProfilePictureDefaultAndFallback) {
    LiveStateStore store;
    ProtocolParser parser(store);

    EXPECT_TRUE(parser.ParseLine("16\t100\t11\tBaden\t#4-1-101\t1\tcommander\r\n"));
    auto s = store.GetSnapshot();
    ASSERT_TRUE(s.players.contains(11));
    EXPECT_EQ(
        s.players[11].picture_url,
        "https://lfstats-modern-images.s3.us-west-1.amazonaws.com/8c3b3ffc-85f7-49aa-a6a0-78ce8b0f658f");

    store.SetDefaultProfilePictureUrl("https://example.com/custom_fallback.png");
    EXPECT_EQ(store.GetDefaultProfilePictureUrl(), "https://example.com/custom_fallback.png");
    s = store.GetSnapshot();
    EXPECT_EQ(s.players[11].picture_url, "https://example.com/custom_fallback.png");
}

TEST(ProtocolParserTest, PlayerProfilePictureFromCompetitionDetails) {
    LiveStateStore store;
    ProtocolParser parser(store);

    std::vector<PlayerDetailsUpdate> details = {
        {
            "4-1-101",
            "Baden",
            "https://example.com/players/baden.png",
            "Baden's Buddies",
            "https://example.com/logos/buddies.png"
        },
        {
            "4-1-102",
            "Sunny",
            "",  // empty picture URL -> should fallback to default
            "Baden's Buddies",
            "https://example.com/logos/buddies.png"
        }
    };
    store.UpdateCompetitionPlayerDetails(details);

    // Player 11 entity ID is "#4-1-101" (with hash)
    EXPECT_TRUE(parser.ParseLine("16\t100\t11\tBaden\t#4-1-101\t1\tcommander\r\n"));
    // Player 12 entity ID is "4-1-102" (without hash)
    EXPECT_TRUE(parser.ParseLine("16\t100\t12\tSunny\t4-1-102\t1\theavy\r\n"));

    auto s = store.GetSnapshot();
    ASSERT_TRUE(s.players.contains(11));
    EXPECT_EQ(s.players[11].picture_url, "https://example.com/players/baden.png");
    EXPECT_EQ(s.players[11].team_name, "Baden's Buddies");
    EXPECT_EQ(s.players[11].team_logo_url, "https://example.com/logos/buddies.png");

    ASSERT_TRUE(s.players.contains(12));
    EXPECT_EQ(s.players[12].picture_url, store.GetDefaultProfilePictureUrl());
    EXPECT_EQ(s.players[12].team_name, "Baden's Buddies");
}

TEST(ProtocolParserTest, PlayerProfilePictureMatchesByNameAndPackSuffix) {
    LiveStateStore store;
    ProtocolParser parser(store);

    std::vector<PlayerDetailsUpdate> details = {
        {
            "#YKcjZx",
            "PlayBudderCraft",
            "https://example.com/budder.png",
            "Armagedd You",
            "https://example.com/logo.png"
        },
        {
            "4-1-105",
            "Cheer",
            "https://example.com/cheer.png",
            "Buddies",
            ""
        }
    };
    store.UpdateCompetitionPlayerDetails(details);

    // Player 13 has a local pack entity ID #201, but name matches "PlayBudderCraft"
    EXPECT_TRUE(parser.ParseLine(
        "16\t100\t13\tPlayBudderCraft\t#201\t1\tcommander\r\n"));
    // Player 14 entity ID is #105, which matches suffix of 4-1-105
    EXPECT_TRUE(parser.ParseLine(
        "16\t100\t14\tCheerLeader\t#105\t1\theavy\r\n"));

    auto s = store.GetSnapshot();
    ASSERT_TRUE(s.players.contains(13));
    EXPECT_EQ(s.players[13].picture_url, "https://example.com/budder.png");
    EXPECT_EQ(s.players[13].team_name, "Armagedd You");

    ASSERT_TRUE(s.players.contains(14));
    EXPECT_EQ(s.players[14].picture_url, "https://example.com/cheer.png");
}

TEST(ProtocolParserTest, PlayerStateParsesOptionalDownByResupplyFlag) {
    LiveStateStore store;
    ProtocolParser parser(store);

    EXPECT_TRUE(parser.ParseLine("16\t0\t1\tAce\t#101\t1\theavy\r\n"));

    // 5-token resupply down -> down_by_resupply = true
    EXPECT_TRUE(parser.ParseLine("9\t1000\t1\t3\t1\r\n"));
    auto s1 = store.GetSnapshot();
    EXPECT_EQ(s1.players[1].state, 3);
    EXPECT_TRUE(s1.players[1].down_by_resupply);

    // 4-token legacy down -> down_by_resupply = false
    EXPECT_TRUE(parser.ParseLine("9\t2000\t1\t3\r\n"));
    auto s2 = store.GetSnapshot();
    EXPECT_EQ(s2.players[1].state, 3);
    EXPECT_FALSE(s2.players[1].down_by_resupply);

    // 5-token non-resupply resettable -> down_by_resupply = false, HP replenished
    EXPECT_TRUE(parser.ParseLine("9\t3000\t1\t2\t0\r\n"));
    auto s3 = store.GetSnapshot();
    EXPECT_EQ(s3.players[1].state, 2);
    EXPECT_FALSE(s3.players[1].down_by_resupply);
    EXPECT_EQ(s3.players[1].hitpoints, 3);

    // Returning to state 0 preserves heavy's 3 hitpoints even without type 7
    EXPECT_TRUE(parser.ParseLine("9\t4000\t1\t0\t0\r\n"));
    auto s4 = store.GetSnapshot();
    EXPECT_EQ(s4.players[1].state, 0);
    EXPECT_FALSE(s4.players[1].down_by_resupply);
    EXPECT_EQ(s4.players[1].hitpoints, 3);
    EXPECT_EQ(s4.players[1].downtime_start_ms, -1);
}

TEST(ProtocolParserTest, PlayerStateTracksDowntimeStartAcrossTransitions) {
    LiveStateStore store;
    ProtocolParser parser(store);

    EXPECT_TRUE(parser.ParseLine("16\t0\t1\tAce\t#101\t1\tscout\r\n"));
    EXPECT_EQ(store.GetSnapshot().players[1].downtime_start_ms, -1);

    // Resupply down starts downtime timer and records a Resupplied border flash
    EXPECT_TRUE(parser.ParseLine("9\t1000\t1\t3\t1\r\n"));
    EXPECT_EQ(store.GetSnapshot().players[1].downtime_start_ms, 1000);
    ASSERT_FALSE(store.GetSnapshot().players[1].hit_border_flashes.empty());
    EXPECT_EQ(
        store.GetSnapshot().players[1].hit_border_flashes.back().category,
        HitBorderCategory::Resupplied);

    // Zapped while in resupply restarts downtime at event time
    EXPECT_TRUE(parser.ParseLine("9\t2500\t1\t3\t0\r\n"));
    EXPECT_EQ(store.GetSnapshot().players[1].downtime_start_ms, 2500);
    EXPECT_EQ(
        store.GetSnapshot().players[1].hit_border_flashes.back().category,
        HitBorderCategory::Other);

    // Transitioning 3 -> 2 (resettable) preserves original downtime_start_ms
    EXPECT_TRUE(parser.ParseLine("9\t6500\t1\t2\t0\r\n"));
    EXPECT_EQ(store.GetSnapshot().players[1].downtime_start_ms, 2500);

    // Resetting while resettable (2 -> 3) restarts downtime timer
    EXPECT_TRUE(parser.ParseLine("9\t8000\t1\t3\t0\r\n"));
    EXPECT_EQ(store.GetSnapshot().players[1].downtime_start_ms, 8000);

    // Returning up clears downtime_start_ms
    EXPECT_TRUE(parser.ParseLine("9\t16000\t1\t0\t0\r\n"));
    EXPECT_EQ(store.GetSnapshot().players[1].downtime_start_ms, -1);
}

TEST(ProtocolParserTest, ParsesPlayerEventsWithReplacementAndIsolation) {
    LiveStateStore store;
    ProtocolParser parser(store);

    EXPECT_TRUE(parser.ParseLine("32\t1000\t11\t1\tZapped Player2\r\n"));
    EXPECT_TRUE(parser.ParseLine("32\t1500\t11\t1\tZapped x2 Player2\r\n"));
    EXPECT_TRUE(parser.ParseLine("32\t2000\t12\t2\tActivated rapid fire\r\n"));
    EXPECT_FALSE(parser.ParseLine("32\t2000\t12\t2\r\n"));

    const auto snap = store.GetSnapshot();
    ASSERT_EQ(snap.players.at(11).player_events.size(), 1u);
    EXPECT_EQ(snap.players.at(11).player_events[0].id, 1);
    EXPECT_EQ(snap.players.at(11).player_events[0].timestamp_ms, 1500);
    EXPECT_EQ(
        snap.players.at(11).player_events[0].formatted_message,
        "Zapped x2 Player2");

    ASSERT_EQ(snap.players.at(12).player_events.size(), 1u);
    EXPECT_EQ(
        snap.players.at(12).player_events[0].formatted_message,
        "Activated rapid fire");
}

