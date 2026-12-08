/**
 * Implementation of LFStatsFetcher client in LF Live Renderer.
 *
 * Provides thread-safe HTTP querying, local fixture loading for tests,
 * JSON conversion to competition and scheduled game models, and background
 * task execution to prevent blocking render threads.
 *
 * Usage example:
 *   live_renderer::LFStatsFetcher fetcher(true, "tests/fixtures/lfstats");
 *   auto games = fetcher.FetchCompetitionSchedule("syracuse_trios_2026");
 */

#include "live_renderer/lfstats/lfstats_fetcher.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <regex>
#include <sstream>
#include <stdexcept>
#include <yaml-cpp/yaml.h>

#ifdef _WIN32
#include <windows.h>
#include <winhttp.h>
#endif

namespace live_renderer {
namespace {

constexpr int64_t kDefaultGameDurationMs = 15 * 60 * 1000;  // 15 minutes

std::string TrimWhitespace(const std::string& s) {
    auto start = s.begin();
    while (start != s.end() &&
           std::isspace(static_cast<unsigned char>(*start))) {
        ++start;
    }
    auto end = s.end();
    do {
        --end;
    } while (std::distance(start, end) > 0 &&
             std::isspace(static_cast<unsigned char>(*end)));
    return std::string(start, end + 1);
}

std::optional<int64_t> ParseIsoDatetimeToMs(const std::string& iso_str) {
    if (iso_str.empty()) {
        return std::nullopt;
    }

    int year = 0, month = 0, day = 0, hour = 0, min = 0, sec = 0;
    int consumed = 0;
    if (std::sscanf(iso_str.c_str(), "%d-%d-%dT%d:%d:%d%n",
                    &year, &month, &day, &hour, &min, &sec,
                    &consumed) < 6) {
        return std::nullopt;
    }

    int frac_ms = 0;
    const char* ptr = iso_str.c_str() + consumed;
    if (*ptr == '.') {
        ++ptr;
        int divisor = 1000;
        int val = 0;
        while (std::isdigit(static_cast<unsigned char>(*ptr))) {
            val = val * 10 + (*ptr - '0');
            divisor /= 10;
            ++ptr;
        }
        frac_ms = (divisor > 0) ? (val * divisor) : (val / 10);
    }

    int tz_offset_ms = 0;
    if (*ptr == '+' || *ptr == '-') {
        char sign = *ptr++;
        int tz_h = 0, tz_m = 0;
        if (std::sscanf(ptr, "%d:%d", &tz_h, &tz_m) >= 1) {
            int total_mins = tz_h * 60 + tz_m;
            int offset = total_mins * 60 * 1000;
            tz_offset_ms = (sign == '+') ? offset : -offset;
        }
    }

    std::tm tm_utc{};
    tm_utc.tm_year = year - 1900;
    tm_utc.tm_mon = month - 1;
    tm_utc.tm_mday = day;
    tm_utc.tm_hour = hour;
    tm_utc.tm_min = min;
    tm_utc.tm_sec = sec;
    tm_utc.tm_isdst = 0;

#ifdef _WIN32
    time_t epoch_sec = _mkgmtime(&tm_utc);
#else
    time_t epoch_sec = timegm(&tm_utc);
#endif
    if (epoch_sec == static_cast<time_t>(-1)) {
        return std::nullopt;
    }

    int64_t total_ms = static_cast<int64_t>(epoch_sec) * 1000 +
                       frac_ms - tz_offset_ms;
    return total_ms;
}

#ifdef _WIN32
std::wstring Utf8ToWide(const std::string& str) {
    if (str.empty()) return L"";
    int size_needed = MultiByteToWideChar(
        CP_UTF8, 0, str.c_str(), static_cast<int>(str.size()), nullptr, 0);
    std::wstring result(size_needed, 0);
    MultiByteToWideChar(
        CP_UTF8, 0, str.c_str(), static_cast<int>(str.size()),
        &result[0], size_needed);
    return result;
}

std::string WideToUtf8(const std::wstring& wstr) {
    if (wstr.empty()) return "";
    int size_needed = WideCharToMultiByte(
        CP_UTF8, 0, wstr.c_str(), static_cast<int>(wstr.size()),
        nullptr, 0, nullptr, nullptr);
    std::string result(size_needed, 0);
    WideCharToMultiByte(
        CP_UTF8, 0, wstr.c_str(), static_cast<int>(wstr.size()),
        &result[0], size_needed, nullptr, nullptr);
    return result;
}

std::string DefaultWinHttpRequest(
    const wchar_t* method,
    const std::string& url_str,
    const std::string& body,
    const std::string& user_agent,
    const std::string& api_key,
    int64_t timeout_ms) {
    std::wstring wide_url = Utf8ToWide(url_str);
    std::wstring wide_ua = Utf8ToWide(user_agent);

    URL_COMPONENTS urlComp{};
    urlComp.dwStructSize = sizeof(urlComp);
    urlComp.dwSchemeLength = static_cast<DWORD>(-1);
    urlComp.dwHostNameLength = static_cast<DWORD>(-1);
    urlComp.dwUrlPathLength = static_cast<DWORD>(-1);
    urlComp.dwExtraInfoLength = static_cast<DWORD>(-1);

    if (!WinHttpCrackUrl(wide_url.c_str(), 0, 0, &urlComp)) {
        throw std::runtime_error("Invalid URL: " + url_str);
    }

    std::wstring host(urlComp.lpszHostName, urlComp.dwHostNameLength);
    std::wstring path(urlComp.lpszUrlPath, urlComp.dwUrlPathLength);
    if (urlComp.dwExtraInfoLength > 0) {
        path.append(urlComp.lpszExtraInfo, urlComp.dwExtraInfoLength);
    }

    HINTERNET hSession = WinHttpOpen(
        wide_ua.c_str(), WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
        WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) {
        throw std::runtime_error("WinHttpOpen failed");
    }

    DWORD dw_timeout = static_cast<DWORD>(timeout_ms);
    WinHttpSetTimeouts(hSession, dw_timeout, dw_timeout,
                       dw_timeout, dw_timeout);

    HINTERNET hConnect = WinHttpConnect(
        hSession, host.c_str(), urlComp.nPort, 0);
    if (!hConnect) {
        WinHttpCloseHandle(hSession);
        throw std::runtime_error("WinHttpConnect failed: " + url_str);
    }

    DWORD open_flags = (urlComp.nScheme == INTERNET_SCHEME_HTTPS)
                           ? WINHTTP_FLAG_SECURE
                           : 0;
    HINTERNET hRequest = WinHttpOpenRequest(
        hConnect, method, path.c_str(), nullptr,
        WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, open_flags);
    if (!hRequest) {
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        throw std::runtime_error("WinHttpOpenRequest failed: " + url_str);
    }

    std::wstring headers = L"Accept: application/json\r\n";
    if (!body.empty()) {
        headers += L"Content-Type: application/json\r\n";
    }
    if (!api_key.empty()) {
        std::wstring wide_key = Utf8ToWide(api_key);
        headers += L"Authorization: Bearer " + wide_key + L"\r\n";
        headers += L"X-API-Key: " + wide_key + L"\r\n";
    }

    LPVOID body_ptr = body.empty()
        ? WINHTTP_NO_REQUEST_DATA
        : const_cast<char*>(body.data());
    DWORD body_len = static_cast<DWORD>(body.size());
    BOOL sent = WinHttpSendRequest(
        hRequest, headers.c_str(), static_cast<DWORD>(-1),
        body_ptr, body_len, body_len, 0);
    if (!sent || !WinHttpReceiveResponse(hRequest, nullptr)) {
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        throw std::runtime_error("WinHttp request failed: " + url_str);
    }

    DWORD status_code = 0;
    DWORD status_size = sizeof(status_code);
    WinHttpQueryHeaders(
        hRequest,
        WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
        WINHTTP_HEADER_NAME_BY_INDEX, &status_code, &status_size,
        WINHTTP_NO_HEADER_INDEX);

    if (status_code != 200) {
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        std::string msg =
            "HTTP " + std::to_string(status_code) + " from " + url_str;
        if (status_code == 401 || status_code == 403) {
            if (api_key.empty()) {
                msg += ": LFStats API key is missing "
                       "(set LFSTATS_API_KEY in .env or --lfstats-api-key).";
            } else {
                msg += ": LFStats API key is incorrect or unauthorized.";
            }
        }
        throw std::runtime_error(msg);
    }

    std::string response;
    DWORD bytes_available = 0;
    while (WinHttpQueryDataAvailable(hRequest, &bytes_available) &&
           bytes_available > 0) {
        std::vector<char> buffer(bytes_available);
        DWORD bytes_read = 0;
        if (WinHttpReadData(hRequest, buffer.data(), bytes_available,
                            &bytes_read) && bytes_read > 0) {
            response.append(buffer.data(), bytes_read);
        }
    }

    WinHttpCloseHandle(hRequest);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);
    return response;
}

std::string DefaultWinHttpTransport(
    const std::string& url_str,
    const std::string& user_agent,
    const std::string& api_key,
    int64_t timeout_ms) {
    return DefaultWinHttpRequest(
        L"GET", url_str, "", user_agent, api_key, timeout_ms);
}

std::string DefaultWinHttpPostTransport(
    const std::string& url_str,
    const std::string& body,
    const std::string& user_agent,
    const std::string& api_key,
    int64_t timeout_ms) {
    return DefaultWinHttpRequest(
        L"POST", url_str, body, user_agent, api_key, timeout_ms);
}

std::string DefaultWinHttpTransport(
    const std::string& url_str,
    const std::string& user_agent,
    int64_t timeout_ms) {
    return DefaultWinHttpTransport(url_str, user_agent, "", timeout_ms);
}
#endif

ScheduledGame ConvertNodeToScheduledGame(const YAML::Node& item) {
    std::string game_name;
    if (item["gameName"] && !item["gameName"].IsNull()) {
        game_name = item["gameName"].as<std::string>();
    }

    std::optional<int> round_num;
    std::optional<int> match_num;
    std::optional<int> game_num;
    std::string stage = "G";
    ScheduledGame::ParseGameName(
        game_name, round_num, match_num, game_num, stage);

    std::optional<int64_t> start_ms;
    if (item["scheduledStartTime"] && !item["scheduledStartTime"].IsNull()) {
        start_ms = ParseIsoDatetimeToMs(
            item["scheduledStartTime"].as<std::string>());
    }
    std::optional<int64_t> actual_start_ms;
    if (item["actualStartTime"] && !item["actualStartTime"].IsNull()) {
        actual_start_ms = ParseIsoDatetimeToMs(
            item["actualStartTime"].as<std::string>());
    }
    if (!start_ms.has_value() && actual_start_ms.has_value()) {
        start_ms = actual_start_ms;
    }
    if (!start_ms.has_value()) {
        throw std::runtime_error(
            "Cannot determine start_time for game '" + game_name + "'.");
    }

    std::optional<int64_t> end_ms;
    if (item["scheduledEndTime"] && !item["scheduledEndTime"].IsNull()) {
        end_ms = ParseIsoDatetimeToMs(
            item["scheduledEndTime"].as<std::string>());
    }
    if (!end_ms.has_value()) {
        end_ms = *start_ms + kDefaultGameDurationMs;
    }

    std::string team1_name =
        (item["team1Name"] && !item["team1Name"].IsNull())
            ? item["team1Name"].as<std::string>()
            : "";
    std::string team2_name =
        (item["team2Name"] && !item["team2Name"].IsNull())
            ? item["team2Name"].as<std::string>()
            : "";
    std::vector<std::string> team_names = {team1_name, team2_name};

    std::string team1_logo =
        (item["team1LogoUrl"] && !item["team1LogoUrl"].IsNull())
            ? item["team1LogoUrl"].as<std::string>()
            : "";
    std::string team2_logo =
        (item["team2LogoUrl"] && !item["team2LogoUrl"].IsNull())
            ? item["team2LogoUrl"].as<std::string>()
            : "";
    std::vector<std::string> team_logos = {team1_logo, team2_logo};

    std::string team1_short_name;
    if (item["team1ShortName"] && !item["team1ShortName"].IsNull()) {
        team1_short_name = item["team1ShortName"].as<std::string>();
    } else if (item["team1_short_name"] && !item["team1_short_name"].IsNull()) {
        team1_short_name = item["team1_short_name"].as<std::string>();
    }
    std::string team2_short_name;
    if (item["team2ShortName"] && !item["team2ShortName"].IsNull()) {
        team2_short_name = item["team2ShortName"].as<std::string>();
    } else if (item["team2_short_name"] && !item["team2_short_name"].IsNull()) {
        team2_short_name = item["team2_short_name"].as<std::string>();
    }

    std::optional<std::vector<int>> team_scores;
    if (item["team1Score"] && !item["team1Score"].IsNull() &&
        item["team2Score"] && !item["team2Score"].IsNull()) {
        team_scores = std::vector<int>{
            item["team1Score"].as<int>(),
            item["team2Score"].as<int>()
        };
    }

    ScheduledGame game(
        game_name, team_names, team_logos,
        start_ms, end_ms, round_num, match_num, game_num, stage,
        team_scores, actual_start_ms);
    if (!team1_short_name.empty() || !team2_short_name.empty()) {
        game.SetTeamShortNames({team1_short_name, team2_short_name});
    }
    return game;
}

std::string SlugifyTeamName(const std::string& name) {
    std::string result;
    for (char c : name) {
        if (std::isalnum(static_cast<unsigned char>(c))) {
            result += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        } else if (!result.empty() && result.back() != '_') {
            result += '_';
        }
    }
    while (!result.empty() && result.back() == '_') {
        result.pop_back();
    }
    return result.empty() ? "team" : result;
}

std::vector<CompetitionTeam> ConvertNodeToCompetitionTeams(
    const YAML::Node& root, const std::string& competition_slug) {
    YAML::Node entries;
    if (root.IsMap()) {
        if (root[competition_slug] && root[competition_slug].IsSequence()) {
            entries = root[competition_slug];
        } else if (root.size() == 1 && root.begin()->second.IsSequence()) {
            entries = root.begin()->second;
        } else {
            throw std::runtime_error("Expected competition team stats key or list.");
        }
    } else if (root.IsSequence()) {
        entries = root;
    } else {
        throw std::runtime_error("Expected list or map for competition stats.");
    }

    struct TeamData {
        std::string team_name;
        std::string short_name;
        std::string logo_url;
        std::vector<std::string> players;
    };
    std::vector<std::string> team_order;
    std::vector<TeamData> teams;

    for (size_t i = 0; i < entries.size(); ++i) {
        const auto& item = entries[i];
        if (!item.IsMap()) continue;

        std::string team_name;
        if (item["team_name"] && !item["team_name"].IsNull()) {
            team_name = TrimWhitespace(item["team_name"].as<std::string>());
        }
        if (team_name.empty()) continue;

        std::string player_name;
        if (item["player_name"] && !item["player_name"].IsNull()) {
            player_name = TrimWhitespace(item["player_name"].as<std::string>());
        }

        std::string team_logo_url;
        if (item["team_logo_url"] && !item["team_logo_url"].IsNull()) {
            team_logo_url = TrimWhitespace(item["team_logo_url"].as<std::string>());
        }

        std::string short_name;
        if (item["team_short_name"] && !item["team_short_name"].IsNull()) {
            short_name = TrimWhitespace(item["team_short_name"].as<std::string>());
        } else if (item["short_name"] && !item["short_name"].IsNull()) {
            short_name = TrimWhitespace(item["short_name"].as<std::string>());
        } else if (item["shortName"] && !item["shortName"].IsNull()) {
            short_name = TrimWhitespace(item["shortName"].as<std::string>());
        }

        auto it = std::find(team_order.begin(), team_order.end(), team_name);
        if (it == team_order.end()) {
            team_order.push_back(team_name);
            TeamData td;
            td.team_name = team_name;
            td.short_name = short_name;
            td.logo_url = team_logo_url;
            if (!player_name.empty()) {
                td.players.push_back(player_name);
            }
            teams.push_back(std::move(td));
        } else {
            size_t idx = std::distance(team_order.begin(), it);
            if (teams[idx].short_name.empty() && !short_name.empty()) {
                teams[idx].short_name = short_name;
            }
            if (teams[idx].logo_url.empty() && !team_logo_url.empty()) {
                teams[idx].logo_url = team_logo_url;
            }
            if (!player_name.empty()) {
                const auto& p_list = teams[idx].players;
                if (std::find(p_list.begin(), p_list.end(), player_name) == p_list.end()) {
                    teams[idx].players.push_back(player_name);
                }
            }
        }
    }

    std::vector<CompetitionTeam> result;
    result.reserve(teams.size());
    for (const auto& td : teams) {
        std::string slug = SlugifyTeamName(td.team_name);
        std::string short_name = td.short_name.empty()
            ? CompetitionTeam::DeriveShortName(td.team_name)
            : td.short_name;
        result.emplace_back(slug, td.team_name, short_name, td.logo_url, td.players);
    }
    return result;
}

std::vector<CompetitionPlayerInfo> ConvertNodeToCompetitionPlayers(
    const YAML::Node& root, const std::string& competition_slug) {
    YAML::Node entries;
    if (root.IsMap()) {
        if (root[competition_slug] && root[competition_slug].IsSequence()) {
            entries = root[competition_slug];
        } else if (root.size() == 1 && root.begin()->second.IsSequence()) {
            entries = root.begin()->second;
        } else {
            throw std::runtime_error("Expected competition stats key or list.");
        }
    } else if (root.IsSequence()) {
        entries = root;
    } else {
        throw std::runtime_error("Expected list or map for competition stats.");
    }

    std::vector<CompetitionPlayerInfo> result;
    for (size_t i = 0; i < entries.size(); ++i) {
        const auto& item = entries[i];
        if (!item.IsMap()) continue;

        CompetitionPlayerInfo p;
        if (item["ipl_id"] && !item["ipl_id"].IsNull()) {
            p.entity_id = TrimWhitespace(item["ipl_id"].as<std::string>());
        }
        if (item["player_name"] && !item["player_name"].IsNull()) {
            p.player_name = TrimWhitespace(item["player_name"].as<std::string>());
        }
        if (item["player_picture_url"] && !item["player_picture_url"].IsNull()) {
            p.picture_url = TrimWhitespace(item["player_picture_url"].as<std::string>());
        }
        if (item["team_name"] && !item["team_name"].IsNull()) {
            p.team_name = TrimWhitespace(item["team_name"].as<std::string>());
        }
        if (item["team_logo_url"] && !item["team_logo_url"].IsNull()) {
            p.team_logo_url = TrimWhitespace(item["team_logo_url"].as<std::string>());
        }
        if (!p.entity_id.empty() || !p.player_name.empty()) {
            result.push_back(std::move(p));
        }
    }
    return result;
}

constexpr size_t kMaxQueryPlayersPerRequest = 10;

std::string JsonEscape(const std::string& input) {
    std::string out;
    out.reserve(input.size() + 4);
    for (unsigned char ch : input) {
        switch (ch) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (ch < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", ch);
                    out += buf;
                } else {
                    out.push_back(static_cast<char>(ch));
                }
                break;
        }
    }
    return out;
}

std::string ToLowerStr(const std::string& input) {
    std::string out = input;
    std::transform(
        out.begin(),
        out.end(),
        out.begin(),
        [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    return out;
}

std::string StripLeadingHash(const std::string& input) {
    if (!input.empty() && input[0] == '#') {
        return input.substr(1);
    }
    return input;
}

bool MatchesPlayerIdentity(
    const std::string& ipl_id,
    const std::string& member_id,
    const std::string& callsign,
    const std::string& requested_id) {
    const std::string req_lower = ToLowerStr(TrimWhitespace(requested_id));
    if (req_lower.empty()) return false;
    const std::string req_no_hash = StripLeadingHash(req_lower);

    if (!ipl_id.empty()) {
        const std::string ipl_lower = ToLowerStr(ipl_id);
        if (ipl_lower == req_lower ||
            StripLeadingHash(ipl_lower) == req_no_hash) {
            return true;
        }
    }
    if (!member_id.empty() && ToLowerStr(member_id) == req_lower) {
        return true;
    }
    if (!callsign.empty() && ToLowerStr(callsign) == req_lower) {
        return true;
    }
    return false;
}

bool MatchesRequestedPlayerId(
    const PlayerSm5RoleStats& stats,
    const std::string& requested_id) {
    return MatchesPlayerIdentity(
        stats.ipl_id, stats.member_id, stats.callsign, requested_id);
}

constexpr size_t kMaxSearchGamesPages = 20;

void AppendScopeJson(
    std::ostringstream& oss,
    const std::string& competition_slug,
    const std::string& role_lower) {
    oss << "{\"game_type\":\"sm5\"";
    const std::string trimmed_slug = TrimWhitespace(competition_slug);
    if (!trimmed_slug.empty()) {
        oss << ",\"competitions\":[\"" << JsonEscape(trimmed_slug) << "\"]";
    } else {
        oss << ",\"game_kind\":\"social\"";
    }
    if (!role_lower.empty()) {
        oss << ",\"positions\":[\"" << JsonEscape(role_lower) << "\"]";
    }
    oss << "}";
}

bool IsValidSm5Position(const std::string& role_lower) {
    return role_lower == "commander" || role_lower == "heavy" ||
           role_lower == "scout" || role_lower == "ammo" ||
           role_lower == "medic";
}

bool IsNotFoundOrBadRequestError(const std::string& msg) {
    return msg.find("HTTP 404") != std::string::npos ||
           msg.find("HTTP 400") != std::string::npos;
}

}  // namespace

LFStatsFetcher::LFStatsFetcher()
    : LFStatsFetcher(LFStatsFetcherOptions()) {}

LFStatsFetcher::LFStatsFetcher(const LFStatsFetcherOptions& options)
    : options_(options) {
    size_t num_threads = std::max<size_t>(1, options_.worker_threads);
    for (size_t i = 0; i < num_threads; ++i) {
        workers_.emplace_back([this]() {
            while (true) {
                std::function<void()> task;
                {
                    std::unique_lock<std::mutex> lock(queue_mutex_);
                    cv_.wait(lock, [this]() {
                        return stop_workers_ || !task_queue_.empty();
                    });
                    if (stop_workers_ && task_queue_.empty()) {
                        return;
                    }
                    task = std::move(task_queue_.front());
                    task_queue_.pop();
                    ++active_tasks_;
                }
                try {
                    task();
                } catch (...) {
                    // Task packaged_task stores exceptions
                }
                --active_tasks_;
            }
        });
    }
}

LFStatsFetcher::LFStatsFetcher(
    bool test_mode,
    const std::string& test_data_dir)
    : LFStatsFetcher([&]() {
          LFStatsFetcherOptions opts;
          opts.test_mode = test_mode;
          opts.test_data_dir = ResolveDefaultTestDataDir(test_data_dir);
          return opts;
      }()) {}

LFStatsFetcher::~LFStatsFetcher() {
    {
        std::unique_lock<std::mutex> lock(queue_mutex_);
        stop_workers_ = true;
    }
    cv_.notify_all();
    for (auto& worker : workers_) {
        if (worker.joinable()) {
            worker.join();
        }
    }
}

void LFStatsFetcher::SetHttpTransport(HttpTransport transport) {
    std::lock_guard<std::mutex> lock(options_mutex_);
    http_transport_ = std::move(transport);
}

void LFStatsFetcher::SetHttpTransport(HttpTransportWithKey transport) {
    std::lock_guard<std::mutex> lock(options_mutex_);
    http_transport_with_key_ = std::move(transport);
}

void LFStatsFetcher::SetHttpPostTransport(HttpPostTransport transport) {
    std::lock_guard<std::mutex> lock(options_mutex_);
    http_post_transport_ = std::move(transport);
}

bool LFStatsFetcher::CanQueryPlayerStats() const {
    std::lock_guard<std::mutex> lock(options_mutex_);
    return options_.test_mode ||
           !options_.api_key.empty() ||
           static_cast<bool>(http_post_transport_);
}

std::string LFStatsFetcher::GetApiKey() const {
    std::lock_guard<std::mutex> lock(options_mutex_);
    return options_.api_key;
}

void LFStatsFetcher::SetApiKey(const std::string& api_key) {
    std::lock_guard<std::mutex> lock(options_mutex_);
    options_.api_key = api_key;
}

bool LFStatsFetcher::IsTestMode() const {
    std::lock_guard<std::mutex> lock(options_mutex_);
    return options_.test_mode;
}

void LFStatsFetcher::SetTestMode(bool test_mode) {
    std::lock_guard<std::mutex> lock(options_mutex_);
    options_.test_mode = test_mode;
}

const std::string& LFStatsFetcher::GetTestDataDir() const {
    std::lock_guard<std::mutex> lock(options_mutex_);
    return options_.test_data_dir;
}

void LFStatsFetcher::SetTestDataDir(const std::string& dir) {
    std::lock_guard<std::mutex> lock(options_mutex_);
    options_.test_data_dir = dir;
}

const std::vector<std::string>& LFStatsFetcher::GetDefaultTestDataPaths() {
    static const std::vector<std::string> kDefaultPaths = {
        "tests/fixtures/lfstats",
        "tests/fixtures",
        "../tests/fixtures/lfstats",
        "../tests/fixtures",
        "../../tests/fixtures/lfstats",
        "../../tests/fixtures",
        "../../../tests/fixtures/lfstats",
        "../../../tests/fixtures"
    };
    return kDefaultPaths;
}

std::string LFStatsFetcher::ResolveDefaultTestDataDir(
    const std::string& preferred) {
    if (!preferred.empty()) {
        std::filesystem::path pref_path(preferred);
        if (std::filesystem::exists(pref_path) &&
            std::filesystem::is_directory(pref_path)) {
            return preferred;
        }
    }

    for (const auto& path_str : GetDefaultTestDataPaths()) {
        std::filesystem::path p(path_str);
        if (std::filesystem::exists(p) && std::filesystem::is_directory(p)) {
            if (std::filesystem::exists(p / "competitions.json") ||
                std::filesystem::exists(p / "competitions")) {
                return path_str;
            }
        }
    }

    return "tests/fixtures/lfstats";
}

const std::string& LFStatsFetcher::GetBaseUrl() const {
    std::lock_guard<std::mutex> lock(options_mutex_);
    return options_.base_url;
}

void LFStatsFetcher::SetBaseUrl(const std::string& url) {
    std::lock_guard<std::mutex> lock(options_mutex_);
    options_.base_url = url;
}

int64_t LFStatsFetcher::GetTimeoutMs() const {
    std::lock_guard<std::mutex> lock(options_mutex_);
    return options_.timeout_ms;
}

void LFStatsFetcher::SetTimeoutMs(int64_t timeout_ms) {
    std::lock_guard<std::mutex> lock(options_mutex_);
    options_.timeout_ms = timeout_ms;
}

const std::string& LFStatsFetcher::GetUserAgent() const {
    std::lock_guard<std::mutex> lock(options_mutex_);
    return options_.user_agent;
}

void LFStatsFetcher::SetUserAgent(const std::string& user_agent) {
    std::lock_guard<std::mutex> lock(options_mutex_);
    options_.user_agent = user_agent;
}

size_t LFStatsFetcher::GetActiveTaskCount() const {
    return active_tasks_.load();
}

template <typename F>
auto LFStatsFetcher::EnqueueTask(F&& f)
    -> std::future<std::invoke_result_t<F>> {
    using ReturnType = std::invoke_result_t<F>;
    auto task_ptr = std::make_shared<std::packaged_task<ReturnType()>>(
        std::forward<F>(f));
    std::future<ReturnType> fut = task_ptr->get_future();
    {
        std::unique_lock<std::mutex> lock(queue_mutex_);
        if (stop_workers_) {
            throw std::runtime_error("LFStatsFetcher worker pool is stopped.");
        }
        task_queue_.emplace([task_ptr]() { (*task_ptr)(); });
    }
    cv_.notify_one();
    return fut;
}

std::string LFStatsFetcher::FetchRemoteJson(const std::string& endpoint_path) {
    std::string base_url;
    std::string user_agent;
    std::string api_key;
    int64_t timeout_ms = 0;
    HttpTransport custom_transport;
    HttpTransportWithKey custom_transport_with_key;
    {
        std::lock_guard<std::mutex> lock(options_mutex_);
        base_url = options_.base_url;
        user_agent = options_.user_agent;
        api_key = options_.api_key;
        timeout_ms = options_.timeout_ms;
        custom_transport = http_transport_;
        custom_transport_with_key = http_transport_with_key_;
    }

    while (!base_url.empty() && base_url.back() == '/') {
        base_url.pop_back();
    }
    std::string norm_path = (endpoint_path.empty() || endpoint_path[0] != '/')
                                ? ("/" + endpoint_path)
                                : endpoint_path;
    std::string full_url = base_url + norm_path;
    std::cout << "[lfstats] [LIVE MODE] Fetching remote JSON from "
              << full_url << "...\n";

    try {
        if (custom_transport_with_key) {
            return custom_transport_with_key(
                full_url, user_agent, api_key, timeout_ms);
        }
        if (custom_transport) {
            return custom_transport(full_url, user_agent, timeout_ms);
        }

#ifdef _WIN32
        return DefaultWinHttpTransport(full_url, user_agent, api_key, timeout_ms);
#else
        throw std::runtime_error(
            "Direct HTTP transport not implemented on non-Windows platforms.");
#endif
    } catch (const std::exception& e) {
        std::string msg = e.what();
        const bool is_auth_error =
            msg.find("HTTP 401") != std::string::npos ||
            msg.find("HTTP 403") != std::string::npos;
        if (is_auth_error && msg.find("API key") == std::string::npos) {
            if (api_key.empty()) {
                msg += ": LFStats API key is missing "
                       "(set LFSTATS_API_KEY in .env or --lfstats-api-key).";
            } else {
                msg += ": LFStats API key is incorrect or unauthorized.";
            }
        }
        std::cerr << "[lfstats] Error fetching " << full_url << ": "
                  << msg << "\n";
        throw std::runtime_error(msg);
    }
}

std::string LFStatsFetcher::PostRemoteJson(
    const std::string& endpoint_path,
    const std::string& json_body) {
    std::string base_url;
    std::string user_agent;
    std::string api_key;
    int64_t timeout_ms = 0;
    HttpPostTransport custom_post_transport;
    {
        std::lock_guard<std::mutex> lock(options_mutex_);
        base_url = options_.base_url;
        user_agent = options_.user_agent;
        api_key = options_.api_key;
        timeout_ms = options_.timeout_ms;
        custom_post_transport = http_post_transport_;
    }

    while (!base_url.empty() && base_url.back() == '/') {
        base_url.pop_back();
    }
    std::string norm_path = (endpoint_path.empty() || endpoint_path[0] != '/')
                                ? ("/" + endpoint_path)
                                : endpoint_path;
    std::string full_url = base_url + norm_path;
    std::cout << "[lfstats] [LIVE MODE] Posting JSON to "
              << full_url << "...\n";

    try {
        if (custom_post_transport) {
            return custom_post_transport(
                full_url, json_body, user_agent, api_key, timeout_ms);
        }

#ifdef _WIN32
        return DefaultWinHttpPostTransport(
            full_url, json_body, user_agent, api_key, timeout_ms);
#else
        throw std::runtime_error(
            "Direct HTTP POST transport not implemented on non-Windows "
            "platforms.");
#endif
    } catch (const std::exception& e) {
        std::string msg = e.what();
        const bool is_auth_error =
            msg.find("HTTP 401") != std::string::npos ||
            msg.find("HTTP 403") != std::string::npos;
        if (is_auth_error && msg.find("API key") == std::string::npos) {
            if (api_key.empty()) {
                msg += ": LFStats API key is missing "
                       "(set LFSTATS_API_KEY in .env or --lfstats-api-key).";
            } else {
                msg += ": LFStats API key is incorrect or unauthorized.";
            }
        }
        std::cerr << "[lfstats] Error posting to " << full_url << ": "
                  << msg << "\n";
        throw std::runtime_error(msg);
    }
}

std::string LFStatsFetcher::LoadLocalFixture(
    const std::vector<std::string>& candidate_paths,
    const std::string& item_description) {
    for (const auto& path_str : candidate_paths) {
        std::filesystem::path p(path_str);
        std::vector<std::filesystem::path> attempts = {
            p,
            std::filesystem::path("..") / p,
            std::filesystem::path("../..") / p,
            std::filesystem::path("../../..") / p
        };
        for (const auto& attempt : attempts) {
            if (std::filesystem::exists(attempt) &&
                std::filesystem::is_regular_file(attempt)) {
                std::ifstream file(attempt, std::ios::in | std::ios::binary);
                if (file.is_open()) {
                    std::cout << "[lfstats] [TEST MODE] Loaded local fixture: "
                              << attempt.string() << " (" << item_description
                              << ")\n";
                    std::ostringstream ss;
                    ss << file.rdbuf();
                    return ss.str();
                }
            }
        }
    }

    for (const auto& def_dir : GetDefaultTestDataPaths()) {
        std::filesystem::path base(def_dir);
        for (const auto& path_str : candidate_paths) {
            std::filesystem::path p(path_str);
            std::filesystem::path filename = p.filename();
            std::vector<std::filesystem::path> attempts = {
                base / filename
            };
            if (p.has_parent_path()) {
                attempts.push_back(base / p.parent_path().filename() / filename);
            }
            for (const auto& attempt : attempts) {
                if (std::filesystem::exists(attempt) &&
                    std::filesystem::is_regular_file(attempt)) {
                    std::ifstream file(attempt, std::ios::in | std::ios::binary);
                    if (file.is_open()) {
                        std::cout << "[lfstats] [TEST MODE] Loaded local fixture: "
                                  << attempt.string() << " ("
                                  << item_description << ")\n";
                        std::ostringstream ss;
                        ss << file.rdbuf();
                        return ss.str();
                    }
                }
            }
        }
    }

    std::ostringstream searched;
    for (size_t i = 0; i < candidate_paths.size(); ++i) {
        if (i > 0) searched << ", ";
        searched << candidate_paths[i];
    }
    throw std::runtime_error(
        "No local fixture found for " + item_description +
        ". Checked: " + searched.str());
}

std::string LFStatsFetcher::FetchData(
    const std::string& endpoint_path,
    const std::vector<std::string>& candidate_paths,
    const std::string& item_description) {
    bool test_mode = false;
    {
        std::lock_guard<std::mutex> lock(options_mutex_);
        test_mode = options_.test_mode;
    }
    if (test_mode) {
        return LoadLocalFixture(candidate_paths, item_description);
    }
    return FetchRemoteJson(endpoint_path);
}

std::vector<CompetitionInfo> LFStatsFetcher::FetchCompetitions() {
    std::string test_dir;
    {
        std::lock_guard<std::mutex> lock(options_mutex_);
        test_dir = options_.test_data_dir;
    }

    std::filesystem::path base(test_dir);
    std::vector<std::string> candidates = {
        (base / "competitions.json").string(),
        (base / "competitions" / "competitions.json").string(),
        (base / "competitions" / "index.json").string()
    };

    std::string raw_json = FetchData(
        "/competitions", candidates, "competitions list");

    YAML::Node doc = YAML::Load(raw_json);
    YAML::Node items;
    if (doc.IsMap()) {
        if (!doc["data"] || !doc["data"].IsSequence()) {
            throw std::runtime_error("Expected 'data' field to be a list.");
        }
        items = doc["data"];
    } else if (doc.IsSequence()) {
        items = doc;
    } else {
        throw std::runtime_error(
            "Expected competitions response to be a map or sequence.");
    }

    std::vector<CompetitionInfo> results;
    for (size_t i = 0; i < items.size(); ++i) {
        const auto& item = items[i];
        if (!item.IsMap()) continue;
        std::string name =
            (item["name"] && !item["name"].IsNull())
                ? item["name"].as<std::string>()
                : "";
        std::string slug =
            (item["slug"] && !item["slug"].IsNull())
                ? item["slug"].as<std::string>()
                : "";
        if (!name.empty() || !slug.empty()) {
            results.emplace_back(name, slug);
        }
    }
    return results;
}

std::vector<CompetitionInfo> LFStatsFetcher::FetchAllCompetitions() {
    return FetchCompetitions();
}

std::vector<ScheduledGame> LFStatsFetcher::FetchCompetitionSchedule(
    const std::string& competition_slug) {
    std::string slug = TrimWhitespace(competition_slug);
    if (slug.empty()) {
        throw std::invalid_argument("competition_slug cannot be empty.");
    }

    std::string test_dir;
    {
        std::lock_guard<std::mutex> lock(options_mutex_);
        test_dir = options_.test_data_dir;
    }

    std::filesystem::path base(test_dir);
    std::vector<std::string> candidates = {
        (base / "competitions" / slug / "schedule.json").string(),
        (base / slug / "schedule.json").string(),
        (base / (slug + "_schedule.json")).string(),
        (base / (slug + ".json")).string()
    };

    std::string raw_json = FetchData(
        "/competitions/" + slug + "/schedule",
        candidates,
        "schedule for '" + slug + "'");

    YAML::Node doc = YAML::Load(raw_json);
    if (!doc.IsSequence()) {
        throw std::runtime_error("Expected schedule data to be a list.");
    }

    std::vector<ScheduledGame> schedule;
    schedule.reserve(doc.size());
    for (size_t i = 0; i < doc.size(); ++i) {
        schedule.push_back(ConvertNodeToScheduledGame(doc[i]));
    }
    return schedule;
}

std::vector<ScheduledGame> LFStatsFetcher::FetchSchedule(
    const std::string& competition_slug) {
    return FetchCompetitionSchedule(competition_slug);
}

std::vector<ScheduledGame> LFStatsFetcher::FetchTournamentSchedule(
    const std::string& tournament_slug) {
    return FetchCompetitionSchedule(tournament_slug);
}

std::future<std::vector<CompetitionInfo>>
LFStatsFetcher::FetchCompetitionsAsync() {
    return EnqueueTask([this]() { return FetchCompetitions(); });
}

std::future<std::vector<CompetitionInfo>>
LFStatsFetcher::FetchAllCompetitionsAsync() {
    return FetchCompetitionsAsync();
}

std::future<std::vector<ScheduledGame>>
LFStatsFetcher::FetchCompetitionScheduleAsync(
    const std::string& competition_slug) {
    return EnqueueTask([this, competition_slug]() {
        return FetchCompetitionSchedule(competition_slug);
    });
}

std::future<std::vector<ScheduledGame>>
LFStatsFetcher::FetchScheduleAsync(const std::string& competition_slug) {
    return FetchCompetitionScheduleAsync(competition_slug);
}

std::future<std::vector<ScheduledGame>>
LFStatsFetcher::FetchTournamentScheduleAsync(
    const std::string& tournament_slug) {
    return FetchCompetitionScheduleAsync(tournament_slug);
}

void LFStatsFetcher::FetchCompetitionsAsync(CompetitionsCallback callback) {
    EnqueueTask([this, callback = std::move(callback)]() {
        try {
            auto result = FetchCompetitions();
            callback(result, "");
        } catch (const std::exception& e) {
            callback({}, e.what());
        } catch (...) {
            callback({}, "Unknown error occurred while fetching competitions.");
        }
    });
}

void LFStatsFetcher::FetchCompetitionScheduleAsync(
    const std::string& competition_slug,
    ScheduleCallback callback) {
    EnqueueTask([this, competition_slug, callback = std::move(callback)]() {
        try {
            auto result = FetchCompetitionSchedule(competition_slug);
            callback(result, "");
        } catch (const std::exception& e) {
            callback({}, e.what());
        } catch (...) {
            callback({}, "Unknown error occurred while fetching schedule.");
        }
    });
}

void LFStatsFetcher::FetchTournamentScheduleAsync(
    const std::string& tournament_slug,
    ScheduleCallback callback) {
    FetchCompetitionScheduleAsync(tournament_slug, std::move(callback));
}

std::vector<CompetitionTeam> LFStatsFetcher::FetchCompetitionTeams(
    const std::string& competition_slug) {
    std::string slug = TrimWhitespace(competition_slug);
    if (slug.empty()) {
        throw std::invalid_argument("competition_slug cannot be empty.");
    }

    std::string test_dir;
    {
        std::lock_guard<std::mutex> lock(options_mutex_);
        test_dir = options_.test_data_dir;
    }

    std::filesystem::path base(test_dir);
    std::vector<std::string> candidates = {
        (base / "competitions" / slug / "stats.json").string(),
        (base / "competitions" / slug / "teams.json").string(),
        (base / slug / "stats.json").string(),
        (base / slug / "teams.json").string(),
        (base / (slug + "_stats.json")).string(),
        (base / (slug + "_teams.json")).string()
    };

    std::string raw_json = FetchData(
        "/competitions/" + slug + "/stats",
        candidates,
        "team details for '" + slug + "'");

    YAML::Node doc = YAML::Load(raw_json);
    return ConvertNodeToCompetitionTeams(doc, slug);
}

std::vector<CompetitionTeam> LFStatsFetcher::FetchTeams(
    const std::string& competition_slug) {
    return FetchCompetitionTeams(competition_slug);
}

std::future<std::vector<CompetitionTeam>>
LFStatsFetcher::FetchCompetitionTeamsAsync(
    const std::string& competition_slug) {
    return EnqueueTask([this, competition_slug]() {
        return FetchCompetitionTeams(competition_slug);
    });
}

std::future<std::vector<CompetitionTeam>>
LFStatsFetcher::FetchTeamsAsync(const std::string& competition_slug) {
    return FetchCompetitionTeamsAsync(competition_slug);
}

void LFStatsFetcher::FetchCompetitionTeamsAsync(
    const std::string& competition_slug,
    TeamsCallback callback) {
    EnqueueTask([this, competition_slug, callback = std::move(callback)]() {
        try {
            auto result = FetchCompetitionTeams(competition_slug);
            callback(result, "");
        } catch (const std::exception& e) {
            callback({}, e.what());
        } catch (...) {
            callback({}, "Unknown error occurred while fetching team details.");
        }
    });
}

std::vector<CompetitionPlayerInfo> LFStatsFetcher::FetchCompetitionPlayerDetails(
    const std::string& competition_slug) {
    std::string slug = TrimWhitespace(competition_slug);
    if (slug.empty()) {
        throw std::invalid_argument("competition_slug cannot be empty.");
    }

    std::string test_dir;
    {
        std::lock_guard<std::mutex> lock(options_mutex_);
        test_dir = options_.test_data_dir;
    }

    std::filesystem::path base(test_dir);
    std::vector<std::string> candidates = {
        (base / "competitions" / slug / "stats.json").string(),
        (base / "competitions" / slug / "teams.json").string(),
        (base / slug / "stats.json").string(),
        (base / slug / "teams.json").string(),
        (base / (slug + "_stats.json")).string(),
        (base / (slug + "_teams.json")).string()
    };

    std::string raw_json = FetchData(
        "/competitions/" + slug + "/stats",
        candidates,
        "player details for '" + slug + "'");

    YAML::Node doc = YAML::Load(raw_json);
    return ConvertNodeToCompetitionPlayers(doc, slug);
}

std::future<std::vector<CompetitionPlayerInfo>>
LFStatsFetcher::FetchCompetitionPlayerDetailsAsync(
    const std::string& competition_slug) {
    return EnqueueTask([this, competition_slug]() {
        return FetchCompetitionPlayerDetails(competition_slug);
    });
}

void LFStatsFetcher::FetchCompetitionPlayerDetailsAsync(
    const std::string& competition_slug,
    PlayersCallback callback) {
    EnqueueTask([this, competition_slug, callback = std::move(callback)]() {
        try {
            auto result = FetchCompetitionPlayerDetails(competition_slug);
            callback(result, "");
        } catch (const std::exception& e) {
            callback({}, e.what());
        } catch (...) {
            callback({}, "Unknown error occurred while fetching player details.");
        }
    });
}

std::string LFStatsFetcher::BuildPlayerSm5RoleStatsRequestBody(
    const std::vector<std::string>& player_ids) {
    std::ostringstream oss;
    oss << "{\"players\":[";
    bool first = true;
    for (const auto& id : player_ids) {
        const std::string trimmed = TrimWhitespace(id);
        if (trimmed.empty()) continue;
        if (!first) oss << ",";
        first = false;
        oss << "\"" << JsonEscape(trimmed) << "\"";
    }
    oss << "],\"scope\":{\"game_type\":\"sm5\"},"
        << "\"metrics\":[\"games\"],"
        << "\"breakdown\":[\"position\"],"
        << "\"include_rating\":false,"
        << "\"include_baseline\":false}";
    return oss.str();
}

std::vector<PlayerSm5RoleStats> LFStatsFetcher::ParsePlayerSm5RoleStatsJson(
    const std::string& raw_json) {
    YAML::Node doc = YAML::Load(raw_json);
    if (!doc.IsMap()) {
        throw std::runtime_error("Expected JSON object for player_stats.");
    }

    YAML::Node players_node;
    if (doc["data"] && doc["data"].IsMap() && doc["data"]["players"]) {
        players_node = doc["data"]["players"];
    } else if (doc["players"]) {
        players_node = doc["players"];
    } else {
        throw std::runtime_error(
            "Expected data.players array in player_stats response.");
    }

    if (!players_node.IsSequence()) {
        throw std::runtime_error("Expected players to be a list.");
    }

    std::vector<PlayerSm5RoleStats> results;
    results.reserve(players_node.size());
    for (size_t i = 0; i < players_node.size(); ++i) {
        const auto& item = players_node[i];
        if (!item.IsMap()) continue;

        PlayerSm5RoleStats stats;
        if (item["ipl_id"] && !item["ipl_id"].IsNull()) {
            stats.ipl_id = TrimWhitespace(item["ipl_id"].as<std::string>());
        }
        if (item["member_id"] && !item["member_id"].IsNull()) {
            stats.member_id = TrimWhitespace(
                item["member_id"].as<std::string>());
        }
        if (item["callsign"] && !item["callsign"].IsNull()) {
            stats.callsign = TrimWhitespace(item["callsign"].as<std::string>());
        }

        if (item["breakdown"] && item["breakdown"].IsSequence()) {
            const auto& breakdown = item["breakdown"];
            for (size_t j = 0; j < breakdown.size(); ++j) {
                const auto& cell = breakdown[j];
                if (!cell.IsMap()) continue;
                std::string pos;
                if (cell["position"] && !cell["position"].IsNull()) {
                    pos = TrimWhitespace(cell["position"].as<std::string>());
                }
                int games = 0;
                if (cell["games"] && !cell["games"].IsNull()) {
                    games = cell["games"].as<int>();
                }
                if (!pos.empty() && games > 0) {
                    stats.roles.push_back({pos, games});
                }
            }
        }

        std::stable_sort(
            stats.roles.begin(),
            stats.roles.end(),
            [](const PlayerSm5RoleCount& a, const PlayerSm5RoleCount& b) {
                if (a.games != b.games) return a.games > b.games;
                return a.role < b.role;
            });

        results.push_back(std::move(stats));
    }
    return results;
}

std::vector<PlayerSm5RoleStats> LFStatsFetcher::FetchPlayerSm5RoleStats(
    const std::vector<std::string>& player_ids) {
    std::vector<std::string> unique_ids;
    unique_ids.reserve(player_ids.size());
    for (const auto& raw_id : player_ids) {
        std::string trimmed = TrimWhitespace(raw_id);
        if (trimmed.empty()) continue;
        if (std::find(unique_ids.begin(), unique_ids.end(), trimmed) ==
            unique_ids.end()) {
            unique_ids.push_back(std::move(trimmed));
        }
    }
    if (unique_ids.empty()) {
        return {};
    }

    bool test_mode = false;
    std::string test_dir;
    {
        std::lock_guard<std::mutex> lock(options_mutex_);
        test_mode = options_.test_mode;
        test_dir = options_.test_data_dir;
    }

    if (test_mode) {
        std::filesystem::path base(test_dir);
        std::vector<std::string> candidates;
        if (unique_ids.size() == 1) {
            const std::string& id = unique_ids[0];
            const std::string clean_id = StripLeadingHash(id);
            candidates.push_back(
                (base / "query" / "player_stats" / (id + ".json")).string());
            if (clean_id != id) {
                candidates.push_back(
                    (base / "query" / "player_stats" /
                     (clean_id + ".json")).string());
            }
            candidates.push_back(
                (base / ("player_stats_" + id + ".json")).string());
            if (clean_id != id) {
                candidates.push_back(
                    (base / ("player_stats_" + clean_id + ".json")).string());
            }
        }
        candidates.push_back((base / "query" / "player_stats.json").string());
        candidates.push_back((base / "player_stats.json").string());

        const std::string raw_json = LoadLocalFixture(
            candidates, "SM5 role stats");
        auto parsed = ParsePlayerSm5RoleStatsJson(raw_json);
        if (unique_ids.size() == 1 && parsed.size() == 1) {
            return parsed;
        }
        std::vector<PlayerSm5RoleStats> matched;
        for (const auto& entry : parsed) {
            for (const auto& req_id : unique_ids) {
                if (MatchesRequestedPlayerId(entry, req_id)) {
                    matched.push_back(entry);
                    break;
                }
            }
        }
        return matched;
    }

    std::vector<PlayerSm5RoleStats> all_results;
    for (size_t offset = 0;
         offset < unique_ids.size();
         offset += kMaxQueryPlayersPerRequest) {
        const size_t end = (std::min)(
            unique_ids.size(), offset + kMaxQueryPlayersPerRequest);
        std::vector<std::string> batch(
            unique_ids.begin() + offset, unique_ids.begin() + end);

        try {
            const std::string raw_json = PostRemoteJson(
                "/query/v1/player_stats",
                BuildPlayerSm5RoleStatsRequestBody(batch));
            auto parsed = ParsePlayerSm5RoleStatsJson(raw_json);
            all_results.insert(
                all_results.end(),
                std::make_move_iterator(parsed.begin()),
                std::make_move_iterator(parsed.end()));
        } catch (const std::exception& e) {
            if (!IsNotFoundOrBadRequestError(e.what())) {
                throw;
            }
            if (batch.size() > 1) {
                for (const auto& single_id : batch) {
                    try {
                        const std::string raw_json = PostRemoteJson(
                            "/query/v1/player_stats",
                            BuildPlayerSm5RoleStatsRequestBody({single_id}));
                        auto parsed = ParsePlayerSm5RoleStatsJson(raw_json);
                        all_results.insert(
                            all_results.end(),
                            std::make_move_iterator(parsed.begin()),
                            std::make_move_iterator(parsed.end()));
                    } catch (const std::exception& single_err) {
                        if (!IsNotFoundOrBadRequestError(single_err.what())) {
                            throw;
                        }
                    }
                }
            }
        }
    }
    return all_results;
}

std::future<std::vector<PlayerSm5RoleStats>>
LFStatsFetcher::FetchPlayerSm5RoleStatsAsync(
    const std::vector<std::string>& player_ids) {
    return EnqueueTask([this, player_ids]() {
        return FetchPlayerSm5RoleStats(player_ids);
    });
}

void LFStatsFetcher::FetchPlayerSm5RoleStatsAsync(
    const std::vector<std::string>& player_ids,
    PlayerSm5RoleStatsCallback callback) {
    EnqueueTask([this, player_ids, callback = std::move(callback)]() {
        try {
            auto result = FetchPlayerSm5RoleStats(player_ids);
            callback(result, "");
        } catch (const std::exception& e) {
            callback({}, e.what());
        } catch (...) {
            callback(
                {},
                "Unknown error occurred while fetching player SM5 role stats.");
        }
    });
}

std::string LFStatsFetcher::BuildPlayerCompetitionRoleStatsRequestBody(
    const std::vector<std::string>& player_ids,
    const std::string& competition_slug) {
    std::ostringstream oss;
    oss << "{\"players\":[";
    bool first = true;
    for (const auto& id : player_ids) {
        const std::string trimmed = TrimWhitespace(id);
        if (trimmed.empty()) continue;
        if (!first) oss << ",";
        first = false;
        oss << "\"" << JsonEscape(trimmed) << "\"";
    }
    oss << "],\"scope\":";
    AppendScopeJson(oss, competition_slug, "");
    oss << ",\"metrics\":[\"games\",\"avg_hit_diff\"],"
        << "\"breakdown\":[\"position\"],"
        << "\"include_rating\":false,"
        << "\"include_baseline\":false}";
    return oss.str();
}

std::string LFStatsFetcher::BuildSearchGamesByPlayerRoleRequestBody(
    const std::string& player_id,
    const std::string& role,
    const std::string& competition_slug,
    const std::string& cursor) {
    const std::string trimmed_id = TrimWhitespace(player_id);
    const std::string role_lower = ToLowerStr(TrimWhitespace(role));
    const std::string trimmed_cursor = TrimWhitespace(cursor);

    std::ostringstream oss;
    oss << "{\"scope\":";
    AppendScopeJson(oss, competition_slug, role_lower);
    oss << ",\"players\":{\"include\":[\"" << JsonEscape(trimmed_id)
        << "\"],\"match\":\"all\"},"
        << "\"fields\":[\"teams\"],"
        << "\"include_rosters\":true,"
        << "\"legacy\":\"exclude\","
        << "\"limit\":100";
    if (!trimmed_cursor.empty()) {
        oss << ",\"cursor\":\"" << JsonEscape(trimmed_cursor) << "\"";
    }
    oss << "}";
    return oss.str();
}

std::vector<PlayerCompetitionRoleStats>
LFStatsFetcher::ParsePlayerCompetitionRoleStatsJson(
    const std::string& raw_json,
    const std::string& competition_slug) {
    YAML::Node doc = YAML::Load(raw_json);
    if (!doc.IsMap()) {
        throw std::runtime_error("Expected JSON object for player_stats.");
    }

    YAML::Node players_node;
    if (doc["data"] && doc["data"].IsMap() && doc["data"]["players"]) {
        players_node = doc["data"]["players"];
    } else if (doc["players"]) {
        players_node = doc["players"];
    } else {
        throw std::runtime_error(
            "Expected data.players array in player_stats response.");
    }

    if (!players_node.IsSequence()) {
        throw std::runtime_error("Expected players to be a list.");
    }

    const std::string norm_slug = TrimWhitespace(competition_slug);
    std::vector<PlayerCompetitionRoleStats> results;
    for (size_t i = 0; i < players_node.size(); ++i) {
        const auto& item = players_node[i];
        if (!item.IsMap()) continue;

        std::string ipl_id;
        std::string member_id;
        std::string callsign;
        if (item["ipl_id"] && !item["ipl_id"].IsNull()) {
            ipl_id = TrimWhitespace(item["ipl_id"].as<std::string>());
        }
        if (item["member_id"] && !item["member_id"].IsNull()) {
            member_id = TrimWhitespace(item["member_id"].as<std::string>());
        }
        if (item["callsign"] && !item["callsign"].IsNull()) {
            callsign = TrimWhitespace(item["callsign"].as<std::string>());
        }

        if (!item["breakdown"] || !item["breakdown"].IsSequence()) {
            continue;
        }
        const auto& breakdown = item["breakdown"];
        for (size_t j = 0; j < breakdown.size(); ++j) {
            const auto& cell = breakdown[j];
            if (!cell.IsMap()) continue;

            std::string pos;
            if (cell["position"] && !cell["position"].IsNull()) {
                pos = ToLowerStr(
                    TrimWhitespace(cell["position"].as<std::string>()));
            }
            if (pos.empty()) continue;

            int games = 0;
            if (cell["games"] && !cell["games"].IsNull()) {
                games = cell["games"].as<int>();
            }

            PlayerCompetitionRoleStats entry;
            entry.competition_slug = norm_slug;
            entry.role = pos;
            entry.ipl_id = ipl_id;
            entry.member_id = member_id;
            entry.callsign = callsign;
            entry.games = games;
            if (games > 0 && cell["avg_hit_diff"] &&
                !cell["avg_hit_diff"].IsNull()) {
                entry.avg_hit_diff = cell["avg_hit_diff"].as<double>();
            }
            results.push_back(std::move(entry));
        }
    }
    return results;
}

LFStatsFetcher::SearchGamesMaxScorePage
LFStatsFetcher::ParseSearchGamesMaxScoreJson(
    const std::string& raw_json,
    const std::string& requested_id,
    const std::string& ipl_id,
    const std::string& callsign,
    const std::string& role,
    bool exclude_mercenaries) {
    YAML::Node doc = YAML::Load(raw_json);
    if (!doc.IsMap()) {
        throw std::runtime_error("Expected JSON object for search_games.");
    }

    SearchGamesMaxScorePage page;
    std::string resolved_ipl = ipl_id;
    const std::string role_lower = ToLowerStr(TrimWhitespace(role));

    if (doc["meta"] && doc["meta"].IsMap()) {
        const auto& meta = doc["meta"];
        if (meta["truncated"] && !meta["truncated"].IsNull()) {
            page.truncated = meta["truncated"].as<bool>();
        }
        if (meta["next_cursor"] && !meta["next_cursor"].IsNull()) {
            page.next_cursor =
                TrimWhitespace(meta["next_cursor"].as<std::string>());
        }
        if (meta["resolved_players"] && meta["resolved_players"].IsMap()) {
            for (auto it = meta["resolved_players"].begin();
                 it != meta["resolved_players"].end();
                 ++it) {
                if (!it->second.IsMap()) continue;
                const std::string key =
                    ToLowerStr(TrimWhitespace(it->first.as<std::string>()));
                const std::string req_low =
                    ToLowerStr(TrimWhitespace(requested_id));
                if (key == req_low && it->second["ipl_id"] &&
                    !it->second["ipl_id"].IsNull()) {
                    resolved_ipl = TrimWhitespace(
                        it->second["ipl_id"].as<std::string>());
                    break;
                }
            }
        }
    }
    page.resolved_ipl_id = resolved_ipl;

    YAML::Node games_node;
    if (doc["data"] && doc["data"].IsSequence()) {
        games_node = doc["data"];
    } else {
        throw std::runtime_error(
            "Expected data array in search_games response.");
    }

    for (size_t gi = 0; gi < games_node.size(); ++gi) {
        const auto& game = games_node[gi];
        if (!game.IsMap() || !game["teams"] || !game["teams"].IsSequence()) {
            continue;
        }
        const auto& teams = game["teams"];
        for (size_t ti = 0; ti < teams.size(); ++ti) {
            const auto& team = teams[ti];
            if (!team.IsMap() || !team["players"] ||
                !team["players"].IsSequence()) {
                continue;
            }
            const auto& players = team["players"];
            for (size_t pi = 0; pi < players.size(); ++pi) {
                const auto& p = players[pi];
                if (!p.IsMap()) continue;

                std::string pos;
                if (p["position"] && !p["position"].IsNull()) {
                    pos = ToLowerStr(
                        TrimWhitespace(p["position"].as<std::string>()));
                }
                if (pos != role_lower) continue;

                if (exclude_mercenaries && p["is_mercenary"] &&
                    !p["is_mercenary"].IsNull() &&
                    p["is_mercenary"].as<bool>()) {
                    continue;
                }

                std::string p_ipl;
                std::string p_callsign;
                if (p["ipl_id"] && !p["ipl_id"].IsNull()) {
                    p_ipl = TrimWhitespace(p["ipl_id"].as<std::string>());
                }
                if (p["callsign"] && !p["callsign"].IsNull()) {
                    p_callsign =
                        TrimWhitespace(p["callsign"].as<std::string>());
                }

                bool matches = false;
                if (!p_ipl.empty()) {
                    matches =
                        MatchesPlayerIdentity(
                            p_ipl, "", "", requested_id) ||
                        (!resolved_ipl.empty() &&
                         MatchesPlayerIdentity(
                             p_ipl, "", "", resolved_ipl));
                } else if (!p_callsign.empty() && !callsign.empty()) {
                    matches =
                        ToLowerStr(p_callsign) == ToLowerStr(callsign);
                }
                if (!matches) continue;

                if (p["score"] && !p["score"].IsNull()) {
                    const int score = p["score"].as<int>();
                    if (!page.max_score.has_value() ||
                        score > *page.max_score) {
                        page.max_score = score;
                    }
                }
            }
        }
    }

    return page;
}

std::vector<PlayerCompetitionRoleStats>
LFStatsFetcher::FetchPlayerCompetitionRoleStats(
    const std::vector<PlayerCompetitionRoleQuery>& queries,
    const std::string& competition_slug) {
    const std::string norm_slug = TrimWhitespace(competition_slug);
    std::vector<PlayerCompetitionRoleQuery> unique_queries;
    std::vector<std::string> unique_ids;
    for (const auto& q : queries) {
        const std::string pid = TrimWhitespace(q.player_id);
        const std::string role_low = ToLowerStr(TrimWhitespace(q.role));
        if (pid.empty() || !IsValidSm5Position(role_low)) continue;

        bool dup = false;
        for (const auto& ex : unique_queries) {
            if (ToLowerStr(ex.player_id) == ToLowerStr(pid) &&
                ex.role == role_low) {
                dup = true;
                break;
            }
        }
        if (!dup) {
            unique_queries.push_back({pid, role_low});
        }
        if (std::find(unique_ids.begin(), unique_ids.end(), pid) ==
            unique_ids.end()) {
            unique_ids.push_back(pid);
        }
    }
    if (unique_queries.empty()) {
        return {};
    }

    bool test_mode = false;
    std::string test_dir;
    {
        std::lock_guard<std::mutex> lock(options_mutex_);
        test_mode = options_.test_mode;
        test_dir = options_.test_data_dir;
    }

    std::vector<PlayerCompetitionRoleStats> breakdown_cells;
    if (test_mode) {
        std::filesystem::path base(test_dir);
        std::vector<std::string> candidates;
        if (unique_ids.size() == 1) {
            const std::string& id = unique_ids[0];
            const std::string clean_id = StripLeadingHash(id);
            candidates.push_back(
                (base / "query" / "player_stats" / (id + ".json")).string());
            if (clean_id != id) {
                candidates.push_back(
                    (base / "query" / "player_stats" /
                     (clean_id + ".json")).string());
            }
            candidates.push_back(
                (base / ("player_stats_" + id + ".json")).string());
            if (clean_id != id) {
                candidates.push_back(
                    (base / ("player_stats_" + clean_id + ".json")).string());
            }
        }
        candidates.push_back((base / "query" / "player_stats.json").string());
        candidates.push_back((base / "player_stats.json").string());

        const std::string raw_json = LoadLocalFixture(
            candidates, "competition role stats");
        breakdown_cells = ParsePlayerCompetitionRoleStatsJson(
            raw_json, norm_slug);
    } else {
        for (size_t offset = 0;
             offset < unique_ids.size();
             offset += kMaxQueryPlayersPerRequest) {
            const size_t end = (std::min)(
                unique_ids.size(), offset + kMaxQueryPlayersPerRequest);
            std::vector<std::string> batch(
                unique_ids.begin() + offset, unique_ids.begin() + end);
            try {
                const std::string raw_json = PostRemoteJson(
                    "/query/v1/player_stats",
                    BuildPlayerCompetitionRoleStatsRequestBody(
                        batch, norm_slug));
                auto parsed = ParsePlayerCompetitionRoleStatsJson(
                    raw_json, norm_slug);
                breakdown_cells.insert(
                    breakdown_cells.end(),
                    std::make_move_iterator(parsed.begin()),
                    std::make_move_iterator(parsed.end()));
            } catch (const std::exception& e) {
                if (!IsNotFoundOrBadRequestError(e.what())) {
                    throw;
                }
                if (batch.size() > 1) {
                    for (const auto& single_id : batch) {
                        try {
                            const std::string raw_json = PostRemoteJson(
                                "/query/v1/player_stats",
                                BuildPlayerCompetitionRoleStatsRequestBody(
                                    {single_id}, norm_slug));
                            auto parsed = ParsePlayerCompetitionRoleStatsJson(
                                raw_json, norm_slug);
                            breakdown_cells.insert(
                                breakdown_cells.end(),
                                std::make_move_iterator(parsed.begin()),
                                std::make_move_iterator(parsed.end()));
                        } catch (const std::exception& single_err) {
                            if (!IsNotFoundOrBadRequestError(
                                    single_err.what())) {
                                throw;
                            }
                        }
                    }
                }
            }
        }
    }

    std::vector<PlayerCompetitionRoleStats> results;
    results.reserve(unique_queries.size());
    const bool exclude_mercenaries = !norm_slug.empty();

    for (const auto& q : unique_queries) {
        PlayerCompetitionRoleStats out;
        out.competition_slug = norm_slug;
        out.role = q.role;
        out.requested_id = q.player_id;
        if (!q.player_id.empty() && q.player_id[0] == '#') {
            out.ipl_id = q.player_id;
        } else if (q.player_id.find('-') != std::string::npos) {
            out.member_id = q.player_id;
        }

        for (const auto& cell : breakdown_cells) {
            if (!MatchesPlayerIdentity(
                    cell.ipl_id, cell.member_id, cell.callsign, q.player_id)) {
                continue;
            }
            if (!cell.ipl_id.empty()) out.ipl_id = cell.ipl_id;
            if (!cell.member_id.empty()) out.member_id = cell.member_id;
            if (!cell.callsign.empty()) out.callsign = cell.callsign;
            if (cell.role == q.role) {
                out.games = cell.games;
                out.avg_hit_diff = cell.avg_hit_diff;
                break;
            }
        }

        if (out.games > 0) {
            if (test_mode) {
                std::filesystem::path base(test_dir);
                const std::string clean_id = StripLeadingHash(q.player_id);
                std::vector<std::string> candidates = {
                    (base / "query" / "search_games" /
                     (q.player_id + "_" + q.role + ".json")).string(),
                    (base / "query" / "search_games" /
                     (clean_id + "_" + q.role + ".json")).string(),
                    (base / "query" / "search_games" /
                     (q.player_id + ".json")).string(),
                    (base / "query" / "search_games" /
                     (clean_id + ".json")).string(),
                    (base / ("search_games_" + q.player_id + ".json"))
                        .string(),
                    (base / ("search_games_" + clean_id + ".json")).string(),
                    (base / "query" / "search_games.json").string(),
                    (base / "search_games.json").string(),
                };
                try {
                    const std::string raw_games = LoadLocalFixture(
                        candidates, "search_games");
                    const auto page = ParseSearchGamesMaxScoreJson(
                        raw_games,
                        q.player_id,
                        out.ipl_id,
                        out.callsign,
                        q.role,
                        exclude_mercenaries);
                    if (out.ipl_id.empty() && !page.resolved_ipl_id.empty()) {
                        out.ipl_id = page.resolved_ipl_id;
                    }
                    out.highest_score = page.max_score;
                } catch (const std::runtime_error&) {
                    // Leave highest_score empty if no search_games fixture
                }
            } else {
                std::string cursor;
                std::optional<int> best_score;
                for (size_t page_idx = 0;
                     page_idx < kMaxSearchGamesPages;
                     ++page_idx) {
                    try {
                        const std::string raw_games = PostRemoteJson(
                            "/query/v1/search_games",
                            BuildSearchGamesByPlayerRoleRequestBody(
                                q.player_id, q.role, norm_slug, cursor));
                        const auto page = ParseSearchGamesMaxScoreJson(
                            raw_games,
                            q.player_id,
                            out.ipl_id,
                            out.callsign,
                            q.role,
                            exclude_mercenaries);
                        if (out.ipl_id.empty() &&
                            !page.resolved_ipl_id.empty()) {
                            out.ipl_id = page.resolved_ipl_id;
                        }
                        if (page.max_score.has_value() &&
                            (!best_score.has_value() ||
                             *page.max_score > *best_score)) {
                            best_score = page.max_score;
                        }
                        if (!page.truncated || page.next_cursor.empty()) {
                            break;
                        }
                        cursor = page.next_cursor;
                    } catch (const std::exception& e) {
                        if (!IsNotFoundOrBadRequestError(e.what())) {
                            throw;
                        }
                        break;
                    }
                }
                out.highest_score = best_score;
            }
        }

        results.push_back(std::move(out));
    }

    return results;
}

std::future<std::vector<PlayerCompetitionRoleStats>>
LFStatsFetcher::FetchPlayerCompetitionRoleStatsAsync(
    const std::vector<PlayerCompetitionRoleQuery>& queries,
    const std::string& competition_slug) {
    return EnqueueTask([this, queries, competition_slug]() {
        return FetchPlayerCompetitionRoleStats(queries, competition_slug);
    });
}

void LFStatsFetcher::FetchPlayerCompetitionRoleStatsAsync(
    const std::vector<PlayerCompetitionRoleQuery>& queries,
    const std::string& competition_slug,
    PlayerCompetitionRoleStatsCallback callback) {
    EnqueueTask(
        [this,
         queries,
         competition_slug,
         callback = std::move(callback)]() {
            try {
                auto result = FetchPlayerCompetitionRoleStats(
                    queries, competition_slug);
                callback(result, "");
            } catch (const std::exception& e) {
                callback({}, e.what());
            } catch (...) {
                callback(
                    {},
                    "Unknown error occurred while fetching player competition "
                    "role stats.");
            }
        });
}

}  // namespace live_renderer
