#include <gtest/gtest.h>
#include <filesystem>
#include "live_renderer/state/replay_store.hpp"

namespace live_renderer {
namespace {

class ReplayStoreTest : public ::testing::Test {
protected:
    void SetUp() override {
        test_dir_ = "test_replay_store_tmp";
        std::error_code ec;
        std::filesystem::remove_all(test_dir_, ec);
    }

    void TearDown() override {
        std::error_code ec;
        std::filesystem::remove_all(test_dir_, ec);
    }

    std::string test_dir_;
};

GameStateSnapshot MakeSampleSnapshot(
    uint64_t version,
    int64_t latest_event_ms,
    int team1_score,
    int player1_score) {
    GameStateSnapshot snap;
    snap.version = version;
    snap.game_session_id = 42;
    snap.in_session = true;
    snap.game_over = false;
    snap.game_type = "SM5";
    snap.max_game_length_seconds = 900;
    snap.game_start_time_local_ms = 10000;
    snap.latest_event_time_ms = latest_event_ms;
    snap.center_id = "c1";
    snap.center_name = "Syracuse";
    snap.competition_slug = "trios_2026";
    snap.competition_name = "Trios 2026";

    TeamSnapshot t1;
    t1.id = 1;
    t1.name = "Red";
    t1.rgb = "#ff0000";
    t1.score = team1_score;
    t1.player_ids = {101};
    snap.teams[1] = t1;

    PlayerSnapshot p1;
    p1.id = 101;
    p1.name = "Alice";
    p1.entity_id = "#101";
    p1.team_id = 1;
    p1.role = "Commander";
    p1.score = player1_score;
    p1.lives = 12;
    p1.shots = 25;
    p1.missiles = 3;
    p1.special_points = 40;
    p1.hitpoints = 3;
    p1.state = 3;
    p1.has_rapid_fire = true;
    p1.downtime_start_ms = 14000;
    p1.downtime_duration_ms = 8000;
    p1.hit_border_flashes.push_back(
        HitBorderFlash{14000, HitBorderCategory::ZappedHp, true});
    p1.player_events.push_back(ImportantEventItem{1, latest_event_ms, "Zap!"});

    MemberDetails md;
    md.request_id = 7;
    MemberCentreDetails mc;
    mc.name = "Syracuse";
    mc.codename = "Alice";
    mc.missions = 55;
    md.centres.push_back(mc);
    p1.member_details = md;

    PlayerSm5RoleStats sm5;
    sm5.ipl_id = "#101";
    sm5.roles.push_back({"commander", 80});
    p1.sm5_role_stats = sm5;

    PlayerCompetitionRoleStats comp_stats;
    comp_stats.competition_slug = "trios_2026";
    comp_stats.role = "commander";
    comp_stats.games = 5;
    comp_stats.avg_hit_diff = 2.5;
    comp_stats.highest_score = 13500;
    p1.competition_role_stats = comp_stats;

    snap.players[101] = p1;

    TargetSnapshot target;
    target.id = 500;
    target.name = "Base";
    target.rgb = "#00ff00";
    snap.targets[500] = target;

    snap.team_rankings = {1};
    snap.player_rankings_by_team[1] = {101};
    snap.event_scroller.push_back({latest_event_ms, "Event text"});
    snap.important_events.push_back({2, latest_event_ms, "Important!"});
    snap.momentum_history.push_back({latest_event_ms, team1_score});
    snap.focus_player_ids = {101};

    ScheduledGame sg("R1 M1 G1", {"Red", "Blue"});
    sg.SetTeamScores(std::vector<int>{team1_score, 100});
    snap.competition_schedule.push_back(sg);
    return snap;
}

TEST_F(ReplayStoreTest, DisabledByDefaultAndIgnoresRecords) {
    ReplayStore store(test_dir_);
    EXPECT_FALSE(store.IsEnabled());
    EXPECT_EQ(store.GetBufferDurationSeconds(), GlobalConfig::kDefaultReplayBufferSeconds);

    const auto snap = MakeSampleSnapshot(1, 1000, 100, 50);
    EXPECT_FALSE(store.RecordIfChanged(snap, 10000));
    EXPECT_EQ(store.GetEntryCount(), 0u);
}

TEST_F(ReplayStoreTest, RecordsOnlyOnVersionChangeAndRoundTripsFullState) {
    ReplayStore store(test_dir_);
    store.SetEnabled(true);

    const auto snap1 = MakeSampleSnapshot(10, 5000, 1200, 600);
    EXPECT_TRUE(store.RecordIfChanged(snap1, 15000));
    EXPECT_FALSE(store.RecordIfChanged(snap1, 15100));
    EXPECT_EQ(store.GetEntryCount(), 1u);

    GameStateSnapshot loaded;
    ASSERT_TRUE(store.GetSnapshotAt(15000, loaded));
    EXPECT_EQ(loaded.version, 10u);
    EXPECT_EQ(loaded.game_session_id, 42u);
    EXPECT_EQ(loaded.center_name, "Syracuse");
    EXPECT_EQ(loaded.competition_slug, "trios_2026");
    ASSERT_EQ(loaded.teams.count(1), 1u);
    EXPECT_EQ(loaded.teams.at(1).score, 1200);
    ASSERT_EQ(loaded.players.count(101), 1u);
    const auto& lp = loaded.players.at(101);
    EXPECT_EQ(lp.name, "Alice");
    EXPECT_EQ(lp.score, 600);
    EXPECT_TRUE(lp.has_rapid_fire);
    ASSERT_TRUE(lp.member_details.has_value());
    EXPECT_EQ(lp.member_details->centres.front().missions, 55);
    ASSERT_TRUE(lp.sm5_role_stats.has_value());
    EXPECT_EQ(lp.sm5_role_stats->roles.front().games, 80);
    ASSERT_TRUE(lp.competition_role_stats.has_value());
    EXPECT_DOUBLE_EQ(*lp.competition_role_stats->avg_hit_diff, 2.5);
    EXPECT_EQ(*lp.competition_role_stats->highest_score, 13500);
    ASSERT_EQ(lp.hit_border_flashes.size(), 1u);
    EXPECT_EQ(lp.hit_border_flashes.front().category, HitBorderCategory::ZappedHp);
    ASSERT_EQ(loaded.competition_schedule.size(), 1u);
    EXPECT_EQ(loaded.competition_schedule.front().GetGameName(), "R1 M1 G1");
}

TEST_F(ReplayStoreTest, SeeksAndReplaysFromEarlierMomentWithShiftedTimers) {
    ReplayStore store(test_dir_);
    store.SetEnabled(true);

    // Record 3 state changes at steady times 20000, 22000, 25000
    EXPECT_TRUE(store.RecordIfChanged(MakeSampleSnapshot(1, 10000, 100, 50), 20000));
    EXPECT_TRUE(store.RecordIfChanged(MakeSampleSnapshot(2, 12000, 250, 150), 22000));
    EXPECT_TRUE(store.RecordIfChanged(MakeSampleSnapshot(3, 15000, 400, 300), 25000));

    GameStateSnapshot seeked;
    ASSERT_TRUE(store.GetSnapshotAt(23500, seeked));
    EXPECT_EQ(seeked.version, 2u);
    EXPECT_EQ(seeked.teams.at(1).score, 250);

    GameStateSnapshot offset_seek;
    ASSERT_TRUE(store.GetSnapshotAtOffsetFromLatest(2000, offset_seek));
    EXPECT_EQ(offset_seek.version, 2u);

    // Start replay from 21000 (which maps to entry 1 at 20000) when wall clock is 30000
    ASSERT_TRUE(store.StartReplayFrom(21000, 30000));
    EXPECT_TRUE(store.IsReplaying());

    GameStateSnapshot frame;
    // At wall=30000, playback_steady=21000 -> entry 1, delta=9000
    ASSERT_TRUE(store.GetCurrentReplayState(30000, frame));
    EXPECT_EQ(frame.version, 1u);
    EXPECT_EQ(frame.game_start_time_local_ms, 10000 + 9000);
    EXPECT_EQ(frame.players.at(101).downtime_start_ms, 14000 + 9000);

    // At wall=31500, playback_steady=22500 -> advances to entry 2, delta=9000
    ASSERT_TRUE(store.GetCurrentReplayState(31500, frame));
    EXPECT_EQ(frame.version, 2u);
    EXPECT_EQ(frame.teams.at(1).score, 250);

    // At wall=35000, playback_steady=26000 -> advances to entry 3
    ASSERT_TRUE(store.GetCurrentReplayState(35000, frame));
    EXPECT_EQ(frame.version, 3u);
    EXPECT_EQ(frame.teams.at(1).score, 400);

    store.StopReplay();
    EXPECT_FALSE(store.IsReplaying());
}

TEST_F(ReplayStoreTest, RotatesAndPrunesExpiredChunksFromDisk) {
    ReplayStore store(test_dir_);
    store.SetBufferDurationSeconds(60);
    store.SetEnabled(true);

    // Record across 4 chunks (kChunkDurationMs = 30000):
    // t=10000 (chunk 1), t=45000 (chunk 2), t=80000 (chunk 3), t=120000 (chunk 4)
    EXPECT_TRUE(store.RecordIfChanged(MakeSampleSnapshot(1, 1000, 10, 5), 10000));
    EXPECT_TRUE(store.RecordIfChanged(MakeSampleSnapshot(2, 2000, 20, 10), 45000));
    EXPECT_TRUE(store.RecordIfChanged(MakeSampleSnapshot(3, 3000, 30, 15), 80000));
    EXPECT_TRUE(store.RecordIfChanged(MakeSampleSnapshot(4, 4000, 40, 20), 120000));

    // Cutoff at t=120000 with 60s buffer is 60000.
    // Chunk 1 (10000) is expired and chunk 2 starts at 45000 <= 60000, so chunk 1 is pruned.
    EXPECT_LT(store.GetChunkCount(), 4u);
    EXPECT_EQ(store.GetOldestTimestampMs(), 45000);
    EXPECT_EQ(store.GetLatestTimestampMs(), 120000);

    // Disabling removes all chunks
    store.SetEnabled(false);
    EXPECT_EQ(store.GetEntryCount(), 0u);
    EXPECT_EQ(store.GetChunkCount(), 0u);
}

}  // namespace
}  // namespace live_renderer
