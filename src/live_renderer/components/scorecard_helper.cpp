#include "live_renderer/components/scorecard_helper.hpp"
#include <algorithm>
#include <cctype>
#include <iomanip>
#include <sstream>

namespace live_renderer {

namespace {

std::string ToLowerTrimmed(std::string_view input) {
    size_t start = 0;
    while (start < input.size() &&
           std::isspace(static_cast<unsigned char>(input[start]))) {
        ++start;
    }
    size_t end = input.size();
    while (end > start &&
           std::isspace(static_cast<unsigned char>(input[end - 1]))) {
        --end;
    }
    std::string out;
    out.reserve(end - start);
    for (size_t i = start; i < end; ++i) {
        out.push_back(
            static_cast<char>(std::tolower(static_cast<unsigned char>(input[i]))));
    }
    return out;
}

bool IsSm5GameType(const std::string& game_type) {
    const std::string lower = ToLowerTrimmed(game_type);
    return lower == "sm5" || lower == "space marines 5";
}

int GetSm5RoleSortPriority(const std::string& role) {
    const std::string lower = ToLowerTrimmed(role);
    if (lower == "commander") return 0;
    if (lower == "heavy") return 1;
    if (lower == "scout") return 2;
    if (lower == "ammo") return 3;
    if (lower == "medic") return 4;
    return 5;
}

}  // namespace

PlayerSortOrder ScorecardHelper::ParsePlayerSortOrder(
    const std::string& sort_order) {
    const std::string lower = ToLowerTrimmed(sort_order);
    if (lower == "index") {
        return PlayerSortOrder::Index;
    }
    if (lower == "role" || lower == "by_role" || lower == "by role") {
        return PlayerSortOrder::Role;
    }
    return PlayerSortOrder::Ranking;
}

TeamSortOrder ScorecardHelper::ParseTeamSortOrder(
    const std::string& sort_order) {
    const std::string lower = ToLowerTrimmed(sort_order);
    if (lower == "index") {
        return TeamSortOrder::Index;
    }
    return TeamSortOrder::Ranking;
}

static std::string DarkenHexColor(const std::string& hex) {
    if (hex.size() < 7 || hex[0] != '#') return hex;
    int r = 0, g = 0, b = 0;
    try {
        r = std::stoi(hex.substr(1, 2), nullptr, 16);
        g = std::stoi(hex.substr(3, 2), nullptr, 16);
        b = std::stoi(hex.substr(5, 2), nullptr, 16);
    } catch (...) {
        return hex;
    }
    r = r / 2;
    g = g / 2;
    b = b / 2;
    std::ostringstream oss;
    oss << "#" << std::hex << std::setfill('0')
        << std::setw(2) << r
        << std::setw(2) << g
        << std::setw(2) << b;
    return oss.str();
}

std::vector<int> ScorecardHelper::GetSortedTeamIds(
    const GameStateSnapshot& state,
    TeamSortOrder sort_order) {
    std::vector<int> team_ids;
    for (const auto& [id, team] : state.teams) {
        if (!team.player_ids.empty()) {
            team_ids.push_back(id);
        }
    }

    if (sort_order == TeamSortOrder::Ranking && !state.team_rankings.empty()) {
        std::vector<int> ranked;
        for (int id : state.team_rankings) {
            auto it = state.teams.find(id);
            if (it != state.teams.end() && !it->second.player_ids.empty()) {
                ranked.push_back(id);
            }
        }
        for (int id : team_ids) {
            if (std::find(ranked.begin(), ranked.end(), id) == ranked.end()) {
                ranked.push_back(id);
            }
        }
        return ranked;
    }

    std::sort(team_ids.begin(), team_ids.end());
    return team_ids;
}

int ScorecardHelper::ResolveTeamId(
    const GameStateSnapshot& state,
    int team_index) {
    if (team_index < 0) {
        return -1;
    }
    std::vector<int> team_ids = GetSortedTeamIds(state, TeamSortOrder::Index);
    if (team_ids.empty() && !state.teams.empty()) {
        for (const auto& [id, team] : state.teams) {
            team_ids.push_back(id);
        }
        std::sort(team_ids.begin(), team_ids.end());
    }
    if (static_cast<size_t>(team_index) < team_ids.size()) {
        return team_ids[static_cast<size_t>(team_index)];
    }
    return -1;
}

int ScorecardHelper::ResolveEffectiveTeamId(
    const GameStateSnapshot& state,
    int team_index) {
    int resolved = ResolveTeamId(state, team_index);
    if (resolved <= 0 && team_index < 0) {
        std::vector<int> ids = GetSortedTeamIds(state, TeamSortOrder::Index);
        if (ids.empty() && !state.teams.empty()) {
            for (const auto& [id, team] : state.teams) {
                ids.push_back(id);
            }
            std::sort(ids.begin(), ids.end());
        }
        if (!ids.empty()) {
            resolved = ids[0];
        }
    }
    return resolved;
}

std::string ScorecardHelper::ResolveTeamName(
    const GameStateSnapshot& state,
    int team_id) {
    if (team_id <= 0) {
        return "";
    }
    auto tit = state.teams.find(team_id);
    if (tit == state.teams.end()) {
        return "";
    }
    for (int pid : tit->second.player_ids) {
        auto pit = state.players.find(pid);
        if (pit != state.players.end() && !pit->second.is_dummy &&
            !pit->second.team_name.empty()) {
            return pit->second.team_name;
        }
    }
    for (const auto& [pid, p] : state.players) {
        if (!p.is_dummy && p.team_id == team_id && !p.team_name.empty()) {
            return p.team_name;
        }
    }
    return tit->second.name;
}

int ScorecardHelper::ResolveEffectiveTeamId(
    const GameStateSnapshot& state,
    int team_index) {
    int resolved = ResolveTeamId(state, team_index);
    if (resolved <= 0 && team_index < 0) {
        std::vector<int> ids = GetSortedTeamIds(state, TeamSortOrder::Index);
        if (ids.empty() && !state.teams.empty()) {
            for (const auto& [id, team] : state.teams) {
                ids.push_back(id);
            }
            std::sort(ids.begin(), ids.end());
        }
        if (!ids.empty()) {
            resolved = ids[0];
        }
    }
    return resolved;
}

std::string ScorecardHelper::ResolveTeamName(
    const GameStateSnapshot& state,
    int team_id) {
    if (team_id <= 0) {
        return "";
    }
    auto tit = state.teams.find(team_id);
    if (tit == state.teams.end()) {
        return "";
    }
    for (int pid : tit->second.player_ids) {
        auto pit = state.players.find(pid);
        if (pit != state.players.end() && !pit->second.is_dummy &&
            !pit->second.team_name.empty()) {
            return pit->second.team_name;
        }
    }
    for (const auto& [pid, p] : state.players) {
        if (!p.is_dummy && p.team_id == team_id && !p.team_name.empty()) {
            return p.team_name;
        }
    }
    return tit->second.name;
}

int ScorecardHelper::ResolveEffectiveTeamId(
    const GameStateSnapshot& state,
    int team_index) {
    int team_id = ResolveTeamId(state, team_index);
    if (team_id <= 0 && team_index < 0) {
        std::vector<int> team_ids = GetSortedTeamIds(state, TeamSortOrder::Index);
        if (team_ids.empty() && !state.teams.empty()) {
            for (const auto& [id, team] : state.teams) {
                team_ids.push_back(id);
            }
            std::sort(team_ids.begin(), team_ids.end());
        }
        if (!team_ids.empty()) {
            team_id = team_ids[0];
        }
    }
    return team_id;
}

std::string ScorecardHelper::ResolveTeamName(
    const GameStateSnapshot& state,
    int team_id) {
    if (team_id <= 0) {
        return "";
    }
    auto tit = state.teams.find(team_id);
    if (tit == state.teams.end()) {
        return "";
    }
    for (int pid : tit->second.player_ids) {
        auto pit = state.players.find(pid);
        if (pit != state.players.end() && !pit->second.is_dummy &&
            !pit->second.team_name.empty()) {
            return pit->second.team_name;
        }
    }
    for (const auto& [pid, p] : state.players) {
        if (!p.is_dummy && p.team_id == team_id && !p.team_name.empty()) {
            return p.team_name;
        }
    }
    return tit->second.name;
}

std::vector<int> ScorecardHelper::GetSortedPlayerIds(
    const GameStateSnapshot& state,
    int team_id,
    PlayerSortOrder sort_order,
    bool add_totals) {
    std::vector<int> players;
    auto it = state.teams.find(team_id);
    if (it == state.teams.end()) return players;

    const auto& team = it->second;
    players = team.player_ids;

    // Filter out dummy players if they somehow exist in team.player_ids
    players.erase(
        std::remove_if(players.begin(), players.end(), [&](int id) {
            auto pit = state.players.find(id);
            return (pit != state.players.end() && pit->second.is_dummy) ||
                   (id == team.dummy_player_id);
        }),
        players.end());

    if (sort_order == PlayerSortOrder::Ranking) {
        auto rank_it = state.player_rankings_by_team.find(team_id);
        if (rank_it != state.player_rankings_by_team.end() &&
            !rank_it->second.empty()) {
            std::vector<int> ranked;
            for (int id : rank_it->second) {
                if (std::find(players.begin(), players.end(), id) !=
                    players.end()) {
                    ranked.push_back(id);
                }
            }
            for (int id : players) {
                if (std::find(ranked.begin(), ranked.end(), id) ==
                    ranked.end()) {
                    ranked.push_back(id);
                }
            }
            players = ranked;
        }
    } else if (sort_order == PlayerSortOrder::Role) {
        if (IsSm5GameType(state.game_type)) {
            std::stable_sort(
                players.begin(),
                players.end(),
                [&](int lhs_id, int rhs_id) {
                    const auto lhs_it = state.players.find(lhs_id);
                    const auto rhs_it = state.players.find(rhs_id);
                    const int lhs_prio = (lhs_it != state.players.end())
                        ? GetSm5RoleSortPriority(lhs_it->second.role)
                        : 5;
                    const int rhs_prio = (rhs_it != state.players.end())
                        ? GetSm5RoleSortPriority(rhs_it->second.role)
                        : 5;
                    return lhs_prio < rhs_prio;
                });
        }
    } else {
        std::sort(players.begin(), players.end());
    }

    // Only append totals if the team actually has active players
    if (add_totals && !players.empty() && team.dummy_player_id > 0) {
        players.push_back(team.dummy_player_id);
    }

    return players;
}

std::string ScorecardHelper::GetRowTextColor(
    const PlayerSnapshot& player,
    const std::string& team_rgb) {
    if (player.is_dummy) {
        return team_rgb;
    }
    // Out of lives or Dead (state 4)
    if (player.lives <= 0 || player.state == 4) {
        return "#808080";
    }
    // Down (state 3) or Resettable (state 2)
    if (player.state == 3 || player.state == 2) {
        return DarkenHexColor(team_rgb);
    }
    // Normal active player
    return team_rgb;
}

std::array<float, 4> ScorecardHelper::ComputeTeamTint(
    const std::string& team_rgb,
    float tint_amount) {
    if (tint_amount <= 0.0f) {
        return {1.0f, 1.0f, 1.0f, 1.0f};
    }
    const float t = std::clamp(tint_amount, 0.0f, 1.0f);
    if (team_rgb.size() < 7 || team_rgb[0] != '#') {
        return {1.0f, 1.0f, 1.0f, 1.0f};
    }
    int r = 255;
    int g = 255;
    int b = 255;
    try {
        r = std::stoi(team_rgb.substr(1, 2), nullptr, 16);
        g = std::stoi(team_rgb.substr(3, 2), nullptr, 16);
        b = std::stoi(team_rgb.substr(5, 2), nullptr, 16);
    } catch (...) {
        return {1.0f, 1.0f, 1.0f, 1.0f};
    }
    const float team_r = r / 255.0f;
    const float team_g = g / 255.0f;
    const float team_b = b / 255.0f;

    return {
        1.0f + t * (team_r - 1.0f),
        1.0f + t * (team_g - 1.0f),
        1.0f + t * (team_b - 1.0f),
        1.0f
    };
}

std::array<float, 4> ScorecardHelper::ParseHexColor(
    const std::string& hex,
    float default_alpha) {
    if (hex.empty() || hex[0] != '#') {
        return {1.0f, 1.0f, 1.0f, default_alpha};
    }
    try {
        if (hex.size() == 7) {
            int r = std::stoi(hex.substr(1, 2), nullptr, 16);
            int g = std::stoi(hex.substr(3, 2), nullptr, 16);
            int b = std::stoi(hex.substr(5, 2), nullptr, 16);
            return {r / 255.0f, g / 255.0f, b / 255.0f, default_alpha};
        }
        if (hex.size() == 9) {
            int r = std::stoi(hex.substr(1, 2), nullptr, 16);
            int g = std::stoi(hex.substr(3, 2), nullptr, 16);
            int b = std::stoi(hex.substr(5, 2), nullptr, 16);
            int a = std::stoi(hex.substr(7, 2), nullptr, 16);
            return {r / 255.0f, g / 255.0f, b / 255.0f, a / 255.0f};
        }
    } catch (...) {
        return {1.0f, 1.0f, 1.0f, default_alpha};
    }
    return {1.0f, 1.0f, 1.0f, default_alpha};
}

}  // namespace live_renderer

