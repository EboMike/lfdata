#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>

#include "live_renderer/iplaylaserforce/iplaylaserforce_fetcher.hpp"
#include "live_renderer/state/live_state_store.hpp"

namespace live_renderer {
namespace {

const char* const kSampleMemberDetailsJson = R"({
  "requestId": 1,
  "centre": [
    {
      "name": "Invasion Laser Tag, San Marcos, CA, US",
      "codename": "EboMike",
      "avatar": "118",
      "joined": "2018-01-27",
      "missions": 1610,
      "skillLevelNum": 7,
      "skillLevelName": "Titan",
      "summary": [
        ["Space Marines", 747, "2026-12-06 21:58:18", 13242, 5518],
        ["Standard", 449, "2026-06-26 21:13:19", 25384, 16386],
        ["Capture The Flag\/DM", 6, "2025-12-28 18:42:07", 62, 27]
      ]
    },
    {
      "name": "The Fun Warehouse, Syracuse",
      "codename": "EboMike",
      "avatar": "118",
      "joined": "2025-01-12",
      "missions": 182,
      "skillLevelNum": 1,
      "skillLevelName": "Gunner",
      "summary": [
        ["Space Marines", 155, "2026-11-04 23:30:29", 10802, 4427]
      ]
    }
  ]
})";

TEST(IPlayLaserforceFetcherTest, BuildMemberDetailsFormBodyByMemberId) {
    const std::string body =
        IPlayLaserforceFetcher::BuildMemberDetailsFormBody("1-23-456");
    EXPECT_EQ(
        body,
        "requestId=1&regionId=9999&siteId=9999"
        "&memberRegion=1&memberSite=23&memberId=456&token=");
}

TEST(IPlayLaserforceFetcherTest, BuildMemberDetailsFormBodyByEntityId) {
    const std::string body =
        IPlayLaserforceFetcher::BuildMemberDetailsFormBody("", "ent+123/abc");
    EXPECT_EQ(
        body,
        "requestId=1&regionId=9999&siteId=9999"
        "&memberRegion=0&memberSite=0&memberId=0&token=ent%2B123%2Fabc");
}

TEST(IPlayLaserforceFetcherTest, BuildMemberDetailsFormBodyRejectsInvalidInput) {
    EXPECT_THROW(
        IPlayLaserforceFetcher::BuildMemberDetailsFormBody("", ""),
        std::invalid_argument);
    EXPECT_THROW(
        IPlayLaserforceFetcher::BuildMemberDetailsFormBody("1-2"),
        std::invalid_argument);
    EXPECT_THROW(
        IPlayLaserforceFetcher::BuildMemberDetailsFormBody("1-abc-3"),
        std::invalid_argument);
}

TEST(IPlayLaserforceFetcherTest, ParseMemberDetailsJson) {
    const MemberDetails details =
        IPlayLaserforceFetcher::ParseMemberDetailsJson(
            kSampleMemberDetailsJson);

    EXPECT_EQ(details.request_id, 1);
    ASSERT_EQ(details.centres.size(), 2u);

    const auto& c0 = details.centres[0];
    EXPECT_EQ(c0.name, "Invasion Laser Tag, San Marcos, CA, US");
    EXPECT_EQ(c0.codename, "EboMike");
    EXPECT_EQ(c0.avatar, "118");
    EXPECT_EQ(c0.joined, "2018-01-27");
    EXPECT_EQ(c0.missions, 1610);
    EXPECT_EQ(c0.skill_level_num, 7);
    EXPECT_EQ(c0.skill_level_name, "Titan");
    ASSERT_EQ(c0.summary.size(), 3u);
    EXPECT_EQ(c0.summary[0].game_type, "Space Marines");
    EXPECT_EQ(c0.summary[0].missions, 747);
    EXPECT_EQ(c0.summary[0].last_played, "2026-12-06 21:58:18");
    EXPECT_EQ(c0.summary[0].best_score, 13242);
    EXPECT_EQ(c0.summary[0].avg_score, 5518);
    EXPECT_EQ(c0.summary[2].game_type, "Capture The Flag/DM");

    const auto& c1 = details.centres[1];
    EXPECT_EQ(c1.name, "The Fun Warehouse, Syracuse");
    EXPECT_EQ(c1.skill_level_num, 1);
    EXPECT_EQ(c1.skill_level_name, "Gunner");
    ASSERT_EQ(c1.summary.size(), 1u);
}

TEST(IPlayLaserforceFetcherTest, FetchAndAsyncWithMockTransport) {
    std::string captured_url;
    std::string captured_body;
    auto mock_transport = [&](const std::string& url,
                              const std::string& body,
                              const std::string&,
                              int64_t) -> std::string {
        captured_url = url;
        captured_body = body;
        return kSampleMemberDetailsJson;
    };

    IPlayLaserforceFetcher fetcher(
        IPlayLaserforceFetcherOptions{}, mock_transport);

    const MemberDetails sync_res = fetcher.FetchMemberDetails("4-10-99");
    EXPECT_EQ(
        captured_url, "https://v2.iplaylaserforce.com/memberDetails.php");
    EXPECT_EQ(
        captured_body,
        "requestId=1&regionId=9999&siteId=9999"
        "&memberRegion=4&memberSite=10&memberId=99&token=");
    ASSERT_EQ(sync_res.centres.size(), 2u);

    auto fut = fetcher.FetchMemberDetailsAsync("", "tok_xyz");
    const MemberDetails async_res = fut.get();
    EXPECT_EQ(async_res.centres.size(), 2u);
    EXPECT_EQ(
        captured_body,
        "requestId=1&regionId=9999&siteId=9999"
        "&memberRegion=0&memberSite=0&memberId=0&token=tok_xyz");
}

TEST(IPlayLaserforceFetcherTest, LoadsFixtureInTestMode) {
    const std::filesystem::path temp_dir = "test_ipl_fixtures_temp";
    std::filesystem::create_directories(temp_dir);
    {
        std::ofstream out(temp_dir / "member_details_1-2-3.json");
        out << kSampleMemberDetailsJson;
    }

    IPlayLaserforceFetcherOptions opts;
    opts.test_mode = true;
    opts.test_data_dir = temp_dir.string();
    IPlayLaserforceFetcher fetcher(opts);

    const MemberDetails details = fetcher.FetchMemberDetails("1-2-3");
    EXPECT_EQ(details.request_id, 1);
    ASSERT_EQ(details.centres.size(), 2u);
    EXPECT_EQ(details.centres[0].codename, "EboMike");

    std::filesystem::remove_all(temp_dir);
}

TEST(IPlayLaserforceFetcherTest, ExtractsMemberIdAndAttachesCachedDetails) {
    EXPECT_EQ(LiveStateStore::ExtractMemberId("@4-1-101"), "4-1-101");
    EXPECT_EQ(LiveStateStore::ExtractMemberId("4-1-101"), "4-1-101");
    EXPECT_EQ(LiveStateStore::ExtractMemberId("#101"), "");
    EXPECT_EQ(LiveStateStore::ExtractMemberId("#1-2-3"), "");
    EXPECT_EQ(LiveStateStore::ExtractMemberId("invalid"), "");
    EXPECT_EQ(LiveStateStore::ExtractMemberId(""), "");

    LiveStateStore store;
    // Player arrives with pack ID only, then competition details provide ipl_id
    store.UpdatePlayerDescription(1, "EboMike", "#101", 1, "commander");
    EXPECT_EQ(store.GetSnapshot().players.at(1).member_id, "");

    store.UpdateCompetitionPlayerDetails({
        {"7-8-9", "EboMike", "pic.png", "Red", "logo.png"},
    });
    EXPECT_EQ(store.GetSnapshot().players.at(1).member_id, "7-8-9");

    const MemberDetails details =
        IPlayLaserforceFetcher::ParseMemberDetailsJson(
            kSampleMemberDetailsJson);
    store.UpdatePlayerMemberDetails("7-8-9", details);
    auto snap = store.GetSnapshot();
    ASSERT_TRUE(snap.players.at(1).member_details.has_value());
    EXPECT_EQ(snap.players.at(1).member_details->centres[0].missions, 1610);
}

}  // namespace
}  // namespace live_renderer
