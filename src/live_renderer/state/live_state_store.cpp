#include "live_renderer/state/live_state_store.hpp"
#include <algorithm>
#include <chrono>
#include <sstream>
#include "live_renderer/config/global_config.hpp"

namespace live_renderer {

static int64_t GetCurrentSteadyMillis() {
    auto now = std::chrono::steady_clock::now().time_since_epoch();
    return std::chrono::duration_cast<std::chrono::milliseconds>(now).count();
}

static std::string NormalizeEntityId(const std::string& id) {
    if (id.empty()) return "";
    size_t start = 0;
    while (start < id.size() &&
           (id[start] == '#' || id[start] == '@' || id[start] == ' ')) {
        start++;
    }
    return id.substr(start);
}

static std::string ToLowerTrim(const std::string& str) {
    if (str.empty()) return "";
    size_t start = str.find_first_not_of(" \t\r\n");
    if (start == std::string::npos) return "";
    size_t end = str.find_last_not_of(" \t\r\n");
    std::string trimmed = str.substr(start, end - start + 1);
    for (char& c : trimmed) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return trimmed;
}

static int GetMaxHitpointsForRole(const std::string& role) {
    const std::string lower = ToLowerTrim(role);
    if (lower.find("commander") != std::string::npos ||
        lower.find("heavy") != std::string::npos) {
        return 3;
    }
    return 1;
}

LiveStateStore::LiveStateStore()
    : default_profile_picture_url_(kDefaultProfilePictureUrl) {
    state_.version = 1;
    state_.in_session = false;
    state_.game_over = false;
}

GameStateSnapshot LiveStateStore::GetSnapshot() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return state_;
}

void LiveStateStore::BumpVersionLocked() {
    state_.version++;
}

void LiveStateStore::ClearState() {
    std::lock_guard<std::mutex> lock(mutex_);
    const uint64_t next_version = state_.version + 1;
    state_ = GameStateSnapshot();
    state_.version = next_version;
    state_.in_session = false;
    state_.game_over = false;
    RecomputeCompetitionValuesLocked();
}

void LiveStateStore::ResetSession() {
    std::lock_guard<std::mutex> lock(mutex_);
    const uint64_t next_version = state_.version + 1;
    state_ = GameStateSnapshot();
    state_.version = next_version;
    state_.game_session_id = ++session_counter_;
    state_.in_session = true;
    state_.game_over = false;
    state_.game_start_time_local_ms = GetCurrentSteadyMillis();
    RecomputeCompetitionValuesLocked();
}

void LiveStateStore::SetGameOver(int64_t timestamp_ms) {
    std::lock_guard<std::mutex> lock(mutex_);
    state_.game_over = true;
    state_.latest_event_time_ms = timestamp_ms;
    BumpVersionLocked();
}

void LiveStateStore::SetGameType(const std::string& type, int max_length_seconds) {
    std::lock_guard<std::mutex> lock(mutex_);
    state_.game_type = type;
    state_.max_game_length_seconds = max_length_seconds;
    BumpVersionLocked();
}

void LiveStateStore::SetGameStartTime(const std::string& /*timestamp_str*/) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!state_.in_session && state_.game_session_id == 0) {
        state_.game_session_id = ++session_counter_;
    }
    state_.in_session = true;
    state_.game_start_time_local_ms = GetCurrentSteadyMillis();
    BumpVersionLocked();
}

void LiveStateStore::SetCenterInfo(const std::string& center_id, const std::string& center_name) {
    std::lock_guard<std::mutex> lock(mutex_);
    state_.center_id = center_id;
    state_.center_name = center_name;
    BumpVersionLocked();
}

void LiveStateStore::SetBallCarrier(int player_id) {
    std::lock_guard<std::mutex> lock(mutex_);
    state_.ball_carrier_player_id = player_id;
    BumpVersionLocked();
}

static void TrimTrailingZeroFocusPlayers(std::vector<int>& focus_ids) {
    while (!focus_ids.empty() && focus_ids.back() <= 0) {
        focus_ids.pop_back();
    }
}

void LiveStateStore::SetFocusPlayer(size_t slot_index, int player_id) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (player_id > 0) {
        auto pit = state_.players.find(player_id);
        if (pit == state_.players.end() || pit->second.is_dummy) {
            return;
        }
        if (state_.focus_player_ids.size() <= slot_index) {
            state_.focus_player_ids.resize(slot_index + 1, 0);
        }
        state_.focus_player_ids[slot_index] = player_id;
        BumpVersionLocked();
        return;
    }

    if (slot_index < state_.focus_player_ids.size()) {
        state_.focus_player_ids[slot_index] = 0;
        TrimTrailingZeroFocusPlayers(state_.focus_player_ids);
        BumpVersionLocked();
    }
}

void LiveStateStore::SetFocusPlayers(const std::vector<int>& player_ids) {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<int> validated;
    validated.reserve(player_ids.size());
    for (int pid : player_ids) {
        if (pid > 0) {
            auto pit = state_.players.find(pid);
            if (pit != state_.players.end() && !pit->second.is_dummy) {
                validated.push_back(pid);
                continue;
            }
        }
        validated.push_back(0);
    }
    TrimTrailingZeroFocusPlayers(validated);
    state_.focus_player_ids = std::move(validated);
    BumpVersionLocked();
}

int LiveStateStore::GetFocusPlayerId(size_t slot_index) const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (slot_index >= state_.focus_player_ids.size()) {
        return 0;
    }
    return state_.focus_player_ids[slot_index];
}

std::vector<int> LiveStateStore::GetFocusPlayerIds() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return state_.focus_player_ids;
}

void LiveStateStore::UpdateTeamDescription(
    int team_id,
    const std::string& name,
    const std::string& rgb,
    int dummy_player_id) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto& team = state_.teams[team_id];
    team.id = team_id;
    team.name = name;
    team.rgb = rgb;
    team.dummy_player_id = dummy_player_id;
    if (dummy_player_id > 0) {
        state_.players[dummy_player_id].id = dummy_player_id;
        state_.players[dummy_player_id].team_id = team_id;
        state_.players[dummy_player_id].is_dummy = true;
        auto& p_ids = team.player_ids;
        p_ids.erase(
            std::remove(p_ids.begin(), p_ids.end(), dummy_player_id),
            p_ids.end());
        for (int& fid : state_.focus_player_ids) {
            if (fid == dummy_player_id) {
                fid = 0;
            }
        }
        TrimTrailingZeroFocusPlayers(state_.focus_player_ids);
    }
    BumpVersionLocked();
}

void LiveStateStore::UpdateTeamScore(int team_id, int score) {
    std::lock_guard<std::mutex> lock(mutex_);
    state_.teams[team_id].score = score;

    if (state_.teams.size() >= 2) {
        int t1_score = 0;
        int t2_score = 0;
        auto it1 = state_.teams.find(1);
        auto it2 = state_.teams.find(2);
        if (it1 != state_.teams.end() && it2 != state_.teams.end()) {
            t1_score = it1->second.score;
            t2_score = it2->second.score;
        } else {
            std::vector<int> ids;
            ids.reserve(state_.teams.size());
            for (const auto& [id, _] : state_.teams) {
                ids.push_back(id);
            }
            std::sort(ids.begin(), ids.end());
            t1_score = state_.teams.at(ids[0]).score;
            t2_score = state_.teams.at(ids[1]).score;
        }
        const int diff = t1_score - t2_score;
        const int64_t t_ms = std::max<int64_t>(0, state_.latest_event_time_ms);
        if (state_.momentum_history.empty() && t_ms > 0) {
            state_.momentum_history.push_back({0, 0});
        }
        if (!state_.momentum_history.empty() &&
            state_.momentum_history.back().time_ms == t_ms) {
            state_.momentum_history.back().score_diff = diff;
        } else {
            state_.momentum_history.push_back({t_ms, diff});
        }
    }

    BumpVersionLocked();
}

void LiveStateStore::UpdateTeamRankings(const std::vector<int>& team_ids) {
    std::lock_guard<std::mutex> lock(mutex_);
    state_.team_rankings = team_ids;
    BumpVersionLocked();
}

const PlayerDetailsUpdate* LiveStateStore::FindPlayerDetailsLocked(
    const std::string& entity_id, const std::string& name) const {
    if (!entity_id.empty()) {
        auto it = competition_player_details_.find(entity_id);
        if (it != competition_player_details_.end()) return &it->second;

        std::string norm = NormalizeEntityId(entity_id);
        if (!norm.empty()) {
            it = competition_player_details_.find(norm);
            if (it != competition_player_details_.end()) return &it->second;

            auto dash = norm.rfind('-');
            if (dash != std::string::npos && dash + 1 < norm.size()) {
                it = competition_player_details_.find(norm.substr(dash + 1));
                if (it != competition_player_details_.end()) return &it->second;
            }
        }
    }

    if (!name.empty()) {
        std::string lower_name = ToLowerTrim(name);
        auto it = competition_player_details_by_name_.find(lower_name);
        if (it != competition_player_details_by_name_.end()) return &it->second;
    }

    return nullptr;
}

std::string LiveStateStore::ExtractMemberId(const std::string& raw_id) {
    if (raw_id.empty()) return "";
    size_t start = 0;
    while (start < raw_id.size() && raw_id[start] == ' ') {
        start++;
    }
    if (start >= raw_id.size() || raw_id[start] == '#') {
        return "";
    }
    if (raw_id[start] == '@') {
        start++;
    }
    const std::string trimmed = raw_id.substr(start);
    std::istringstream iss(trimmed);
    std::string seg;
    int parts[3]{};
    int count = 0;
    while (std::getline(iss, seg, '-')) {
        if (count >= 3 || seg.empty()) {
            return "";
        }
        try {
            size_t idx = 0;
            int val = std::stoi(seg, &idx);
            if (idx != seg.size()) {
                return "";
            }
            parts[count++] = val;
        } catch (...) {
            return "";
        }
    }
    if (count != 3) {
        return "";
    }
    return std::to_string(parts[0]) + "-" +
        std::to_string(parts[1]) + "-" +
        std::to_string(parts[2]);
}

void LiveStateStore::UpdatePlayerDescription(
    int player_id,
    const std::string& name,
    const std::string& entity_id,
    int team_id,
    const std::string& role) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto& player = state_.players[player_id];
    player.id = player_id;
    player.name = name;
    player.entity_id = entity_id;
    player.member_id = ExtractMemberId(entity_id);
    if (!entity_id.empty() && entity_id[0] == '#' &&
        ExtractMemberId(entity_id.substr(1)).empty()) {
        player.ipl_id = entity_id;
    }
    player.team_id = team_id;
    player.role = role;

    // Check if competition details provide picture or team metadata
    const auto* match = FindPlayerDetailsLocked(entity_id, name);
    if (match) {
        if (player.member_id.empty() && !match->entity_id.empty()) {
            player.member_id = ExtractMemberId(match->entity_id);
        }
        if (player.ipl_id.empty() && !match->entity_id.empty() &&
            match->entity_id[0] == '#') {
            player.ipl_id = match->entity_id;
        }
        player.picture_url = match->picture_url.empty()
            ? default_profile_picture_url_
            : match->picture_url;
        if (!match->team_name.empty()) {
            player.team_name = match->team_name;
        }
        if (!match->team_logo_url.empty()) {
            player.team_logo_url = match->team_logo_url;
        }
    } else if (player.picture_url.empty()) {
        player.picture_url = default_profile_picture_url_;
    }

    if (!player.member_id.empty()) {
        auto cache_it = member_details_cache_.find(player.member_id);
        if (cache_it != member_details_cache_.end()) {
            player.member_details = cache_it->second;
        }
    }

    if (!player.sm5_role_stats.has_value()) {
        const std::string keys[] = {
            ToLowerTrim(player.ipl_id),
            ToLowerTrim(player.member_id),
            ToLowerTrim(player.entity_id)
        };
        for (const auto& k : keys) {
            if (k.empty()) continue;
            auto rit = sm5_role_stats_cache_.find(k);
            if (rit != sm5_role_stats_cache_.end()) {
                player.sm5_role_stats = rit->second;
                break;
            }
        }
    }
    AttachCachedCompetitionRoleStatsLocked(player);

    if (team_id > 0 && state_.teams[team_id].dummy_player_id == player_id) {
        player.is_dummy = true;
    }

    // Maintain player list in team if not dummy
    if (!player.is_dummy && team_id > 0) {
        auto& p_ids = state_.teams[team_id].player_ids;
        bool exists = false;
        for (int id : p_ids) {
            if (id == player_id) {
                exists = true;
                break;
            }
        }
        if (!exists) {
            p_ids.push_back(player_id);
        }
    }
    BumpVersionLocked();
}

void LiveStateStore::UpdatePlayerScore(int player_id, int score) {
    std::lock_guard<std::mutex> lock(mutex_);
    state_.players[player_id].score = score;
    BumpVersionLocked();
}

void LiveStateStore::UpdatePlayerLives(int player_id, int lives) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto& p = state_.players[player_id];
    const int prev_lives = p.lives;
    p.lives = lives;
    if (prev_lives > 0 && lives != prev_lives) {
        const int64_t eff_time_ms = state_.latest_event_time_ms;
        const bool is_down = (p.state != 0);
        if (lives < prev_lives) {
            RecordHitBorderFlashLocked(
                p, eff_time_ms, HitBorderCategory::Other, is_down);
        } else {
            RecordHitBorderFlashLocked(
                p, eff_time_ms, HitBorderCategory::Resupplied, is_down);
        }
    }
    BumpVersionLocked();
}

void LiveStateStore::UpdatePlayerShots(
    int player_id,
    int shots,
    int shots_fired,
    int shots_hit,
    const std::string& accuracy) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto& p = state_.players[player_id];
    p.shots = shots;
    if (shots_fired > 0 || shots_hit > 0 || !accuracy.empty()) {
        p.shots_fired = shots_fired;
        p.shots_hit = shots_hit;
        p.accuracy = accuracy;
    }
    BumpVersionLocked();
}

void LiveStateStore::UpdatePlayerMissiles(
    int player_id,
    int missiles,
    int missiles_fired,
    int missiles_landed) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto& p = state_.players[player_id];
    p.missiles = missiles;
    if (missiles_fired > 0 || missiles_landed > 0) {
        p.missiles_fired = missiles_fired;
        p.missiles_landed = missiles_landed;
    }
    BumpVersionLocked();
}

void LiveStateStore::UpdatePlayerNukesActivated(int player_id, int count) {
    std::lock_guard<std::mutex> lock(mutex_);
    state_.players[player_id].nukes_activated = count;
    BumpVersionLocked();
}

void LiveStateStore::UpdatePlayerNukesDetonated(int player_id, int count) {
    std::lock_guard<std::mutex> lock(mutex_);
    state_.players[player_id].nukes_detonated = count;
    BumpVersionLocked();
}

void LiveStateStore::UpdatePlayerMedicHits(
    int player_id,
    const std::string& medic_hits) {
    std::lock_guard<std::mutex> lock(mutex_);
    state_.players[player_id].medic_hits = medic_hits;
    BumpVersionLocked();
}

void LiveStateStore::UpdatePlayerSpecialPoints(int player_id, int sp) {
    std::lock_guard<std::mutex> lock(mutex_);
    state_.players[player_id].special_points = sp;
    BumpVersionLocked();
}

void LiveStateStore::UpdatePlayerHitpoints(int player_id, int hp) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto& p = state_.players[player_id];
    const int prev_hp = p.hitpoints;
    const bool can_have_hp = (p.state == 0 || p.state == 2);
    const int new_hp = can_have_hp ? hp : 0;
    p.hitpoints = new_hp;
    if (can_have_hp && prev_hp > 0 && new_hp < prev_hp) {
        RecordHitBorderFlashLocked(
            p,
            state_.latest_event_time_ms,
            HitBorderCategory::ZappedHp,
            false);
    }
    BumpVersionLocked();
}

void LiveStateStore::UpdatePlayerState(
    int player_id,
    int pstate,
    bool down_by_resupply,
    int64_t event_time_ms) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto& p = state_.players[player_id];
    const int prev_state = p.state;
    const bool prev_down_by_resupply = p.down_by_resupply;
    p.state = pstate;
    if (pstate == 3 || pstate == 4) {
        p.hitpoints = 0;
    } else if (pstate == 2) {
        if (prev_state != 2 && p.hitpoints <= 0) {
            p.hitpoints = GetMaxHitpointsForRole(p.role);
        }
    } else if (p.hitpoints <= 0) {
        p.hitpoints = GetMaxHitpointsForRole(p.role);
    }
    p.down_by_resupply =
        (pstate == 2 || pstate == 3) ? down_by_resupply : false;

    const int64_t eff_time_ms =
        (event_time_ms >= 0) ? event_time_ms : state_.latest_event_time_ms;
    if (pstate == 3) {
        if (prev_state != 3 || (prev_down_by_resupply && !p.down_by_resupply) ||
            p.downtime_start_ms < 0) {
            p.downtime_start_ms = eff_time_ms;
            RecordHitBorderFlashLocked(
                p,
                eff_time_ms,
                p.down_by_resupply ? HitBorderCategory::Resupplied
                                   : HitBorderCategory::Other,
                true);
        } else if (p.down_by_resupply && !prev_down_by_resupply) {
            RecordHitBorderFlashLocked(
                p, eff_time_ms, HitBorderCategory::Resupplied, true);
        }
    } else if (pstate == 2) {
        if (prev_state == 0 || prev_state == 4 ||
            (prev_down_by_resupply && !p.down_by_resupply) ||
            p.downtime_start_ms < 0 ||
            (!p.down_by_resupply && prev_state == 2 && event_time_ms >= 0)) {
            p.downtime_start_ms = eff_time_ms;
            RecordHitBorderFlashLocked(
                p,
                eff_time_ms,
                p.down_by_resupply ? HitBorderCategory::Resupplied
                                   : HitBorderCategory::Other,
                true);
        } else if (p.down_by_resupply && !prev_down_by_resupply) {
            RecordHitBorderFlashLocked(
                p, eff_time_ms, HitBorderCategory::Resupplied, true);
        }
    } else {
        p.downtime_start_ms = -1;
        if (pstate == 4 && prev_state != 4) {
            RecordHitBorderFlashLocked(
                p, eff_time_ms, HitBorderCategory::Other, true);
        }
    }
    BumpVersionLocked();
}

void LiveStateStore::RecordHitBorderFlashLocked(
    PlayerSnapshot& player,
    int64_t start_ms,
    HitBorderCategory category,
    bool is_down) {
    if (start_ms < 0) {
        return;
    }
    auto& flashes = player.hit_border_flashes;
    constexpr int64_t kPruneAgeMs = 60000;
    flashes.erase(
        std::remove_if(
            flashes.begin(),
            flashes.end(),
            [start_ms](const HitBorderFlash& f) {
                return (start_ms - f.start_ms) > kPruneAgeMs;
            }),
        flashes.end());
    for (auto& existing : flashes) {
        if (existing.start_ms == start_ms && existing.category == category) {
            existing.is_down = existing.is_down || is_down;
            return;
        }
    }
    flashes.push_back(HitBorderFlash{start_ms, category, is_down});
}

void LiveStateStore::UpdatePlayerRapidFire(int player_id, bool has_rapid_fire) {
    std::lock_guard<std::mutex> lock(mutex_);
    state_.players[player_id].has_rapid_fire = has_rapid_fire;
    BumpVersionLocked();
}

void LiveStateStore::UpdatePlayerGoals(int player_id, int goals) {
    std::lock_guard<std::mutex> lock(mutex_);
    state_.players[player_id].goals = goals;
    BumpVersionLocked();
}

void LiveStateStore::UpdatePlayerAssists(int player_id, int assists) {
    std::lock_guard<std::mutex> lock(mutex_);
    state_.players[player_id].assists = assists;
    BumpVersionLocked();
}

void LiveStateStore::UpdatePlayerBlocks(int player_id, int blocks) {
    std::lock_guard<std::mutex> lock(mutex_);
    state_.players[player_id].blocks = blocks;
    BumpVersionLocked();
}

void LiveStateStore::UpdatePlayerSteals(int player_id, int steals) {
    std::lock_guard<std::mutex> lock(mutex_);
    state_.players[player_id].steals = steals;
    BumpVersionLocked();
}

void LiveStateStore::UpdatePlayerRankings(int team_id, const std::vector<int>& player_ids) {
    std::lock_guard<std::mutex> lock(mutex_);
    state_.player_rankings_by_team[team_id] = player_ids;
    BumpVersionLocked();
}

void LiveStateStore::UpdateTargetDescription(int target_id, const std::string& entity_id, const std::string& name, const std::string& rgb) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto& target = state_.targets[target_id];
    target.id = target_id;
    target.entity_id = entity_id;
    target.name = name;
    target.rgb = rgb;
    BumpVersionLocked();
}

void LiveStateStore::AddEventScrollerItem(int64_t timestamp_ms, const std::string& formatted_message) {
    std::lock_guard<std::mutex> lock(mutex_);
    state_.event_scroller.push_back({timestamp_ms, formatted_message});
    // Cap buffer to recent 200 items
    if (state_.event_scroller.size() > 200) {
        state_.event_scroller.erase(state_.event_scroller.begin(), state_.event_scroller.begin() + 50);
    }
    BumpVersionLocked();
}

void LiveStateStore::AddTrackedEventItemLocked(
    std::vector<ImportantEventItem>& target,
    int id,
    int64_t timestamp_ms,
    const std::string& formatted_message
) {
    for (auto& item : target) {
        if (item.id == id) {
            item.timestamp_ms = timestamp_ms;
            item.formatted_message = formatted_message;
            return;
        }
    }
    target.push_back({id, timestamp_ms, formatted_message});
    if (target.size() > 50) {
        target.erase(target.begin(), target.begin() + 10);
    }
}

void LiveStateStore::AddImportantEventItem(
    int id,
    int64_t timestamp_ms,
    const std::string& formatted_message
) {
    std::lock_guard<std::mutex> lock(mutex_);
    AddTrackedEventItemLocked(
        state_.important_events, id, timestamp_ms, formatted_message);
    BumpVersionLocked();
}

void LiveStateStore::AddPlayerEventItem(
    int player_id,
    int id,
    int64_t timestamp_ms,
    const std::string& formatted_message
) {
    std::lock_guard<std::mutex> lock(mutex_);
    AddTrackedEventItemLocked(
        state_.players[player_id].player_events,
        id,
        timestamp_ms,
        formatted_message);
    BumpVersionLocked();
}

void LiveStateStore::SetLatestEventTimeMs(int64_t time_ms) {
    std::lock_guard<std::mutex> lock(mutex_);
    state_.latest_event_time_ms = time_ms;
    if (time_ms > 0 && !state_.in_session) {
        if (state_.game_session_id == 0) {
            state_.game_session_id = ++session_counter_;
        }
        state_.in_session = true;
        state_.game_start_time_local_ms = GetCurrentSteadyMillis() - time_ms;
    }
    BumpVersionLocked();
}

void LiveStateStore::SetDefaultProfilePictureUrl(const std::string& url) {
    std::lock_guard<std::mutex> lock(mutex_);
    std::string old_default = default_profile_picture_url_;
    default_profile_picture_url_ = url;
    for (auto& [pid, player] : state_.players) {
        if (player.picture_url.empty() || player.picture_url == old_default) {
            player.picture_url = default_profile_picture_url_;
        }
    }
    BumpVersionLocked();
}

std::string LiveStateStore::GetDefaultProfilePictureUrl() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return default_profile_picture_url_;
}

void LiveStateStore::UpdateCompetitionPlayerDetails(
    const std::vector<PlayerDetailsUpdate>& details) {
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto& d : details) {
        if (!d.entity_id.empty()) {
            competition_player_details_[d.entity_id] = d;
            std::string norm = NormalizeEntityId(d.entity_id);
            if (!norm.empty()) {
                competition_player_details_[norm] = d;
                auto dash = norm.rfind('-');
                if (dash != std::string::npos && dash + 1 < norm.size()) {
                    competition_player_details_[norm.substr(dash + 1)] = d;
                }
            }
        }
        if (!d.name.empty()) {
            std::string lower_name = ToLowerTrim(d.name);
            if (!lower_name.empty()) {
                competition_player_details_by_name_[lower_name] = d;
            }
        }
    }

    // Apply updates to existing active players
    for (auto& [pid, player] : state_.players) {
        if (player.is_dummy) continue;
        const auto* match =
            FindPlayerDetailsLocked(player.entity_id, player.name);
        if (match) {
            if (player.member_id.empty() && !match->entity_id.empty()) {
                player.member_id = ExtractMemberId(match->entity_id);
            }
            if (player.ipl_id.empty() && !match->entity_id.empty() &&
                match->entity_id[0] == '#') {
                player.ipl_id = match->entity_id;
            }
            player.picture_url = match->picture_url.empty()
                ? default_profile_picture_url_
                : match->picture_url;
            if (!match->team_name.empty()) {
                player.team_name = match->team_name;
            }
            if (!match->team_logo_url.empty()) {
                player.team_logo_url = match->team_logo_url;
            }
        } else if (player.picture_url.empty()) {
            player.picture_url = default_profile_picture_url_;
        }
        if (!player.member_id.empty() && !player.member_details.has_value()) {
            auto cache_it = member_details_cache_.find(player.member_id);
            if (cache_it != member_details_cache_.end()) {
                player.member_details = cache_it->second;
            }
        }
        if (!player.sm5_role_stats.has_value()) {
            const std::string keys[] = {
                ToLowerTrim(player.ipl_id),
                ToLowerTrim(player.member_id),
                ToLowerTrim(player.entity_id)
            };
            for (const auto& k : keys) {
                if (k.empty()) continue;
                auto rit = sm5_role_stats_cache_.find(k);
                if (rit != sm5_role_stats_cache_.end()) {
                    player.sm5_role_stats = rit->second;
                    break;
                }
            }
        }
        AttachCachedCompetitionRoleStatsLocked(player);
    }
    BumpVersionLocked();
}

void LiveStateStore::UpdatePlayerMemberDetails(
    const std::string& member_id,
    const MemberDetails& details) {
    if (member_id.empty()) return;
    std::lock_guard<std::mutex> lock(mutex_);
    member_details_cache_[member_id] = details;
    for (auto& [pid, player] : state_.players) {
        if (!player.is_dummy && player.member_id == member_id) {
            player.member_details = details;
        }
    }
    BumpVersionLocked();
}

void LiveStateStore::UpdatePlayerSm5RoleStatsBatch(
    const std::vector<PlayerSm5RoleStats>& stats_list) {
    if (stats_list.empty()) return;
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto& stats : stats_list) {
        const std::string ipl_key = ToLowerTrim(stats.ipl_id);
        const std::string ipl_norm = ToLowerTrim(
            NormalizeEntityId(stats.ipl_id));
        const std::string mem_key = ToLowerTrim(stats.member_id);
        if (!ipl_key.empty()) sm5_role_stats_cache_[ipl_key] = stats;
        if (!ipl_norm.empty()) sm5_role_stats_cache_[ipl_norm] = stats;
        if (!mem_key.empty()) sm5_role_stats_cache_[mem_key] = stats;

        for (auto& [pid, player] : state_.players) {
            if (player.is_dummy) continue;
            const std::string p_ipl = ToLowerTrim(player.ipl_id);
            const std::string p_mem = ToLowerTrim(player.member_id);
            const std::string p_ent = ToLowerTrim(player.entity_id);
            const std::string p_ent_norm = ToLowerTrim(
                NormalizeEntityId(player.entity_id));

            const bool match_ipl = !ipl_key.empty() && (
                p_ipl == ipl_key || p_ent == ipl_key ||
                (!ipl_norm.empty() && p_ent_norm == ipl_norm));
            const bool match_mem = !mem_key.empty() && p_mem == mem_key;
            if (match_ipl || match_mem) {
                player.sm5_role_stats = stats;
                if (player.ipl_id.empty() && !stats.ipl_id.empty()) {
                    player.ipl_id = stats.ipl_id;
                }
                if (player.member_id.empty() && !stats.member_id.empty()) {
                    player.member_id = stats.member_id;
                }
            }
        }
    }
    BumpVersionLocked();
}

void LiveStateStore::AttachCachedCompetitionRoleStatsLocked(
    PlayerSnapshot& player) const {
    if (player.is_dummy) {
        player.competition_role_stats.reset();
        return;
    }
    const std::string comp_key = ToLowerTrim(competition_slug_);
    const std::string role_key = ToLowerTrim(player.role);
    if (role_key.empty()) {
        player.competition_role_stats.reset();
        return;
    }
    if (player.competition_role_stats.has_value()) {
        if (ToLowerTrim(player.competition_role_stats->competition_slug) ==
                comp_key &&
            ToLowerTrim(player.competition_role_stats->role) == role_key) {
            return;
        }
        player.competition_role_stats.reset();
    }

    const std::string id_keys[] = {
        ToLowerTrim(player.ipl_id),
        ToLowerTrim(NormalizeEntityId(player.ipl_id)),
        ToLowerTrim(player.member_id),
        ToLowerTrim(player.entity_id),
        ToLowerTrim(NormalizeEntityId(player.entity_id))
    };
    const std::string prefix = comp_key + "|" + role_key + "|";
    for (const auto& k : id_keys) {
        if (k.empty()) continue;
        auto it = competition_role_stats_cache_.find(prefix + k);
        if (it != competition_role_stats_cache_.end()) {
            player.competition_role_stats = it->second;
            return;
        }
    }
}

void LiveStateStore::RefreshAllPlayersCompetitionRoleStatsLocked() {
    for (auto& [pid, player] : state_.players) {
        AttachCachedCompetitionRoleStatsLocked(player);
    }
}

void LiveStateStore::UpdatePlayerCompetitionRoleStatsBatch(
    const std::vector<PlayerCompetitionRoleStats>& stats_list) {
    if (stats_list.empty()) return;
    std::lock_guard<std::mutex> lock(mutex_);
    const std::string active_comp = ToLowerTrim(competition_slug_);
    for (const auto& stats : stats_list) {
        const std::string comp_key = ToLowerTrim(stats.competition_slug);
        const std::string role_key = ToLowerTrim(stats.role);
        if (role_key.empty()) continue;

        const std::string prefix = comp_key + "|" + role_key + "|";
        const std::string ipl_key = ToLowerTrim(stats.ipl_id);
        const std::string ipl_norm = ToLowerTrim(
            NormalizeEntityId(stats.ipl_id));
        const std::string mem_key = ToLowerTrim(stats.member_id);
        const std::string req_key = ToLowerTrim(stats.requested_id);
        const std::string req_norm = ToLowerTrim(
            NormalizeEntityId(stats.requested_id));

        if (!ipl_key.empty()) {
            competition_role_stats_cache_[prefix + ipl_key] = stats;
        }
        if (!ipl_norm.empty()) {
            competition_role_stats_cache_[prefix + ipl_norm] = stats;
        }
        if (!mem_key.empty()) {
            competition_role_stats_cache_[prefix + mem_key] = stats;
        }
        if (!req_key.empty()) {
            competition_role_stats_cache_[prefix + req_key] = stats;
        }
        if (!req_norm.empty()) {
            competition_role_stats_cache_[prefix + req_norm] = stats;
        }

        if (comp_key != active_comp) {
            continue;
        }

        for (auto& [pid, player] : state_.players) {
            if (player.is_dummy) continue;
            if (ToLowerTrim(player.role) != role_key) continue;

            const std::string p_ipl = ToLowerTrim(player.ipl_id);
            const std::string p_mem = ToLowerTrim(player.member_id);
            const std::string p_ent = ToLowerTrim(player.entity_id);
            const std::string p_ent_norm = ToLowerTrim(
                NormalizeEntityId(player.entity_id));

            const bool match_ipl = !ipl_key.empty() && (
                p_ipl == ipl_key || p_ent == ipl_key ||
                (!ipl_norm.empty() && p_ent_norm == ipl_norm));
            const bool match_mem = !mem_key.empty() && p_mem == mem_key;
            const bool match_req = !req_key.empty() && (
                p_ipl == req_key || p_mem == req_key || p_ent == req_key ||
                (!req_norm.empty() && p_ent_norm == req_norm));

            if (match_ipl || match_mem || match_req) {
                player.competition_role_stats = stats;
                if (player.ipl_id.empty() && !stats.ipl_id.empty()) {
                    player.ipl_id = stats.ipl_id;
                }
                if (player.member_id.empty() && !stats.member_id.empty()) {
                    player.member_id = stats.member_id;
                }
            }
        }
    }
    BumpVersionLocked();
}

void LiveStateStore::UpdatePlayerPicture(
    int player_id, const std::string& picture_url) {
    std::lock_guard<std::mutex> lock(mutex_);
    state_.players[player_id].picture_url = picture_url.empty()
        ? default_profile_picture_url_
        : picture_url;
    BumpVersionLocked();
}

void LiveStateStore::SetCompetition(
    const std::string& name,
    const std::vector<ScheduledGame>& schedule,
    const std::string& slug) {
    std::lock_guard<std::mutex> lock(mutex_);
    competition_slug_ = slug;
    competition_name_ = name;
    competition_schedule_ = schedule;
    competition_teams_.clear();
    current_match_override_.reset();
    next_match_override_.reset();
    RefreshAllPlayersCompetitionRoleStatsLocked();
    RecomputeCompetitionValuesLocked();
    BumpVersionLocked();
}

void LiveStateStore::SetCompetitionSlug(const std::string& slug) {
    std::lock_guard<std::mutex> lock(mutex_);
    competition_slug_ = slug;
    RefreshAllPlayersCompetitionRoleStatsLocked();
    RecomputeCompetitionValuesLocked();
    BumpVersionLocked();
}

void LiveStateStore::SetCompetitionName(const std::string& name) {
    std::lock_guard<std::mutex> lock(mutex_);
    competition_name_ = name;
    RecomputeCompetitionValuesLocked();
    BumpVersionLocked();
}

void LiveStateStore::SetCompetitionSchedule(
    const std::vector<ScheduledGame>& schedule) {
    std::lock_guard<std::mutex> lock(mutex_);
    competition_schedule_ = schedule;
    RecomputeCompetitionValuesLocked();
    BumpVersionLocked();
}

void LiveStateStore::SetCompetitionTeams(
    const std::vector<CompetitionTeam>& teams) {
    std::lock_guard<std::mutex> lock(mutex_);
    competition_teams_ = teams;
    RecomputeCompetitionValuesLocked();
    BumpVersionLocked();
}

void LiveStateStore::ClearCompetition() {
    std::lock_guard<std::mutex> lock(mutex_);
    competition_slug_.clear();
    competition_name_.clear();
    competition_schedule_.clear();
    competition_teams_.clear();
    current_match_override_.reset();
    next_match_override_.reset();
    RefreshAllPlayersCompetitionRoleStatsLocked();
    RecomputeCompetitionValuesLocked();
    BumpVersionLocked();
}

void LiveStateStore::SetCurrentMatchOverride(std::optional<int> match_index) {
    std::lock_guard<std::mutex> lock(mutex_);
    current_match_override_ = match_index;
    RecomputeCompetitionValuesLocked();
    BumpVersionLocked();
}

void LiveStateStore::SetNextMatchOverride(std::optional<int> match_index) {
    std::lock_guard<std::mutex> lock(mutex_);
    next_match_override_ = match_index;
    RecomputeCompetitionValuesLocked();
    BumpVersionLocked();
}

std::optional<int> LiveStateStore::GetCurrentMatchOverride() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return current_match_override_;
}

std::optional<int> LiveStateStore::GetNextMatchOverride() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return next_match_override_;
}

int LiveStateStore::GetEffectiveCurrentMatchIndex() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return effective_current_match_index_;
}

int LiveStateStore::GetEffectiveNextMatchIndex() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return effective_next_match_index_;
}

std::vector<ScheduledGame> LiveStateStore::GetSortedSchedule() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return GetSortedScheduleLocked();
}

std::vector<ScheduledGame> LiveStateStore::GetSortedScheduleLocked() const {
    auto sorted_schedule = competition_schedule_;
    std::stable_sort(
        sorted_schedule.begin(),
        sorted_schedule.end(),
        [](const ScheduledGame& a, const ScheduledGame& b) {
            int64_t a_time = a.GetScheduledStartTimeMs().value_or(0);
            int64_t b_time = b.GetScheduledStartTimeMs().value_or(0);
            return a_time < b_time;
        });
    return sorted_schedule;
}

std::string LiveStateStore::ResolveTeamShortNameLocked(
    const ScheduledGame& game, size_t index) const {
    const auto& team_names = game.GetTeamNames();
    if (index >= team_names.size() || team_names[index].empty()) {
        return "";
    }
    const auto& short_names = game.GetTeamShortNames();
    if (index < short_names.size() && !short_names[index].empty()) {
        return short_names[index];
    }
    const std::string& team_name = team_names[index];
    for (const auto& team : competition_teams_) {
        if (team.GetName() == team_name && !team.GetShortName().empty()) {
            return team.GetShortName();
        }
    }
    return CompetitionTeam::DeriveShortName(team_name);
}

void LiveStateStore::RecomputeCompetitionValuesLocked() {
    state_.competition_slug = competition_slug_;
    state_.competition_name = competition_name_;
    state_.competition_schedule = competition_schedule_;

    if (competition_schedule_.empty()) {
        effective_current_match_index_ = -1;
        effective_next_match_index_ = -1;
        state_.competition_team_1_name.clear();
        state_.competition_team_2_name.clear();
        state_.competition_team_1_short_name.clear();
        state_.competition_team_2_short_name.clear();
        state_.competition_team_1_wins.clear();
        state_.competition_team_1_wins_this_round.clear();
        state_.competition_team_1_losses.clear();
        state_.competition_team_2_wins.clear();
        state_.competition_team_2_wins_this_round.clear();
        state_.competition_team_2_losses.clear();
        state_.next_scheduled_game_team_1_name.clear();
        state_.next_scheduled_game_team_2_name.clear();
        state_.current_competition_short_game_name.clear();
        state_.next_scheduled_competition_short_game_name.clear();
        state_.current_competition_long_game_name.clear();
        state_.next_scheduled_competition_long_game_name.clear();
        state_.current_competition_game_name_no_prefix.clear();
        state_.next_scheduled_competition_game_name_no_prefix.clear();
        return;
    }

    auto sorted_schedule = GetSortedScheduleLocked();
    const int total_games = static_cast<int>(sorted_schedule.size());

    int auto_current_idx = -1;
    for (int i = 0; i < total_games; ++i) {
        if (!sorted_schedule[i].IsComplete()) {
            auto_current_idx = i;
            break;
        }
    }

    if (current_match_override_.has_value()) {
        const int idx = *current_match_override_;
        effective_current_match_index_ =
            (idx >= 0 && idx < total_games) ? idx : -1;
    } else {
        effective_current_match_index_ = auto_current_idx;
    }

    if (effective_current_match_index_ >= 0) {
        const auto& current_game =
            sorted_schedule[effective_current_match_index_];
        const auto& cur_teams = current_game.GetTeamNames();
        state_.competition_team_1_name =
            cur_teams.size() > 0 ? cur_teams[0] : "";
        state_.competition_team_2_name =
            cur_teams.size() > 1 ? cur_teams[1] : "";
        state_.competition_team_1_short_name =
            ResolveTeamShortNameLocked(current_game, 0);
        state_.competition_team_2_short_name =
            ResolveTeamShortNameLocked(current_game, 1);
        state_.current_competition_short_game_name =
            current_game.GetShortGameName();
        state_.current_competition_long_game_name =
            current_game.GetLongGameName();
        state_.current_competition_game_name_no_prefix =
            current_game.GetGameNameNoPrefix();

        std::unordered_map<std::string, int> wins_by_team;
        std::unordered_map<std::string, int> round_wins_by_team;
        std::unordered_map<std::string, int> losses_by_team;
        const bool has_match_id =
            current_game.GetRoundNumber().has_value() &&
            current_game.GetMatchNumber().has_value();
        for (int i = 0; i < effective_current_match_index_; ++i) {
            const auto& prev_game = sorted_schedule[i];
            if (!prev_game.IsComplete()) continue;
            const auto& prev_teams = prev_game.GetTeamNames();
            const auto& prev_scores = prev_game.GetTeamScores();
            if (prev_teams.size() < 2 || !prev_scores.has_value() ||
                prev_scores->size() < 2) {
                continue;
            }
            const bool is_same_match =
                has_match_id &&
                prev_game.GetRoundNumber() == current_game.GetRoundNumber() &&
                prev_game.GetMatchNumber() == current_game.GetMatchNumber() &&
                prev_game.GetStageIndicator() ==
                    current_game.GetStageIndicator();
            const int score1 = (*prev_scores)[0];
            const int score2 = (*prev_scores)[1];
            if (score1 > score2) {
                if (!prev_teams[0].empty()) {
                    wins_by_team[prev_teams[0]]++;
                    if (is_same_match) round_wins_by_team[prev_teams[0]]++;
                }
                if (!prev_teams[1].empty()) losses_by_team[prev_teams[1]]++;
            } else if (score2 > score1) {
                if (!prev_teams[1].empty()) {
                    wins_by_team[prev_teams[1]]++;
                    if (is_same_match) round_wins_by_team[prev_teams[1]]++;
                }
                if (!prev_teams[0].empty()) losses_by_team[prev_teams[0]]++;
            }
        }
        state_.competition_team_1_wins =
            state_.competition_team_1_name.empty()
                ? ""
                : std::to_string(wins_by_team[state_.competition_team_1_name]);
        state_.competition_team_1_wins_this_round =
            state_.competition_team_1_name.empty()
                ? ""
                : std::to_string(
                      round_wins_by_team[state_.competition_team_1_name]);
        state_.competition_team_1_losses =
            state_.competition_team_1_name.empty()
                ? ""
                : std::to_string(
                      losses_by_team[state_.competition_team_1_name]);
        state_.competition_team_2_wins =
            state_.competition_team_2_name.empty()
                ? ""
                : std::to_string(wins_by_team[state_.competition_team_2_name]);
        state_.competition_team_2_wins_this_round =
            state_.competition_team_2_name.empty()
                ? ""
                : std::to_string(
                      round_wins_by_team[state_.competition_team_2_name]);
        state_.competition_team_2_losses =
            state_.competition_team_2_name.empty()
                ? ""
                : std::to_string(
                      losses_by_team[state_.competition_team_2_name]);
    } else {
        state_.competition_team_1_name.clear();
        state_.competition_team_2_name.clear();
        state_.competition_team_1_short_name.clear();
        state_.competition_team_2_short_name.clear();
        state_.competition_team_1_wins.clear();
        state_.competition_team_1_wins_this_round.clear();
        state_.competition_team_1_losses.clear();
        state_.competition_team_2_wins.clear();
        state_.competition_team_2_wins_this_round.clear();
        state_.competition_team_2_losses.clear();
        state_.current_competition_short_game_name.clear();
        state_.current_competition_long_game_name.clear();
        state_.current_competition_game_name_no_prefix.clear();
    }

    int auto_next_idx = -1;
    if (effective_current_match_index_ >= 0 &&
        effective_current_match_index_ + 1 < total_games) {
        auto_next_idx = effective_current_match_index_ + 1;
    }

    if (next_match_override_.has_value()) {
        const int idx = *next_match_override_;
        effective_next_match_index_ =
            (idx >= 0 && idx < total_games) ? idx : -1;
    } else {
        effective_next_match_index_ = auto_next_idx;
    }

    if (effective_next_match_index_ >= 0) {
        const auto& next_game = sorted_schedule[effective_next_match_index_];
        const auto& next_teams = next_game.GetTeamNames();
        state_.next_scheduled_game_team_1_name =
            next_teams.size() > 0 ? next_teams[0] : "";
        state_.next_scheduled_game_team_2_name =
            next_teams.size() > 1 ? next_teams[1] : "";
        state_.next_scheduled_competition_short_game_name =
            next_game.GetShortGameName();
        state_.next_scheduled_competition_long_game_name =
            next_game.GetLongGameName();
        state_.next_scheduled_competition_game_name_no_prefix =
            next_game.GetGameNameNoPrefix();
    } else {
        state_.next_scheduled_game_team_1_name.clear();
        state_.next_scheduled_game_team_2_name.clear();
        state_.next_scheduled_competition_short_game_name.clear();
        state_.next_scheduled_competition_long_game_name.clear();
        state_.next_scheduled_competition_game_name_no_prefix.clear();
    }
}

}  // namespace live_renderer

