/**
 * Client interface for fetching LFstats data in LF Live Renderer.
 *
 * This file provides the LFStatsFetcher class to interact with the LFstats API
 * (https://lfstats.com/api), fetching competition lists, schedules, and
 * match fixtures. It supports asynchronous non-blocking calls across worker
 * threads to ensure continuous rendering remains smooth at all times.
 *
 * Usage example:
 *   live_renderer::LFStatsFetcher fetcher(true, "tests/fixtures/lfstats");
 *   auto future = fetcher.FetchCompetitionsAsync();
 *   // In UI render loop:
 *   if (future.wait_for(std::chrono::milliseconds(0)) ==
 *       std::future_status::ready) {
 *       auto competitions = future.get();
 *   }
 */

#ifndef LIVE_RENDERER_LFSTATS_LFSTATS_FETCHER_HPP_
#define LIVE_RENDERER_LFSTATS_LFSTATS_FETCHER_HPP_

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <queue>
#include <string>
#include <thread>
#include <vector>

#include "live_renderer/lfstats/competition_info.hpp"
#include "live_renderer/lfstats/player_competition_role_stats.hpp"
#include "live_renderer/lfstats/player_sm5_role_stats.hpp"
#include "live_renderer/model/competition_team.hpp"
#include "live_renderer/model/scheduled_game.hpp"

namespace live_renderer {

/**
 * Detailed player profile and team mapping for a player in a competition.
 */
struct CompetitionPlayerInfo {
    std::string entity_id;
    std::string player_name;
    std::string picture_url;
    std::string team_name;
    std::string team_logo_url;
};

/**
 * Configuration options for LFStatsFetcher.
 *
 * Attributes:
 *   test_mode: Whether to read test fixtures from local storage.
 *   test_data_dir: Directory path for local fixture JSON files.
 *   base_url: Root API endpoint URL for remote HTTP queries.
 *   timeout_ms: Network request timeout duration in milliseconds.
 *   user_agent: HTTP User-Agent header string.
 *   worker_threads: Number of background worker threads in thread pool.
 */
struct LFStatsFetcherOptions {
    bool test_mode = false;
    std::string test_data_dir = "tests/fixtures/lfstats";
    std::string base_url = "https://lfstats.com/api";
    std::string api_key;
    int64_t timeout_ms = 10000;
    std::string user_agent = "lfdata/1.0";
    size_t worker_threads = 4;
};

/**
 * Client class for fetching competition data from LFstats with multithreading.
 *
 * Provides thread-safe synchronous and asynchronous methods to query
 * competitions and schedules without blocking the rendering pipeline.
 */
class LFStatsFetcher {
public:
    using HttpTransport = std::function<std::string(
        const std::string& url,
        const std::string& user_agent,
        int64_t timeout_ms)>;

    using HttpTransportWithKey = std::function<std::string(
        const std::string& url,
        const std::string& user_agent,
        const std::string& api_key,
        int64_t timeout_ms)>;

    using HttpPostTransport = std::function<std::string(
        const std::string& url,
        const std::string& body,
        const std::string& user_agent,
        const std::string& api_key,
        int64_t timeout_ms)>;

    using CompetitionsCallback = std::function<void(
        const std::vector<CompetitionInfo>&,
        const std::string& error)>;

    using ScheduleCallback = std::function<void(
        const std::vector<ScheduledGame>&,
        const std::string& error)>;

    using TeamsCallback = std::function<void(
        const std::vector<CompetitionTeam>&,
        const std::string& error)>;

    using PlayersCallback = std::function<void(
        const std::vector<CompetitionPlayerInfo>&,
        const std::string& error)>;

    using PlayerSm5RoleStatsCallback = std::function<void(
        const std::vector<PlayerSm5RoleStats>&,
        const std::string& error)>;

    using PlayerCompetitionRoleStatsCallback = std::function<void(
        const std::vector<PlayerCompetitionRoleStats>&,
        const std::string& error)>;

    /**
     * Parsed page from POST /api/query/v1/search_games for highest-score
     * extraction.
     */
    struct SearchGamesMaxScorePage {
        std::optional<int> max_score;
        bool truncated = false;
        std::string next_cursor;
        std::string resolved_ipl_id;
    };

    /**
     * Constructs an LFStatsFetcher with default options.
     */
    LFStatsFetcher();

    /**
     * Constructs an LFStatsFetcher with specified options.
     * @param options Configuration options.
     */
    explicit LFStatsFetcher(const LFStatsFetcherOptions& options);

    /**
     * Constructs an LFStatsFetcher with test mode and fixture directory.
     * @param test_mode True to load local fixtures, false for network.
     * @param test_data_dir Path to fixture directory.
     */
    explicit LFStatsFetcher(
        bool test_mode,
        const std::string& test_data_dir = "tests/fixtures/lfstats");

    /**
     * Destructor ensuring background worker threads terminate cleanly.
     */
    ~LFStatsFetcher();

    LFStatsFetcher(const LFStatsFetcher&) = delete;
    LFStatsFetcher& operator=(const LFStatsFetcher&) = delete;
    LFStatsFetcher(LFStatsFetcher&&) = delete;
    LFStatsFetcher& operator=(LFStatsFetcher&&) = delete;

    /**
     * Sets a custom HTTP transport function (e.g. for testing or mocking).
     * @param transport Pluggable transport function.
     */
    void SetHttpTransport(HttpTransport transport);

    /**
     * Sets a custom HTTP transport function that accepts an API key.
     * @param transport Pluggable transport function accepting API key.
     */
    void SetHttpTransport(HttpTransportWithKey transport);

    /**
     * Sets a custom HTTP POST transport function (e.g. for testing or mocking).
     * @param transport Pluggable HTTP POST transport accepting body and API key.
     */
    void SetHttpPostTransport(HttpPostTransport transport);

    /**
     * Checks whether Query API requests can be executed (test mode, API key set,
     * or custom POST transport configured).
     * @return True if Query API calls should be attempted.
     */
    bool CanQueryPlayerStats() const;

    /**
     * Gets the configured API key for LFstats queries.
     * @return API key string.
     */
    std::string GetApiKey() const;

    /**
     * Sets the API key for LFstats queries.
     * @param api_key API key string.
     */
    void SetApiKey(const std::string& api_key);

    /**
     * Checks if test mode is enabled.
     * @return True if reading local fixtures, false otherwise.
     */
    bool IsTestMode() const;

    /**
     * Sets test mode flag.
     * @param test_mode True for local fixture mode.
     */
    void SetTestMode(bool test_mode);

    /**
     * Gets the local test fixture directory path.
     * @return Path string.
     */
    const std::string& GetTestDataDir() const;

    /**
     * Sets the local test fixture directory path.
     * @param dir Directory path string.
     */
    void SetTestDataDir(const std::string& dir);

    /**
     * Gets the default candidate search paths for test data.
     * @return Vector of search path strings.
     */
    static const std::vector<std::string>& GetDefaultTestDataPaths();

    /**
     * Resolves the default test data directory, verifying fixture existence.
     * @param preferred An optional preferred path to test first.
     * @return Resolved existing directory path, or default fallback.
     */
    static std::string ResolveDefaultTestDataDir(
        const std::string& preferred = "");

    /**
     * Gets the base URL for the API endpoint.
     * @return Base URL string.
     */
    const std::string& GetBaseUrl() const;

    /**
     * Sets the base URL for the API endpoint.
     * @param url Base URL string.
     */
    void SetBaseUrl(const std::string& url);

    /**
     * Gets the network timeout in milliseconds.
     * @return Timeout in milliseconds.
     */
    int64_t GetTimeoutMs() const;

    /**
     * Sets the network timeout in milliseconds.
     * @param timeout_ms Timeout in milliseconds.
     */
    void SetTimeoutMs(int64_t timeout_ms);

    /**
     * Gets the HTTP User-Agent header string.
     * @return User-Agent header string.
     */
    const std::string& GetUserAgent() const;

    /**
     * Sets the HTTP User-Agent header string.
     * @param user_agent User-Agent header string.
     */
    void SetUserAgent(const std::string& user_agent);

    /**
     * Gets the number of currently active background tasks.
     * @return Active task count.
     */
    size_t GetActiveTaskCount() const;

    // --- Synchronous methods (Thread-safe) ---

    /**
     * Fetches all competitions synchronously.
     * @return Vector of CompetitionInfo instances.
     * @throws std::runtime_error On network failure or missing fixture.
     */
    std::vector<CompetitionInfo> FetchCompetitions();

    /**
     * Convenience alias for FetchCompetitions.
     * @return Vector of CompetitionInfo instances.
     */
    std::vector<CompetitionInfo> FetchAllCompetitions();

    /**
     * Fetches the competition schedule by competition slug synchronously.
     * @param competition_slug Unique slug of the competition.
     * @return Vector of ScheduledGame instances in order.
     * @throws std::invalid_argument If competition_slug is empty.
     * @throws std::runtime_error On network failure or missing fixture.
     */
    std::vector<ScheduledGame> FetchCompetitionSchedule(
        const std::string& competition_slug);

    /**
     * Convenience alias for FetchCompetitionSchedule.
     * @param competition_slug Unique slug of the competition.
     * @return Vector of ScheduledGame instances.
     */
    std::vector<ScheduledGame> FetchSchedule(
        const std::string& competition_slug);

    /**
     * Fetches the tournament schedule by tournament slug synchronously.
     * Convenience alias for FetchCompetitionSchedule.
     * @param tournament_slug Unique slug of the tournament or competition.
     * @return Vector of ScheduledGame instances.
     */
    std::vector<ScheduledGame> FetchTournamentSchedule(
        const std::string& tournament_slug);

    /**
     * Fetches competition team details synchronously.
     * @param competition_slug Unique slug of the competition.
     * @return Vector of CompetitionTeam instances.
     * @throws std::invalid_argument If competition_slug is empty.
     * @throws std::runtime_error On network failure or missing fixture.
     */
    std::vector<CompetitionTeam> FetchCompetitionTeams(
        const std::string& competition_slug);

    /**
     * Convenience alias for FetchCompetitionTeams.
     * @param competition_slug Unique slug of the competition.
     * @return Vector of CompetitionTeam instances.
     */
    std::vector<CompetitionTeam> FetchTeams(
        const std::string& competition_slug);

    /**
     * Fetches competition player details synchronously.
     * @param competition_slug Unique slug of the competition.
     * @return Vector of CompetitionPlayerInfo instances.
     * @throws std::invalid_argument If competition_slug is empty.
     * @throws std::runtime_error On network failure or missing fixture.
     */
    std::vector<CompetitionPlayerInfo> FetchCompetitionPlayerDetails(
        const std::string& competition_slug);

    /**
     * Builds the JSON request body for POST /api/query/v1/player_stats.
     * @param player_ids Up to 10 player identifiers (IPL IDs, member IDs, or callsigns).
     * @return Serialized JSON string.
     */
    static std::string BuildPlayerSm5RoleStatsRequestBody(
        const std::vector<std::string>& player_ids);

    /**
     * Parses a JSON response from POST /api/query/v1/player_stats.
     * @param raw_json Raw JSON response text.
     * @return Vector of PlayerSm5RoleStats sorted per player by games descending.
     * @throws std::runtime_error On invalid JSON structure.
     */
    static std::vector<PlayerSm5RoleStats> ParsePlayerSm5RoleStatsJson(
        const std::string& raw_json);

    /**
     * Fetches SM5 role game counts for one or more players via the Query API.
     * Automatically chunks requests into batches of up to 10 players.
     * @param player_ids Player identifiers (IPL IDs, member IDs, or callsigns).
     * @return Vector of PlayerSm5RoleStats for resolved players.
     */
    std::vector<PlayerSm5RoleStats> FetchPlayerSm5RoleStats(
        const std::vector<std::string>& player_ids);

    /**
     * Builds JSON body for POST /api/query/v1/player_stats querying games and
     * avg_hit_diff broken down by position for a competition or social games.
     * @param player_ids Up to 10 player identifiers.
     * @param competition_slug Competition slug, or empty string for social games.
     * @return Serialized JSON string.
     */
    static std::string BuildPlayerCompetitionRoleStatsRequestBody(
        const std::vector<std::string>& player_ids,
        const std::string& competition_slug);

    /**
     * Builds JSON body for POST /api/query/v1/search_games scoped to a player,
     * SM5 role, and competition (or social games).
     * @param player_id Player identifier.
     * @param role SM5 role name (case-insensitive).
     * @param competition_slug Competition slug, or empty string for social games.
     * @param cursor Optional pagination cursor from meta.next_cursor.
     * @return Serialized JSON string.
     */
    static std::string BuildSearchGamesByPlayerRoleRequestBody(
        const std::string& player_id,
        const std::string& role,
        const std::string& competition_slug,
        const std::string& cursor = "");

    /**
     * Parses a JSON response from POST /api/query/v1/player_stats with
     * avg_hit_diff and games broken down by position.
     * @param raw_json Raw JSON response text.
     * @param competition_slug Competition slug (empty string for social).
     * @return Per-player-per-role stats entries.
     * @throws std::runtime_error On invalid JSON structure.
     */
    static std::vector<PlayerCompetitionRoleStats>
    ParsePlayerCompetitionRoleStatsJson(
        const std::string& raw_json,
        const std::string& competition_slug);

    /**
     * Parses one page of POST /api/query/v1/search_games to find the player's
     * highest score in the target role.
     * @param raw_json Raw JSON response text.
     * @param requested_id Player identifier sent in players.include.
     * @param ipl_id Optional known IPL ID for matching.
     * @param callsign Optional known callsign for matching.
     * @param role Target SM5 role (case-insensitive).
     * @param exclude_mercenaries True to ignore is_mercenary rows.
     * @return Parsed max score and pagination metadata.
     * @throws std::runtime_error On invalid JSON structure.
     */
    static SearchGamesMaxScorePage ParseSearchGamesMaxScoreJson(
        const std::string& raw_json,
        const std::string& requested_id,
        const std::string& ipl_id,
        const std::string& callsign,
        const std::string& role,
        bool exclude_mercenaries);

    /**
     * Fetches avg_hit_diff and highest_score for each (player_id, role) query
     * within the given competition (or social games when competition_slug is
     * empty) via the LFstats Query API.
     * @param queries Player+role queries.
     * @param competition_slug Competition slug, or empty string for social games.
     * @return Vector of PlayerCompetitionRoleStats for all requested queries.
     */
    std::vector<PlayerCompetitionRoleStats> FetchPlayerCompetitionRoleStats(
        const std::vector<PlayerCompetitionRoleQuery>& queries,
        const std::string& competition_slug);

    // --- Asynchronous Future-based methods (Non-blocking) ---

    /**
     * Fetches all competitions asynchronously via background worker thread.
     * @return std::future holding vector of CompetitionInfo.
     */
    std::future<std::vector<CompetitionInfo>> FetchCompetitionsAsync();

    /**
     * Convenience alias for FetchCompetitionsAsync.
     * @return std::future holding vector of CompetitionInfo.
     */
    std::future<std::vector<CompetitionInfo>> FetchAllCompetitionsAsync();

    /**
     * Fetches competition schedule asynchronously via background thread.
     * @param competition_slug Unique slug of the competition.
     * @return std::future holding vector of ScheduledGame.
     */
    std::future<std::vector<ScheduledGame>> FetchCompetitionScheduleAsync(
        const std::string& competition_slug);

    /**
     * Convenience alias for FetchCompetitionScheduleAsync.
     * @param competition_slug Unique slug of the competition.
     * @return std::future holding vector of ScheduledGame.
     */
    std::future<std::vector<ScheduledGame>> FetchScheduleAsync(
        const std::string& competition_slug);

    /**
     * Fetches tournament schedule asynchronously via background thread.
     * Convenience alias for FetchCompetitionScheduleAsync.
     * @param tournament_slug Unique slug of the tournament or competition.
     * @return std::future holding vector of ScheduledGame.
     */
    std::future<std::vector<ScheduledGame>> FetchTournamentScheduleAsync(
        const std::string& tournament_slug);

    /**
     * Fetches competition teams asynchronously via background thread.
     * @param competition_slug Unique slug of the competition.
     * @return std::future holding vector of CompetitionTeam.
     */
    std::future<std::vector<CompetitionTeam>> FetchCompetitionTeamsAsync(
        const std::string& competition_slug);

    /**
     * Convenience alias for FetchCompetitionTeamsAsync.
     * @param competition_slug Unique slug of the competition.
     * @return std::future holding vector of CompetitionTeam.
     */
    std::future<std::vector<CompetitionTeam>> FetchTeamsAsync(
        const std::string& competition_slug);

    /**
     * Fetches competition player details asynchronously via background thread.
     * @param competition_slug Unique slug of the competition.
     * @return std::future holding vector of CompetitionPlayerInfo.
     */
    std::future<std::vector<CompetitionPlayerInfo>>
    FetchCompetitionPlayerDetailsAsync(const std::string& competition_slug);

    /**
     * Fetches SM5 role game counts asynchronously via background thread.
     * @param player_ids Player identifiers (IPL IDs, member IDs, or callsigns).
     * @return std::future holding vector of PlayerSm5RoleStats.
     */
    std::future<std::vector<PlayerSm5RoleStats>>
    FetchPlayerSm5RoleStatsAsync(const std::vector<std::string>& player_ids);

    /**
     * Fetches per-competition/social SM5 role stats asynchronously.
     */
    std::future<std::vector<PlayerCompetitionRoleStats>>
    FetchPlayerCompetitionRoleStatsAsync(
        const std::vector<PlayerCompetitionRoleQuery>& queries,
        const std::string& competition_slug);

    // --- Asynchronous Callback-based methods (Non-blocking) ---

    /**
     * Fetches all competitions asynchronously and delivers result to callback.
     * @param callback Function receiving vector of CompetitionInfo and error.
     */
    void FetchCompetitionsAsync(CompetitionsCallback callback);

    /**
     * Fetches competition schedule asynchronously and invokes callback.
     * @param competition_slug Unique slug of the competition.
     * @param callback Function receiving vector of ScheduledGame and error.
     */
    void FetchCompetitionScheduleAsync(
        const std::string& competition_slug,
        ScheduleCallback callback);

    /**
     * Fetches tournament schedule asynchronously and invokes callback.
     * Convenience alias for FetchCompetitionScheduleAsync.
     * @param tournament_slug Unique slug of the tournament or competition.
     * @param callback Function receiving vector of ScheduledGame and error.
     */
    void FetchTournamentScheduleAsync(
        const std::string& tournament_slug,
        ScheduleCallback callback);

    /**
     * Fetches competition teams asynchronously and invokes callback.
     * @param competition_slug Unique slug of the competition.
     * @param callback Function receiving vector of CompetitionTeam and error.
     */
    void FetchCompetitionTeamsAsync(
        const std::string& competition_slug,
        TeamsCallback callback);

    /**
     * Fetches competition player details asynchronously and invokes callback.
     * @param competition_slug Unique slug of the competition.
     * @param callback Function receiving vector of CompetitionPlayerInfo and error.
     */
    void FetchCompetitionPlayerDetailsAsync(
        const std::string& competition_slug,
        PlayersCallback callback);

    /**
     * Fetches SM5 role game counts asynchronously and invokes callback.
     * @param player_ids Player identifiers (IPL IDs, member IDs, or callsigns).
     * @param callback Function receiving vector of PlayerSm5RoleStats and error.
     */
    void FetchPlayerSm5RoleStatsAsync(
        const std::vector<std::string>& player_ids,
        PlayerSm5RoleStatsCallback callback);

    /**
     * Fetches per-competition/social SM5 role stats asynchronously via callback.
     */
    void FetchPlayerCompetitionRoleStatsAsync(
        const std::vector<PlayerCompetitionRoleQuery>& queries,
        const std::string& competition_slug,
        PlayerCompetitionRoleStatsCallback callback);

private:
    std::string FetchRemoteJson(const std::string& endpoint_path);
    std::string PostRemoteJson(
        const std::string& endpoint_path,
        const std::string& json_body);
    std::string LoadLocalFixture(
        const std::vector<std::string>& candidate_paths,
        const std::string& item_description);
    std::string FetchData(
        const std::string& endpoint_path,
        const std::vector<std::string>& candidate_paths,
        const std::string& item_description);

    template <typename F>
    auto EnqueueTask(F&& f) -> std::future<std::invoke_result_t<F>>;

    LFStatsFetcherOptions options_;
    mutable std::mutex options_mutex_;
    HttpTransport http_transport_;
    HttpTransportWithKey http_transport_with_key_;
    HttpPostTransport http_post_transport_;

    // Thread pool state
    std::vector<std::thread> workers_;
    std::queue<std::function<void()>> task_queue_;
    mutable std::mutex queue_mutex_;
    std::condition_variable cv_;
    std::atomic<bool> stop_workers_{false};
    std::atomic<size_t> active_tasks_{0};
};

}  // namespace live_renderer

#endif  // LIVE_RENDERER_LFSTATS_LFSTATS_FETCHER_HPP_

