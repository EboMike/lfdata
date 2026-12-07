/**
 * Client interface for fetching member details from iPlayLaserforce.
 *
 * Provides synchronous and asynchronous methods to query
 * https://v2.iplaylaserforce.com/memberDetails.php using either a 3-part
 * member ID (region-site-id) or an entity token, plus a local test_mode for
 * reading JSON fixtures from disk.
 *
 * Usage example:
 *   live_renderer::IPlayLaserforceFetcher fetcher;
 *   auto details = fetcher.FetchMemberDetails("1-23-456");
 */

#ifndef LIVE_RENDERER_IPLAYLASERFORCE_IPLAYLASERFORCE_FETCHER_HPP_
#define LIVE_RENDERER_IPLAYLASERFORCE_IPLAYLASERFORCE_FETCHER_HPP_

#include <cstdint>
#include <functional>
#include <future>
#include <string>

#include "live_renderer/iplaylaserforce/member_details.hpp"

namespace live_renderer {

/**
 * @brief Configuration options for IPlayLaserforceFetcher.
 */
struct IPlayLaserforceFetcherOptions {
    bool test_mode = false;
    std::string test_data_dir = "tests/fixtures/iplaylaserforce";
    std::string endpoint_url =
        "https://v2.iplaylaserforce.com/memberDetails.php";
    int64_t timeout_ms = 10000;
    std::string user_agent = "lfdata/1.0";
};

/**
 * @brief Client for fetching member details from v2.iplaylaserforce.com.
 */
class IPlayLaserforceFetcher {
public:
    using HttpPostTransport = std::function<std::string(
        const std::string& url,
        const std::string& form_body,
        const std::string& user_agent,
        int64_t timeout_ms)>;

    using MemberDetailsCallback = std::function<void(
        const MemberDetails&,
        const std::string& error)>;

    explicit IPlayLaserforceFetcher(
        const IPlayLaserforceFetcherOptions& options =
            IPlayLaserforceFetcherOptions(),
        HttpPostTransport transport = nullptr);

    /**
     * @brief Builds the URL-encoded form body for memberDetails.php.
     *
     * @param member_id Dashed/space-separated 3-part ID (e.g. "1-23-456"), or
     *                  empty when looking up by entity_id.
     * @param entity_id Optional player entity token.
     * @return URL-encoded form body string.
     * @throws std::invalid_argument If neither member_id nor entity_id is
     *         provided, or if member_id does not have 3 integer parts.
     */
    static std::string BuildMemberDetailsFormBody(
        const std::string& member_id,
        const std::string& entity_id = "");

    /**
     * @brief Parses a memberDetails.php JSON response into MemberDetails.
     *
     * @param json_str Raw JSON response string.
     * @return Parsed MemberDetails struct.
     * @throws std::runtime_error If JSON is invalid or malformed.
     */
    static MemberDetails ParseMemberDetailsJson(const std::string& json_str);

    /**
     * @brief Synchronously fetches member details.
     *
     * @param member_id 3-part member ID (e.g. "1-23-456"), or empty if using
     *                  entity_id.
     * @param entity_id Optional player entity token.
     * @return Parsed MemberDetails.
     */
    MemberDetails FetchMemberDetails(
        const std::string& member_id,
        const std::string& entity_id = "") const;

    /**
     * @brief Asynchronously fetches member details via std::async.
     */
    std::future<MemberDetails> FetchMemberDetailsAsync(
        const std::string& member_id,
        const std::string& entity_id = "") const;

    /**
     * @brief Asynchronously fetches member details and invokes a callback.
     */
    void FetchMemberDetailsAsync(
        const std::string& member_id,
        const std::string& entity_id,
        MemberDetailsCallback callback) const;

private:
    std::string LoadTestFixture(
        const std::string& member_id,
        const std::string& entity_id) const;

    IPlayLaserforceFetcherOptions options_;
    HttpPostTransport transport_;
};

}  // namespace live_renderer

#endif  // LIVE_RENDERER_IPLAYLASERFORCE_IPLAYLASERFORCE_FETCHER_HPP_
