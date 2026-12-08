#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <future>
#include <thread>
#include <vector>
#include <yaml-cpp/yaml.h>

#include "live_renderer/lfstats/competition_info.hpp"
#include "live_renderer/lfstats/lfstats_fetcher.hpp"

namespace live_renderer {
namespace {

TEST(CompetitionInfoTest, ConstructorAndAccessors) {
    CompetitionInfo comp;
    EXPECT_TRUE(comp.GetName().empty());
    EXPECT_TRUE(comp.GetSlug().empty());

    comp.SetName("Syracuse Trios 2026");
    comp.SetSlug("syracuse_trios_2026");
    EXPECT_EQ(comp.GetName(), "Syracuse Trios 2026");
    EXPECT_EQ(comp.GetSlug(), "syracuse_trios_2026");

    CompetitionInfo comp2("Syracuse Trios 2026", "syracuse_trios_2026");
    EXPECT_EQ(comp, comp2);

    CompetitionInfo comp3("Other", "other");
    EXPECT_NE(comp, comp3);
}

TEST(LFStatsFetcherTest, DefaultOptionsAndSetters) {
    LFStatsFetcher fetcher;
    EXPECT_FALSE(fetcher.IsTestMode());
    EXPECT_EQ(fetcher.GetTestDataDir(), "tests/fixtures/lfstats");
    EXPECT_EQ(fetcher.GetBaseUrl(), "https://lfstats.com/api");
    EXPECT_EQ(fetcher.GetTimeoutMs(), 10000);
    EXPECT_EQ(fetcher.GetUserAgent(), "lfdata/1.0");

    fetcher.SetTestMode(true);
    fetcher.SetTestDataDir("custom/fixtures");
    fetcher.SetBaseUrl("https://example.com/api");
    fetcher.SetTimeoutMs(5000);
    fetcher.SetUserAgent("custom/2.0");

    EXPECT_TRUE(fetcher.IsTestMode());
    EXPECT_EQ(fetcher.GetTestDataDir(), "custom/fixtures");
    EXPECT_EQ(fetcher.GetBaseUrl(), "https://example.com/api");
    EXPECT_EQ(fetcher.GetTimeoutMs(), 5000);
    EXPECT_EQ(fetcher.GetUserAgent(), "custom/2.0");
}

TEST(LFStatsFetcherTest, DefaultTestDataPathsAndResolver) {
    const auto& default_paths = LFStatsFetcher::GetDefaultTestDataPaths();
    EXPECT_FALSE(default_paths.empty());

    // Resolve without preferred path should find an existing default path with competitions
    std::string resolved = LFStatsFetcher::ResolveDefaultTestDataDir();
    EXPECT_FALSE(resolved.empty());

    // Preferred path that exists is preserved
    std::string custom_resolved = LFStatsFetcher::ResolveDefaultTestDataDir("tests/fixtures/lfstats");
    EXPECT_EQ(custom_resolved, "tests/fixtures/lfstats");
}

TEST(LFStatsFetcherTest, FetchCompetitionsTestMode) {
    LFStatsFetcher fetcher(true, "tests/fixtures/lfstats");
    auto competitions = fetcher.FetchCompetitions();

    ASSERT_EQ(competitions.size(), 2u);
    EXPECT_EQ(competitions[0].GetSlug(), "syracuse_trios_2026");
    EXPECT_EQ(competitions[0].GetName(), "Syracuse Trios 2026");
    EXPECT_EQ(competitions[1].GetSlug(), "internationals_2026");
    EXPECT_EQ(competitions[1].GetName(), "Internationals 2026");

    auto alias = fetcher.FetchAllCompetitions();
    EXPECT_EQ(competitions, alias);
}

TEST(LFStatsFetcherTest, FetchCompetitionScheduleTestMode) {
    LFStatsFetcher fetcher(true, "tests/fixtures/lfstats");
    auto schedule = fetcher.FetchCompetitionSchedule("syracuse_trios_2026");

    ASSERT_EQ(schedule.size(), 5u);

    const auto& g1 = schedule[0];
    EXPECT_EQ(g1.GetGameName(), "R1 M1 G1");
    ASSERT_TRUE(g1.GetRoundNumber().has_value());
    EXPECT_EQ(*g1.GetRoundNumber(), 1);
    ASSERT_TRUE(g1.GetMatchNumber().has_value());
    EXPECT_EQ(*g1.GetMatchNumber(), 1);
    ASSERT_TRUE(g1.GetGameNumber().has_value());
    EXPECT_EQ(*g1.GetGameNumber(), 1);
    EXPECT_EQ(g1.GetStageIndicator(), "G");

    ASSERT_EQ(g1.GetTeamNames().size(), 2u);
    EXPECT_EQ(g1.GetTeamNames()[0],
              "Baden's Overly Optimistic Buddies & Fireball Friends");
    EXPECT_EQ(g1.GetTeamNames()[1],
              "Death By Budder Knife & Still Expendable");

    ASSERT_TRUE(g1.GetTeamScores().has_value());
    ASSERT_EQ(g1.GetTeamScores()->size(), 2u);
    EXPECT_EQ((*g1.GetTeamScores())[0], 41172);
    EXPECT_EQ((*g1.GetTeamScores())[1], 11229);
    EXPECT_TRUE(g1.IsComplete());

    ASSERT_TRUE(g1.GetScoreDifferential().has_value());
    EXPECT_EQ(*g1.GetScoreDifferential(), 29943);

    ASSERT_TRUE(g1.GetActualStartTimeMs().has_value());
    EXPECT_GT(*g1.GetActualStartTimeMs(), 0LL);

    auto alias = fetcher.FetchSchedule("syracuse_trios_2026");
    EXPECT_EQ(schedule, alias);

    auto tournament_alias =
        fetcher.FetchTournamentSchedule("syracuse_trios_2026");
    EXPECT_EQ(schedule, tournament_alias);
}

TEST(LFStatsFetcherTest, FetchCompetitionScheduleInternationals2026TestMode) {
    LFStatsFetcher fetcher(true, "tests/fixtures/lfstats");
    auto schedule = fetcher.FetchCompetitionSchedule("internationals_2026");

    ASSERT_EQ(schedule.size(), 5u);

    // Games 1-3 have scores and are complete
    EXPECT_EQ(schedule[0].GetGameName(), "R1 M1 G1");
    ASSERT_TRUE(schedule[0].GetTeamScores().has_value());
    EXPECT_EQ((*schedule[0].GetTeamScores())[0], 44452);
    EXPECT_EQ((*schedule[0].GetTeamScores())[1], 28130);
    EXPECT_TRUE(schedule[0].IsComplete());

    EXPECT_EQ(schedule[1].GetGameName(), "R1 M2 G1");
    EXPECT_TRUE(schedule[1].IsComplete());

    EXPECT_EQ(schedule[2].GetGameName(), "R1 M3 G1");
    EXPECT_TRUE(schedule[2].IsComplete());

    // Games 4-5 have no results yet
    const auto& g4 = schedule[3];
    EXPECT_EQ(g4.GetGameName(), "R1 M4 G1");
    EXPECT_FALSE(g4.GetTeamScores().has_value());
    EXPECT_FALSE(g4.GetScoreDifferential().has_value());
    EXPECT_FALSE(g4.GetActualStartTimeMs().has_value());
    EXPECT_FALSE(g4.IsComplete());

    const auto& g5 = schedule[4];
    EXPECT_EQ(g5.GetGameName(), "R1 M1 G2");
    EXPECT_FALSE(g5.GetTeamScores().has_value());
    EXPECT_FALSE(g5.GetScoreDifferential().has_value());
    EXPECT_FALSE(g5.GetActualStartTimeMs().has_value());
    EXPECT_FALSE(g5.IsComplete());
}

TEST(LFStatsFetcherTest, FetchFromTestCompetitionsDataset) {
    LFStatsFetcher fetcher(true, "tests/fixtures/test_competitions");

    auto comps = fetcher.FetchCompetitions();
    ASSERT_EQ(comps.size(), 2u);
    EXPECT_EQ(comps[0].GetSlug(), "syracuse_trios_2026");
    EXPECT_EQ(comps[1].GetSlug(), "internationals_2026");

    auto intl_sched = fetcher.FetchCompetitionSchedule("internationals_2026");
    ASSERT_EQ(intl_sched.size(), 5u);
    EXPECT_FALSE(intl_sched[3].IsComplete());
    EXPECT_FALSE(intl_sched[4].IsComplete());

    auto syr_sched = fetcher.FetchCompetitionSchedule("syracuse_trios_2026");
    ASSERT_EQ(syr_sched.size(), 5u);
    for (const auto& g : syr_sched) {
        EXPECT_TRUE(g.IsComplete());
        EXPECT_TRUE(g.GetTeamScores().has_value());
    }
}

TEST(LFStatsFetcherTest, InvalidCompetitionSlugThrows) {
    LFStatsFetcher fetcher(true, "tests/fixtures/lfstats");

    EXPECT_THROW(fetcher.FetchCompetitionSchedule(""), std::invalid_argument);
    EXPECT_THROW(
        fetcher.FetchCompetitionSchedule("   "), std::invalid_argument);
    EXPECT_THROW(
        fetcher.FetchCompetitionSchedule("non_existent_competition"),
        std::runtime_error);
}

TEST(LFStatsFetcherTest, CustomHttpTransportMocking) {
    LFStatsFetcher fetcher(false);
    fetcher.SetBaseUrl("https://mockapi.local");

    fetcher.SetHttpTransport([](
        const std::string& url,
        const std::string& user_agent,
        int64_t timeout_ms) -> std::string {
        (void)user_agent;
        (void)timeout_ms;
        if (url == "https://mockapi.local/competitions") {
            return R"({"data":[{"name":"Winter Cup","slug":"winter_cup"}]})";
        }
        if (url == "https://mockapi.local/competitions/winter_cup/schedule") {
            return R"([{"gameName":"R1 M1 G1",)"
                   R"("scheduledStartTime":"2026-12-01T10:00:00.000Z",)"
                   R"("team1Name":"Alpha","team2Name":"Beta",)"
                   R"("team1Score":15000,"team2Score":12000}])";
        }
        throw std::runtime_error("Not found");
    });

    auto competitions = fetcher.FetchCompetitions();
    ASSERT_EQ(competitions.size(), 1u);
    EXPECT_EQ(competitions[0].GetName(), "Winter Cup");
    EXPECT_EQ(competitions[0].GetSlug(), "winter_cup");

    auto schedule = fetcher.FetchCompetitionSchedule("winter_cup");
    ASSERT_EQ(schedule.size(), 1u);
    EXPECT_EQ(schedule[0].GetGameName(), "R1 M1 G1");
    EXPECT_EQ(schedule[0].GetTeamNames()[0], "Alpha");
    EXPECT_EQ(schedule[0].GetTeamNames()[1], "Beta");
    ASSERT_TRUE(schedule[0].GetScoreDifferential().has_value());
    EXPECT_EQ(*schedule[0].GetScoreDifferential(), 3000);
}

TEST(LFStatsFetcherTest, AsyncFuturesNonBlocking) {
    LFStatsFetcher fetcher(true, "tests/fixtures/lfstats");

    auto fut_comps = fetcher.FetchCompetitionsAsync();
    auto fut_sched = fetcher.FetchCompetitionScheduleAsync(
        "syracuse_trios_2026");

    ASSERT_TRUE(fut_comps.valid());
    ASSERT_TRUE(fut_sched.valid());

    auto comps = fut_comps.get();
    EXPECT_EQ(comps.size(), 2u);

    auto sched = fut_sched.get();
    EXPECT_EQ(sched.size(), 5u);
}

TEST(LFStatsFetcherTest, AsyncCallbacksNonBlocking) {
    LFStatsFetcher fetcher(true, "tests/fixtures/lfstats");

    std::promise<std::vector<CompetitionInfo>> promise_comps;
    auto future_comps = promise_comps.get_future();
    fetcher.FetchCompetitionsAsync(
        [&promise_comps](
            const std::vector<CompetitionInfo>& result,
            const std::string& error) {
            EXPECT_TRUE(error.empty());
            promise_comps.set_value(result);
        });

    std::promise<std::vector<ScheduledGame>> promise_sched;
    auto future_sched = promise_sched.get_future();
    fetcher.FetchCompetitionScheduleAsync(
        "syracuse_trios_2026",
        [&promise_sched](
            const std::vector<ScheduledGame>& result,
            const std::string& error) {
            EXPECT_TRUE(error.empty());
            promise_sched.set_value(result);
        });

    auto comps = future_comps.get();
    EXPECT_EQ(comps.size(), 2u);

    auto sched = future_sched.get();
    EXPECT_EQ(sched.size(), 5u);
}

TEST(LFStatsFetcherTest, ConcurrentMultipleRequests) {
    LFStatsFetcher fetcher(true, "tests/fixtures/lfstats");

    constexpr int kNumRequests = 16;
    std::vector<std::future<std::vector<ScheduledGame>>> futures;
    futures.reserve(kNumRequests);

    for (int i = 0; i < kNumRequests; ++i) {
        futures.push_back(
            fetcher.FetchCompetitionScheduleAsync("syracuse_trios_2026"));
    }

    for (auto& fut : futures) {
        auto result = fut.get();
        EXPECT_EQ(result.size(), 5u);
    }
}

TEST(LFStatsFetcherTest, ApiKeyConfiguration) {
    LFStatsFetcher fetcher;
    EXPECT_TRUE(fetcher.GetApiKey().empty());

    fetcher.SetApiKey("my_test_api_key_456");
    EXPECT_EQ(fetcher.GetApiKey(), "my_test_api_key_456");
}

TEST(LFStatsFetcherTest, HttpTransportWithKeyReceivesApiKey) {
    LFStatsFetcher fetcher;
    fetcher.SetTestMode(false);
    fetcher.SetApiKey("secret_token_xyz");

    std::string captured_url;
    std::string captured_ua;
    std::string captured_key;
    int64_t captured_timeout = 0;

    fetcher.SetHttpTransport(
        [&](const std::string& url,
            const std::string& user_agent,
            const std::string& api_key,
            int64_t timeout_ms) -> std::string {
            captured_url = url;
            captured_ua = user_agent;
            captured_key = api_key;
            captured_timeout = timeout_ms;
            return "[]";
        });

    auto comps = fetcher.FetchCompetitions();
    EXPECT_TRUE(comps.empty());
    EXPECT_EQ(captured_url, "https://lfstats.com/api/competitions");
    EXPECT_EQ(captured_ua, "lfdata/1.0");
    EXPECT_EQ(captured_key, "secret_token_xyz");
    EXPECT_EQ(captured_timeout, 10000);
}

TEST(LFStatsFetcherTest, FetchCompetitionTeamsTestMode) {
    LFStatsFetcher fetcher(true, "tests/fixtures/lfstats");
    auto teams = fetcher.FetchCompetitionTeams("syracuse_trios_2026");

    ASSERT_EQ(teams.size(), 4u);
    EXPECT_EQ(teams[0].GetName(), "Baden's Overly Optimistic Buddies");
    EXPECT_EQ(teams[0].GetSlug(), "baden_s_overly_optimistic_buddies");
    EXPECT_EQ(teams[0].GetLogoUrl(), "https://example.com/logos/boob.png");
    ASSERT_EQ(teams[0].GetPlayers().size(), 3u);
    EXPECT_EQ(teams[0].GetPlayers()[0], "Baden");
    EXPECT_EQ(teams[0].GetPlayers()[1], "Sunny");
    EXPECT_EQ(teams[0].GetPlayers()[2], "Cheer");

    EXPECT_EQ(teams[2].GetName(), "Death By Budder Knife");
    EXPECT_FALSE(teams[2].GetLogoUrl().empty());
    EXPECT_EQ(teams[2].GetPlayers().size(), 3u);

    auto alias = fetcher.FetchTeams("syracuse_trios_2026");
    EXPECT_EQ(teams.size(), alias.size());
}

TEST(LFStatsFetcherTest, FetchCompetitionTeamsEmptySlugThrows) {
    LFStatsFetcher fetcher(true, "tests/fixtures/lfstats");
    EXPECT_THROW(fetcher.FetchCompetitionTeams(""), std::invalid_argument);
    EXPECT_THROW(fetcher.FetchCompetitionTeams("   "), std::invalid_argument);
}

TEST(LFStatsFetcherTest, FetchCompetitionTeamsAsyncFuturesAndCallbacks) {
    LFStatsFetcher fetcher(true, "tests/fixtures/lfstats");

    auto future = fetcher.FetchCompetitionTeamsAsync("syracuse_trios_2026");
    auto teams = future.get();
    EXPECT_EQ(teams.size(), 4u);

    std::promise<std::vector<CompetitionTeam>> promise;
    auto cb_future = promise.get_future();
    fetcher.FetchCompetitionTeamsAsync(
        "syracuse_trios_2026",
        [&promise](
            const std::vector<CompetitionTeam>& result,
            const std::string& error) {
            EXPECT_TRUE(error.empty());
            promise.set_value(result);
        });

    auto cb_teams = cb_future.get();
    EXPECT_EQ(cb_teams.size(), 4u);
}

TEST(LFStatsFetcherTest, FetchCompetitionPlayerDetailsTestMode) {
    LFStatsFetcher fetcher(true, "tests/fixtures/lfstats");
    auto players = fetcher.FetchCompetitionPlayerDetails("syracuse_trios_2026");

    ASSERT_EQ(players.size(), 12u);
    EXPECT_EQ(players[0].entity_id, "4-1-101");
    EXPECT_EQ(players[0].player_name, "Baden");
    EXPECT_EQ(players[0].picture_url, "https://example.com/players/baden.png");
    EXPECT_EQ(players[0].team_name, "Baden's Overly Optimistic Buddies");
    EXPECT_EQ(players[0].team_logo_url, "https://example.com/logos/boob.png");

    EXPECT_EQ(players[1].entity_id, "4-1-102");
    EXPECT_EQ(players[1].player_name, "Sunny");
    EXPECT_TRUE(players[1].picture_url.empty());
}

TEST(LFStatsFetcherTest, FetchCompetitionPlayerDetailsAsyncFuturesAndCallbacks) {
    LFStatsFetcher fetcher(true, "tests/fixtures/lfstats");

    auto future = fetcher.FetchCompetitionPlayerDetailsAsync("syracuse_trios_2026");
    auto players = future.get();
    EXPECT_EQ(players.size(), 12u);

    std::promise<std::vector<CompetitionPlayerInfo>> promise;
    auto cb_future = promise.get_future();
    fetcher.FetchCompetitionPlayerDetailsAsync(
        "syracuse_trios_2026",
        [&promise](
            const std::vector<CompetitionPlayerInfo>& result,
            const std::string& error) {
            EXPECT_TRUE(error.empty());
            promise.set_value(result);
        });

    auto cb_players = cb_future.get();
    EXPECT_EQ(cb_players.size(), 12u);
}

TEST(LFStatsFetcherTest, AuthErrorReportsMissingAndIncorrectApiKey) {
    LFStatsFetcherOptions opts;
    opts.test_mode = false;
    opts.base_url = "https://lfstats.com/api";
    LFStatsFetcher fetcher(opts);

    fetcher.SetHttpTransport(
        [](const std::string& url,
           const std::string&,
           const std::string&,
           int64_t) -> std::string {
            throw std::runtime_error("HTTP 401 from " + url);
        });

    // Missing API key
    testing::internal::CaptureStderr();
    try {
        fetcher.FetchCompetitions();
        FAIL() << "Expected std::runtime_error for HTTP 401";
    } catch (const std::runtime_error& e) {
        std::string err_msg = e.what();
        EXPECT_NE(err_msg.find("missing"), std::string::npos);
    }
    std::string stderr_missing = testing::internal::GetCapturedStderr();
    EXPECT_NE(stderr_missing.find("missing"), std::string::npos);

    // Incorrect API key
    fetcher.SetApiKey("wrong_key_123");
    testing::internal::CaptureStderr();
    try {
        fetcher.FetchCompetitions();
        FAIL() << "Expected std::runtime_error for HTTP 401";
    } catch (const std::runtime_error& e) {
        std::string err_msg = e.what();
        EXPECT_NE(err_msg.find("incorrect or unauthorized"), std::string::npos);
    }
    std::string stderr_wrong = testing::internal::GetCapturedStderr();
    EXPECT_NE(stderr_wrong.find("incorrect or unauthorized"), std::string::npos);
}

TEST(LFStatsFetcherTest, BuildAndParsePlayerSm5RoleStats) {
    const std::string body =
        LFStatsFetcher::BuildPlayerSm5RoleStatsRequestBody(
            {"#1234567", "4-19-1137"});
    YAML::Node req = YAML::Load(body);
    ASSERT_TRUE(req["players"].IsSequence());
    ASSERT_EQ(req["players"].size(), 2u);
    EXPECT_EQ(req["players"][0].as<std::string>(), "#1234567");
    EXPECT_EQ(req["players"][1].as<std::string>(), "4-19-1137");
    EXPECT_EQ(req["scope"]["game_type"].as<std::string>(), "sm5");
    ASSERT_EQ(req["breakdown"].size(), 1u);
    EXPECT_EQ(req["breakdown"][0].as<std::string>(), "position");

    const std::string raw_resp = R"({
        "data": {
            "players": [
                {
                    "ipl_id": "#1234567",
                    "member_id": "4-19-1137",
                    "callsign": "SHRAPNEL",
                    "overall": { "games": 450 },
                    "breakdown": [
                        { "position": "ammo", "games": 30 },
                        { "position": "commander", "games": 300 },
                        { "position": "scout", "games": 120 },
                        { "position": "medic", "games": 0 }
                    ]
                }
            ]
        }
    })";

    const auto parsed = LFStatsFetcher::ParsePlayerSm5RoleStatsJson(raw_resp);
    ASSERT_EQ(parsed.size(), 1u);
    EXPECT_EQ(parsed[0].ipl_id, "#1234567");
    EXPECT_EQ(parsed[0].member_id, "4-19-1137");
    EXPECT_EQ(parsed[0].callsign, "SHRAPNEL");
    ASSERT_EQ(parsed[0].roles.size(), 3u);
    EXPECT_EQ(parsed[0].roles[0].role, "commander");
    EXPECT_EQ(parsed[0].roles[0].games, 300);
    EXPECT_EQ(parsed[0].roles[1].role, "scout");
    EXPECT_EQ(parsed[0].roles[1].games, 120);
    EXPECT_EQ(parsed[0].roles[2].role, "ammo");
    EXPECT_EQ(parsed[0].roles[2].games, 30);
}

TEST(LFStatsFetcherTest, FetchPlayerSm5RoleStatsBatchingAnd404Fallback) {
    LFStatsFetcherOptions opts;
    opts.test_mode = false;
    opts.base_url = "https://lfstats.com/api";
    opts.api_key = "query_key_123";
    LFStatsFetcher fetcher(opts);

    std::vector<std::vector<std::string>> seen_batches;
    fetcher.SetHttpPostTransport(
        [&](const std::string& url,
            const std::string& body,
            const std::string&,
            const std::string& api_key,
            int64_t) -> std::string {
            EXPECT_EQ(url, "https://lfstats.com/api/query/v1/player_stats");
            EXPECT_EQ(api_key, "query_key_123");
            YAML::Node req = YAML::Load(body);
            std::vector<std::string> ids;
            for (size_t i = 0; i < req["players"].size(); ++i) {
                ids.push_back(req["players"][i].as<std::string>());
            }
            seen_batches.push_back(ids);

            for (const auto& id : ids) {
                if (id == "#unknown") {
                    throw std::runtime_error("HTTP 404 from " + url);
                }
            }
            std::string json = "{\"data\":{\"players\":[";
            for (size_t i = 0; i < ids.size(); ++i) {
                if (i > 0) json += ",";
                json += "{\"ipl_id\":\"" + ids[i] +
                        "\",\"breakdown\":[{\"position\":\"commander\","
                        "\"games\":10}]}";
            }
            json += "]}}";
            return json;
        });

    // 11 players -> chunked into 10 + 1; #unknown in chunk 1 triggers fallback
    std::vector<std::string> input_ids = {
        "#p1", "#p2", "#p3", "#p4", "#p5",
        "#p6", "#p7", "#p8", "#p9", "#unknown",
        "#p11"
    };
    const auto results = fetcher.FetchPlayerSm5RoleStats(input_ids);
    // 10 valid players succeed, #unknown is skipped cleanly
    ASSERT_EQ(results.size(), 10u);
    EXPECT_GE(seen_batches.size(), 12u);
    EXPECT_EQ(seen_batches[0].size(), 10u);
}

TEST(LFStatsFetcherTest, FetchPlayerSm5RoleStatsTestModeAndAsync) {
    const std::filesystem::path temp_dir = "test_lfstats_query_temp";
    std::filesystem::create_directories(temp_dir / "query");
    {
        std::ofstream out(temp_dir / "query" / "player_stats.json");
        out << R"({
            "data": {
                "players": [
                    {
                        "ipl_id": "#abc123",
                        "member_id": "4-19-100",
                        "callsign": "Alpha",
                        "breakdown": [
                            { "position": "heavy", "games": 55 },
                            { "position": "commander", "games": 200 }
                        ]
                    },
                    {
                        "ipl_id": "#def456",
                        "member_id": "4-19-200",
                        "callsign": "Beta",
                        "breakdown": [
                            { "position": "medic", "games": 40 }
                        ]
                    }
                ]
            }
        })";
    }

    LFStatsFetcher fetcher(true, temp_dir.string());
    auto fut = fetcher.FetchPlayerSm5RoleStatsAsync({"#abc123"});
    const auto sync_like = fut.get();
    ASSERT_EQ(sync_like.size(), 1u);
    EXPECT_EQ(sync_like[0].ipl_id, "#abc123");
    ASSERT_EQ(sync_like[0].roles.size(), 2u);
    EXPECT_EQ(sync_like[0].roles[0].role, "commander");
    EXPECT_EQ(sync_like[0].roles[0].games, 200);

    std::promise<std::vector<PlayerSm5RoleStats>> promise;
    auto cb_fut = promise.get_future();
    fetcher.FetchPlayerSm5RoleStatsAsync(
        {"4-19-200"},
        [&promise](
            const std::vector<PlayerSm5RoleStats>& res,
            const std::string& err) {
            EXPECT_TRUE(err.empty());
            promise.set_value(res);
        });
    const auto cb_res = cb_fut.get();
    ASSERT_EQ(cb_res.size(), 1u);
    EXPECT_EQ(cb_res[0].callsign, "Beta");

    std::filesystem::remove_all(temp_dir);
}

TEST(LFStatsFetcherTest, BuildAndParseCompetitionRoleStatsAndSearchGames) {
    // 1. Tournament scope request
    const std::string comp_body =
        LFStatsFetcher::BuildPlayerCompetitionRoleStatsRequestBody(
            {"#1234567", "4-19-1137"}, "internationals_2026");
    YAML::Node comp_req = YAML::Load(comp_body);
    EXPECT_EQ(comp_req["scope"]["game_type"].as<std::string>(), "sm5");
    ASSERT_TRUE(comp_req["scope"]["competitions"].IsSequence());
    EXPECT_EQ(
        comp_req["scope"]["competitions"][0].as<std::string>(),
        "internationals_2026");
    EXPECT_FALSE(comp_req["scope"]["game_kind"]);
    ASSERT_EQ(comp_req["metrics"].size(), 2u);
    EXPECT_EQ(comp_req["metrics"][0].as<std::string>(), "games");
    EXPECT_EQ(comp_req["metrics"][1].as<std::string>(), "avg_hit_diff");
    EXPECT_EQ(comp_req["breakdown"][0].as<std::string>(), "position");

    // 2. Social scope request when competition_slug is empty
    const std::string social_body =
        LFStatsFetcher::BuildPlayerCompetitionRoleStatsRequestBody(
            {"#1234567"}, "");
    YAML::Node social_req = YAML::Load(social_body);
    EXPECT_EQ(social_req["scope"]["game_type"].as<std::string>(), "sm5");
    EXPECT_EQ(social_req["scope"]["game_kind"].as<std::string>(), "social");
    EXPECT_FALSE(social_req["scope"]["competitions"]);

    // 3. search_games request builder
    const std::string sg_body =
        LFStatsFetcher::BuildSearchGamesByPlayerRoleRequestBody(
            "4-19-1137", "Commander", "internationals_2026", "cur_abc");
    YAML::Node sg_req = YAML::Load(sg_body);
    EXPECT_EQ(sg_req["scope"]["game_type"].as<std::string>(), "sm5");
    EXPECT_EQ(
        sg_req["scope"]["competitions"][0].as<std::string>(),
        "internationals_2026");
    EXPECT_EQ(sg_req["scope"]["positions"][0].as<std::string>(), "commander");
    EXPECT_EQ(sg_req["players"]["include"][0].as<std::string>(), "4-19-1137");
    EXPECT_EQ(sg_req["fields"][0].as<std::string>(), "teams");
    EXPECT_TRUE(sg_req["include_rosters"].as<bool>());
    EXPECT_EQ(sg_req["legacy"].as<std::string>(), "exclude");
    EXPECT_EQ(sg_req["limit"].as<int>(), 100);
    EXPECT_EQ(sg_req["cursor"].as<std::string>(), "cur_abc");

    // 4. Parse search_games page (mercenary excluded for competitions)
    const std::string sg_resp = R"({
        "data": [
            {
                "game_slug": "4-19-20260718150000",
                "teams": [
                    {
                        "name": "Fire",
                        "players": [
                            {
                                "ipl_id": "#1234567",
                                "callsign": "SHRAPNEL",
                                "position": "commander",
                                "score": 15200,
                                "is_mercenary": true
                            },
                            {
                                "ipl_id": "#9999999",
                                "callsign": "OTHER",
                                "position": "commander",
                                "score": 18000,
                                "is_mercenary": false
                            }
                        ]
                    },
                    {
                        "name": "Earth",
                        "players": [
                            {
                                "ipl_id": "#1234567",
                                "callsign": "SHRAPNEL",
                                "position": "scout",
                                "score": 14000,
                                "is_mercenary": false
                            }
                        ]
                    }
                ]
            },
            {
                "game_slug": "4-19-20260718160000",
                "teams": [
                    {
                        "name": "Fire",
                        "players": [
                            {
                                "ipl_id": "#1234567",
                                "callsign": "SHRAPNEL",
                                "position": "commander",
                                "score": 12450,
                                "is_mercenary": false
                            }
                        ]
                    }
                ]
            }
        ],
        "meta": {
            "resolved_players": {
                "4-19-1137": { "ipl_id": "#1234567", "matched_on": "member_id" }
            },
            "truncated": false,
            "next_cursor": null
        }
    })";

    const auto page_comp = LFStatsFetcher::ParseSearchGamesMaxScoreJson(
        sg_resp, "4-19-1137", "", "", "commander", true);
    EXPECT_EQ(page_comp.resolved_ipl_id, "#1234567");
    ASSERT_TRUE(page_comp.max_score.has_value());
    EXPECT_EQ(*page_comp.max_score, 12450);
    EXPECT_FALSE(page_comp.truncated);

    // Without mercenary exclusion (social games), 15200 counts
    const auto page_social = LFStatsFetcher::ParseSearchGamesMaxScoreJson(
        sg_resp, "4-19-1137", "", "", "commander", false);
    ASSERT_TRUE(page_social.max_score.has_value());
    EXPECT_EQ(*page_social.max_score, 15200);
}

TEST(LFStatsFetcherTest, FetchPlayerCompetitionRoleStatsPaginationAndEmpty) {
    LFStatsFetcherOptions opts;
    opts.test_mode = false;
    opts.base_url = "https://lfstats.com/api";
    opts.api_key = "query_key_123";
    LFStatsFetcher fetcher(opts);

    int player_stats_calls = 0;
    int search_games_calls = 0;
    fetcher.SetHttpPostTransport(
        [&](const std::string& url,
            const std::string& body,
            const std::string&,
            const std::string& api_key,
            int64_t) -> std::string {
            EXPECT_EQ(api_key, "query_key_123");
            YAML::Node req = YAML::Load(body);
            if (url == "https://lfstats.com/api/query/v1/player_stats") {
                player_stats_calls++;
                EXPECT_EQ(
                    req["scope"]["competitions"][0].as<std::string>(),
                    "cup_2026");
                return R"({
                    "data": {
                        "players": [
                            {
                                "ipl_id": "#111",
                                "member_id": "4-1-1",
                                "callsign": "Ace",
                                "breakdown": [
                                    {
                                        "position": "commander",
                                        "games": 4,
                                        "avg_hit_diff": 1.85
                                    }
                                ]
                            },
                            {
                                "ipl_id": "#222",
                                "member_id": "4-1-2",
                                "callsign": "Bob",
                                "breakdown": [
                                    {
                                        "position": "heavy",
                                        "games": 3,
                                        "avg_hit_diff": 1.20
                                    }
                                ]
                            }
                        ]
                    }
                })";
            }
            if (url == "https://lfstats.com/api/query/v1/search_games") {
                search_games_calls++;
                const std::string pid =
                    req["players"]["include"][0].as<std::string>();
                // Only #111 (commander) has games > 0; #222 queried scout (0 games)
                EXPECT_EQ(pid, "#111");
                if (!req["cursor"]) {
                    return R"({
                        "data": [
                            {
                                "teams": [{
                                    "players": [{
                                        "ipl_id": "#111",
                                        "position": "commander",
                                        "score": 9800,
                                        "is_mercenary": false
                                    }]
                                }]
                            }
                        ],
                        "meta": {
                            "truncated": true,
                            "next_cursor": "page2"
                        }
                    })";
                }
                EXPECT_EQ(req["cursor"].as<std::string>(), "page2");
                return R"({
                    "data": [
                        {
                            "teams": [{
                                "players": [{
                                    "ipl_id": "#111",
                                    "position": "commander",
                                    "score": 13100,
                                    "is_mercenary": false
                                }]
                            }]
                        }
                    ],
                    "meta": {
                        "truncated": false,
                        "next_cursor": null
                    }
                })";
            }
            ADD_FAILURE() << "Unexpected URL: " << url;
            return "{}";
        });

    const auto results = fetcher.FetchPlayerCompetitionRoleStats(
        {
            {"#111", "Commander"},
            {"#222", "Scout"}
        },
        "cup_2026");

    ASSERT_EQ(results.size(), 2u);
    EXPECT_EQ(player_stats_calls, 1);
    EXPECT_EQ(search_games_calls, 2);

    EXPECT_EQ(results[0].ipl_id, "#111");
    EXPECT_EQ(results[0].role, "commander");
    EXPECT_EQ(results[0].games, 4);
    ASSERT_TRUE(results[0].avg_hit_diff.has_value());
    EXPECT_DOUBLE_EQ(*results[0].avg_hit_diff, 1.85);
    ASSERT_TRUE(results[0].highest_score.has_value());
    EXPECT_EQ(*results[0].highest_score, 13100);

    // #222 had 0 games as scout -> empty optional values and no search_games call
    EXPECT_EQ(results[1].ipl_id, "#222");
    EXPECT_EQ(results[1].role, "scout");
    EXPECT_EQ(results[1].games, 0);
    EXPECT_FALSE(results[1].avg_hit_diff.has_value());
    EXPECT_FALSE(results[1].highest_score.has_value());
}

}  // namespace
}  // namespace live_renderer

