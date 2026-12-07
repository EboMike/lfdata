/**
 * Implementation of IPlayLaserforceFetcher for v2.iplaylaserforce.com.
 */

#include "live_renderer/iplaylaserforce/iplaylaserforce_fetcher.hpp"

#include <yaml-cpp/yaml.h>

#include <cctype>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <thread>
#include <utility>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winhttp.h>
#endif

namespace live_renderer {
namespace {

std::string UrlEncode(const std::string& value) {
    std::ostringstream encoded;
    for (unsigned char c : value) {
        if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
            encoded << static_cast<char>(c);
        } else {
            char buf[4];
            std::snprintf(buf, sizeof(buf), "%%%02X", c);
            encoded << buf;
        }
    }
    return encoded.str();
}

std::vector<int> ParseMemberIdParts(const std::string& member_id) {
    std::string normalized = member_id;
    for (char& c : normalized) {
        if (c == '-') {
            c = ' ';
        }
    }

    std::istringstream iss(normalized);
    std::vector<std::string> tokens;
    std::string tok;
    while (iss >> tok) {
        tokens.push_back(tok);
    }

    if (tokens.size() != 3) {
        throw std::invalid_argument(
            "Invalid member_id (expected 3 parts): " + member_id);
    }

    std::vector<int> parts;
    parts.reserve(3);
    for (const auto& t : tokens) {
        size_t idx = 0;
        int val = std::stoi(t, &idx);
        if (idx != t.size()) {
            throw std::invalid_argument(
                "Non-numeric component in member_id: " + member_id);
        }
        parts.push_back(val);
    }
    return parts;
}

#ifdef _WIN32
std::wstring Utf8ToWide(const std::string& str) {
    if (str.empty()) return std::wstring();
    int size_needed = MultiByteToWideChar(
        CP_UTF8, 0, str.c_str(), static_cast<int>(str.size()), nullptr, 0);
    std::wstring result(size_needed, 0);
    MultiByteToWideChar(
        CP_UTF8,
        0,
        str.c_str(),
        static_cast<int>(str.size()),
        &result[0],
        size_needed);
    return result;
}

std::string DefaultWinHttpPostTransport(
    const std::string& url_str,
    const std::string& form_body,
    const std::string& user_agent,
    int64_t timeout_ms) {
    std::wstring wide_url = Utf8ToWide(url_str);
    std::wstring wide_ua = Utf8ToWide(user_agent);

    URL_COMPONENTS url_comp{};
    url_comp.dwStructSize = sizeof(url_comp);
    url_comp.dwSchemeLength = static_cast<DWORD>(-1);
    url_comp.dwHostNameLength = static_cast<DWORD>(-1);
    url_comp.dwUrlPathLength = static_cast<DWORD>(-1);
    url_comp.dwExtraInfoLength = static_cast<DWORD>(-1);

    if (!WinHttpCrackUrl(wide_url.c_str(), 0, 0, &url_comp)) {
        throw std::runtime_error("Invalid URL: " + url_str);
    }

    std::wstring host(url_comp.lpszHostName, url_comp.dwHostNameLength);
    std::wstring path(url_comp.lpszUrlPath, url_comp.dwUrlPathLength);
    if (url_comp.dwExtraInfoLength > 0) {
        path.append(url_comp.lpszExtraInfo, url_comp.dwExtraInfoLength);
    }

    HINTERNET h_session = WinHttpOpen(
        wide_ua.c_str(),
        WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
        WINHTTP_NO_PROXY_NAME,
        WINHTTP_NO_PROXY_BYPASS,
        0);
    if (!h_session) {
        throw std::runtime_error("WinHttpOpen failed");
    }

    DWORD dw_timeout = static_cast<DWORD>(timeout_ms);
    WinHttpSetTimeouts(
        h_session, dw_timeout, dw_timeout, dw_timeout, dw_timeout);

    HINTERNET h_connect = WinHttpConnect(
        h_session, host.c_str(), url_comp.nPort, 0);
    if (!h_connect) {
        WinHttpCloseHandle(h_session);
        throw std::runtime_error("WinHttpConnect failed: " + url_str);
    }

    DWORD open_flags = (url_comp.nScheme == INTERNET_SCHEME_HTTPS)
                           ? WINHTTP_FLAG_SECURE
                           : 0;
    HINTERNET h_request = WinHttpOpenRequest(
        h_connect,
        L"POST",
        path.c_str(),
        nullptr,
        WINHTTP_NO_REFERER,
        WINHTTP_DEFAULT_ACCEPT_TYPES,
        open_flags);
    if (!h_request) {
        WinHttpCloseHandle(h_connect);
        WinHttpCloseHandle(h_session);
        throw std::runtime_error("WinHttpOpenRequest failed: " + url_str);
    }

    std::wstring headers =
        L"Content-Type: application/x-www-form-urlencoded\r\n"
        L"Accept: application/json\r\n";

    BOOL sent = WinHttpSendRequest(
        h_request,
        headers.c_str(),
        static_cast<DWORD>(-1),
        form_body.empty() ? WINHTTP_NO_REQUEST_DATA
                          : const_cast<char*>(form_body.data()),
        static_cast<DWORD>(form_body.size()),
        static_cast<DWORD>(form_body.size()),
        0);
    if (!sent || !WinHttpReceiveResponse(h_request, nullptr)) {
        WinHttpCloseHandle(h_request);
        WinHttpCloseHandle(h_connect);
        WinHttpCloseHandle(h_session);
        throw std::runtime_error("WinHttp POST request failed: " + url_str);
    }

    DWORD status_code = 0;
    DWORD status_size = sizeof(status_code);
    WinHttpQueryHeaders(
        h_request,
        WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
        WINHTTP_HEADER_NAME_BY_INDEX,
        &status_code,
        &status_size,
        WINHTTP_NO_HEADER_INDEX);

    if (status_code != 200) {
        WinHttpCloseHandle(h_request);
        WinHttpCloseHandle(h_connect);
        WinHttpCloseHandle(h_session);
        throw std::runtime_error(
            "HTTP " + std::to_string(status_code) + " from " + url_str);
    }

    std::string response;
    DWORD bytes_available = 0;
    while (WinHttpQueryDataAvailable(h_request, &bytes_available) &&
           bytes_available > 0) {
        std::vector<char> buffer(bytes_available);
        DWORD bytes_read = 0;
        if (WinHttpReadData(
                h_request, buffer.data(), bytes_available, &bytes_read) &&
            bytes_read > 0) {
            response.append(buffer.data(), bytes_read);
        }
    }

    WinHttpCloseHandle(h_request);
    WinHttpCloseHandle(h_connect);
    WinHttpCloseHandle(h_session);
    return response;
}
#else
std::string DefaultWinHttpPostTransport(
    const std::string& url_str,
    const std::string&,
    const std::string&,
    int64_t) {
    throw std::runtime_error(
        "HTTP POST transport not implemented on this platform for " + url_str);
}
#endif

std::string ReadFileContents(const std::filesystem::path& path) {
    std::ifstream file(path);
    if (!file.is_open()) {
        throw std::runtime_error(
            "Failed to open fixture file: " + path.string());
    }
    std::ostringstream ss;
    ss << file.rdbuf();
    return ss.str();
}

}  // namespace

IPlayLaserforceFetcher::IPlayLaserforceFetcher(
    const IPlayLaserforceFetcherOptions& options,
    HttpPostTransport transport)
    : options_(options),
      transport_(
          transport ? std::move(transport) : DefaultWinHttpPostTransport) {}

std::string IPlayLaserforceFetcher::BuildMemberDetailsFormBody(
    const std::string& member_id,
    const std::string& entity_id) {
    if (member_id.empty() && entity_id.empty()) {
        throw std::invalid_argument(
            "Either member_id or entity_id must be provided.");
    }

    std::vector<int> parts = {0, 0, 0};
    if (!member_id.empty()) {
        parts = ParseMemberIdParts(member_id);
    }

    std::ostringstream body;
    body << "requestId=1"
         << "&regionId=9999"
         << "&siteId=9999"
         << "&memberRegion=" << parts[0]
         << "&memberSite=" << parts[1]
         << "&memberId=" << parts[2]
         << "&token=" << UrlEncode(entity_id);
    return body.str();
}

MemberDetails IPlayLaserforceFetcher::ParseMemberDetailsJson(
    const std::string& json_str) {
    YAML::Node root;
    try {
        root = YAML::Load(json_str);
    } catch (const YAML::Exception& e) {
        throw std::runtime_error(
            std::string("Failed to parse memberDetails JSON: ") + e.what());
    }

    if (!root.IsMap()) {
        throw std::runtime_error("Expected JSON object for memberDetails.");
    }

    MemberDetails details;
    if (root["requestId"] && !root["requestId"].IsNull()) {
        details.request_id = root["requestId"].as<int>();
    }

    const YAML::Node centres_node = root["centre"];
    if (!centres_node) {
        return details;
    }
    if (!centres_node.IsSequence()) {
        throw std::runtime_error("Expected 'centre' to be an array.");
    }

    for (size_t i = 0; i < centres_node.size(); ++i) {
        const YAML::Node& c = centres_node[i];
        if (!c.IsMap()) continue;

        MemberCentreDetails centre;
        if (c["name"] && !c["name"].IsNull()) {
            centre.name = c["name"].as<std::string>();
        }
        if (c["codename"] && !c["codename"].IsNull()) {
            centre.codename = c["codename"].as<std::string>();
        }
        if (c["avatar"] && !c["avatar"].IsNull()) {
            centre.avatar = c["avatar"].as<std::string>();
        }
        if (c["joined"] && !c["joined"].IsNull()) {
            centre.joined = c["joined"].as<std::string>();
        }
        if (c["missions"] && !c["missions"].IsNull()) {
            centre.missions = c["missions"].as<int>();
        }
        if (c["skillLevelNum"] && !c["skillLevelNum"].IsNull()) {
            centre.skill_level_num = c["skillLevelNum"].as<int>();
        }
        if (c["skillLevelName"] && !c["skillLevelName"].IsNull()) {
            centre.skill_level_name = c["skillLevelName"].as<std::string>();
        }

        const YAML::Node summary_node = c["summary"];
        if (summary_node && summary_node.IsSequence()) {
            for (size_t j = 0; j < summary_node.size(); ++j) {
                const YAML::Node& row = summary_node[j];
                if (!row.IsSequence() || row.size() < 5) continue;

                GameTypeSummary item;
                if (!row[0].IsNull()) item.game_type = row[0].as<std::string>();
                if (!row[1].IsNull()) item.missions = row[1].as<int>();
                if (!row[2].IsNull()) {
                    item.last_played = row[2].as<std::string>();
                }
                if (!row[3].IsNull()) item.best_score = row[3].as<int>();
                if (!row[4].IsNull()) item.avg_score = row[4].as<int>();
                centre.summary.push_back(std::move(item));
            }
        }

        details.centres.push_back(std::move(centre));
    }

    return details;
}

std::string IPlayLaserforceFetcher::LoadTestFixture(
    const std::string& member_id,
    const std::string& entity_id) const {
    const std::filesystem::path base(options_.test_data_dir);
    const std::string key = !entity_id.empty() ? entity_id : member_id;
    if (!key.empty()) {
        const std::filesystem::path specific =
            base / ("member_details_" + key + ".json");
        if (std::filesystem::exists(specific)) {
            return ReadFileContents(specific);
        }
    }
    const std::filesystem::path fallback = base / "member_details.json";
    return ReadFileContents(fallback);
}

MemberDetails IPlayLaserforceFetcher::FetchMemberDetails(
    const std::string& member_id,
    const std::string& entity_id) const {
    const std::string form_body =
        BuildMemberDetailsFormBody(member_id, entity_id);
    std::string raw_json;
    if (options_.test_mode) {
        raw_json = LoadTestFixture(member_id, entity_id);
    } else {
        raw_json = transport_(
            options_.endpoint_url,
            form_body,
            options_.user_agent,
            options_.timeout_ms);
    }
    return ParseMemberDetailsJson(raw_json);
}

std::future<MemberDetails> IPlayLaserforceFetcher::FetchMemberDetailsAsync(
    const std::string& member_id,
    const std::string& entity_id) const {
    auto options = options_;
    auto transport = transport_;
    return std::async(
        std::launch::async,
        [options, transport, member_id, entity_id]() {
            IPlayLaserforceFetcher fetcher(options, transport);
            return fetcher.FetchMemberDetails(member_id, entity_id);
        });
}

void IPlayLaserforceFetcher::FetchMemberDetailsAsync(
    const std::string& member_id,
    const std::string& entity_id,
    MemberDetailsCallback callback) const {
    auto options = options_;
    auto transport = transport_;
    std::thread([options, transport, member_id, entity_id,
                 cb = std::move(callback)]() {
        try {
            IPlayLaserforceFetcher fetcher(options, transport);
            MemberDetails details =
                fetcher.FetchMemberDetails(member_id, entity_id);
            if (cb) cb(details, "");
        } catch (const std::exception& e) {
            if (cb) cb(MemberDetails{}, e.what());
        }
    }).detach();
}

}  // namespace live_renderer
