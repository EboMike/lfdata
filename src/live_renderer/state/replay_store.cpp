/**
 * @file replay_store.cpp
 * @brief Implementation of disk-backed ReplayStore with binary serialization.
 */

#include "live_renderer/state/replay_store.hpp"

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <vector>

namespace live_renderer {

namespace {

class BinaryWriter {
public:
    void WriteBytes(const void* data, size_t size) {
        const auto* bytes = static_cast<const uint8_t*>(data);
        buffer_.insert(buffer_.end(), bytes, bytes + size);
    }

    template <typename T>
    void WritePod(const T& value) {
        WriteBytes(&value, sizeof(T));
    }

    void WriteBool(bool value) {
        const uint8_t b = value ? 1 : 0;
        WritePod(b);
    }

    void WriteString(const std::string& str) {
        const uint32_t len = static_cast<uint32_t>(str.size());
        WritePod(len);
        if (len > 0) {
            WriteBytes(str.data(), len);
        }
    }

    template <typename T, typename Fn>
    void WriteOptional(const std::optional<T>& opt, Fn&& write_fn) {
        WriteBool(opt.has_value());
        if (opt.has_value()) {
            write_fn(*opt);
        }
    }

    template <typename T, typename Fn>
    void WriteVector(const std::vector<T>& vec, Fn&& write_fn) {
        const uint32_t count = static_cast<uint32_t>(vec.size());
        WritePod(count);
        for (const auto& item : vec) {
            write_fn(item);
        }
    }

    const std::vector<uint8_t>& Data() const { return buffer_; }

private:
    std::vector<uint8_t> buffer_;
};

class BinaryReader {
public:
    BinaryReader(const uint8_t* data, size_t size)
        : data_(data), size_(size), offset_(0) {}

    bool ReadBytes(void* out, size_t size) {
        if (offset_ + size > size_) {
            return false;
        }
        if (size > 0) {
            std::memcpy(out, data_ + offset_, size);
            offset_ += size;
        }
        return true;
    }

    template <typename T>
    bool ReadPod(T& out) {
        return ReadBytes(&out, sizeof(T));
    }

    bool ReadBool(bool& out) {
        uint8_t b = 0;
        if (!ReadPod(b)) {
            return false;
        }
        out = (b != 0);
        return true;
    }

    bool ReadString(std::string& out) {
        uint32_t len = 0;
        if (!ReadPod(len)) {
            return false;
        }
        if (offset_ + len > size_) {
            return false;
        }
        out.assign(reinterpret_cast<const char*>(data_ + offset_), len);
        offset_ += len;
        return true;
    }

    template <typename T, typename Fn>
    bool ReadOptional(std::optional<T>& out, Fn&& read_fn) {
        bool has_val = false;
        if (!ReadBool(has_val)) {
            return false;
        }
        if (!has_val) {
            out = std::nullopt;
            return true;
        }
        T value{};
        if (!read_fn(value)) {
            return false;
        }
        out = std::move(value);
        return true;
    }

    template <typename T, typename Fn>
    bool ReadVector(std::vector<T>& out, Fn&& read_fn) {
        uint32_t count = 0;
        if (!ReadPod(count)) {
            return false;
        }
        out.clear();
        out.reserve(count);
        for (uint32_t i = 0; i < count; ++i) {
            T item{};
            if (!read_fn(item)) {
                return false;
            }
            out.push_back(std::move(item));
        }
        return true;
    }

private:
    const uint8_t* data_;
    size_t size_;
    size_t offset_;
};

void WriteMemberDetails(BinaryWriter& w, const MemberDetails& md) {
    w.WritePod(md.request_id);
    w.WriteVector(md.centres, [&](const MemberCentreDetails& c) {
        w.WriteString(c.name);
        w.WriteString(c.codename);
        w.WriteString(c.avatar);
        w.WriteString(c.joined);
        w.WritePod(c.missions);
        w.WritePod(c.skill_level_num);
        w.WriteString(c.skill_level_name);
        w.WriteVector(c.summary, [&](const GameTypeSummary& s) {
            w.WriteString(s.game_type);
            w.WritePod(s.missions);
            w.WriteString(s.last_played);
            w.WritePod(s.best_score);
            w.WritePod(s.avg_score);
        });
    });
}

bool ReadMemberDetails(BinaryReader& r, MemberDetails& md) {
    if (!r.ReadPod(md.request_id)) return false;
    return r.ReadVector(md.centres, [&](MemberCentreDetails& c) {
        if (!r.ReadString(c.name) ||
            !r.ReadString(c.codename) ||
            !r.ReadString(c.avatar) ||
            !r.ReadString(c.joined) ||
            !r.ReadPod(c.missions) ||
            !r.ReadPod(c.skill_level_num) ||
            !r.ReadString(c.skill_level_name)) {
            return false;
        }
        return r.ReadVector(c.summary, [&](GameTypeSummary& s) {
            return r.ReadString(s.game_type) &&
                   r.ReadPod(s.missions) &&
                   r.ReadString(s.last_played) &&
                   r.ReadPod(s.best_score) &&
                   r.ReadPod(s.avg_score);
        });
    });
}

void WriteSm5RoleStats(BinaryWriter& w, const PlayerSm5RoleStats& stats) {
    w.WriteString(stats.ipl_id);
    w.WriteString(stats.member_id);
    w.WriteString(stats.callsign);
    w.WriteVector(stats.roles, [&](const PlayerSm5RoleCount& rc) {
        w.WriteString(rc.role);
        w.WritePod(rc.games);
    });
}

bool ReadSm5RoleStats(BinaryReader& r, PlayerSm5RoleStats& stats) {
    if (!r.ReadString(stats.ipl_id) ||
        !r.ReadString(stats.member_id) ||
        !r.ReadString(stats.callsign)) {
        return false;
    }
    return r.ReadVector(stats.roles, [&](PlayerSm5RoleCount& rc) {
        return r.ReadString(rc.role) && r.ReadPod(rc.games);
    });
}

void WriteCompRoleStats(
    BinaryWriter& w,
    const PlayerCompetitionRoleStats& stats) {
    w.WriteString(stats.competition_slug);
    w.WriteString(stats.role);
    w.WriteString(stats.requested_id);
    w.WriteString(stats.ipl_id);
    w.WriteString(stats.member_id);
    w.WriteString(stats.callsign);
    w.WritePod(stats.games);
    w.WriteOptional(stats.avg_hit_diff, [&](double v) { w.WritePod(v); });
    w.WriteOptional(stats.highest_score, [&](int v) { w.WritePod(v); });
}

bool ReadCompRoleStats(
    BinaryReader& r,
    PlayerCompetitionRoleStats& stats) {
    return r.ReadString(stats.competition_slug) &&
           r.ReadString(stats.role) &&
           r.ReadString(stats.requested_id) &&
           r.ReadString(stats.ipl_id) &&
           r.ReadString(stats.member_id) &&
           r.ReadString(stats.callsign) &&
           r.ReadPod(stats.games) &&
           r.ReadOptional(stats.avg_hit_diff, [&](double& v) {
               return r.ReadPod(v);
           }) &&
           r.ReadOptional(stats.highest_score, [&](int& v) {
               return r.ReadPod(v);
           });
}

void WriteScheduledGame(BinaryWriter& w, const ScheduledGame& g) {
    w.WriteString(g.GetGameName());
    w.WriteVector(g.GetTeamNames(), [&](const std::string& s) {
        w.WriteString(s);
    });
    w.WriteVector(g.GetTeamShortNames(), [&](const std::string& s) {
        w.WriteString(s);
    });
    w.WriteVector(g.GetTeamLogos(), [&](const std::string& s) {
        w.WriteString(s);
    });
    w.WriteOptional(g.GetScheduledStartTimeMs(), [&](int64_t v) {
        w.WritePod(v);
    });
    w.WriteOptional(g.GetScheduledEndTimeMs(), [&](int64_t v) {
        w.WritePod(v);
    });
    w.WriteOptional(g.GetActualStartTimeMs(), [&](int64_t v) {
        w.WritePod(v);
    });
    w.WriteOptional(g.GetRoundNumber(), [&](int v) { w.WritePod(v); });
    w.WriteOptional(g.GetMatchNumber(), [&](int v) { w.WritePod(v); });
    w.WriteOptional(g.GetGameNumber(), [&](int v) { w.WritePod(v); });
    w.WriteString(g.GetStageIndicator());
    w.WriteOptional(g.GetTeamScores(), [&](const std::vector<int>& scores) {
        w.WriteVector(scores, [&](int v) { w.WritePod(v); });
    });
}

bool ReadScheduledGame(BinaryReader& r, ScheduledGame& g) {
    std::string game_name;
    std::vector<std::string> team_names;
    std::vector<std::string> team_short_names;
    std::vector<std::string> team_logos;
    std::optional<int64_t> sched_start;
    std::optional<int64_t> sched_end;
    std::optional<int64_t> actual_start;
    std::optional<int> round_num;
    std::optional<int> match_num;
    std::optional<int> game_num;
    std::string stage_ind;
    std::optional<std::vector<int>> team_scores;

    if (!r.ReadString(game_name) ||
        !r.ReadVector(team_names, [&](std::string& s) {
            return r.ReadString(s);
        }) ||
        !r.ReadVector(team_short_names, [&](std::string& s) {
            return r.ReadString(s);
        }) ||
        !r.ReadVector(team_logos, [&](std::string& s) {
            return r.ReadString(s);
        }) ||
        !r.ReadOptional(sched_start, [&](int64_t& v) {
            return r.ReadPod(v);
        }) ||
        !r.ReadOptional(sched_end, [&](int64_t& v) {
            return r.ReadPod(v);
        }) ||
        !r.ReadOptional(actual_start, [&](int64_t& v) {
            return r.ReadPod(v);
        }) ||
        !r.ReadOptional(round_num, [&](int& v) { return r.ReadPod(v); }) ||
        !r.ReadOptional(match_num, [&](int& v) { return r.ReadPod(v); }) ||
        !r.ReadOptional(game_num, [&](int& v) { return r.ReadPod(v); }) ||
        !r.ReadString(stage_ind) ||
        !r.ReadOptional(team_scores, [&](std::vector<int>& scores) {
            return r.ReadVector(scores, [&](int& v) { return r.ReadPod(v); });
        })) {
        return false;
    }

    g.SetGameName(game_name);
    g.SetTeamNames(team_names);
    g.SetTeamShortNames(team_short_names);
    g.SetTeamLogos(team_logos);
    g.SetScheduledStartTimeMs(sched_start);
    g.SetScheduledEndTimeMs(sched_end);
    g.SetActualStartTimeMs(actual_start);
    g.SetRoundNumber(round_num);
    g.SetMatchNumber(match_num);
    g.SetGameNumber(game_num);
    g.SetStageIndicator(stage_ind);
    g.SetTeamScores(team_scores);
    return true;
}

void WriteImportantEvent(BinaryWriter& w, const ImportantEventItem& item) {
    w.WritePod(item.id);
    w.WritePod(item.timestamp_ms);
    w.WriteString(item.formatted_message);
}

bool ReadImportantEvent(BinaryReader& r, ImportantEventItem& item) {
    return r.ReadPod(item.id) &&
           r.ReadPod(item.timestamp_ms) &&
           r.ReadString(item.formatted_message);
}

void WritePlayer(BinaryWriter& w, const PlayerSnapshot& p) {
    w.WritePod(p.id);
    w.WriteString(p.name);
    w.WriteString(p.entity_id);
    w.WritePod(p.team_id);
    w.WriteString(p.role);
    w.WritePod(p.score);
    w.WritePod(p.lives);
    w.WritePod(p.shots);
    w.WritePod(p.missiles);
    w.WritePod(p.special_points);
    w.WritePod(p.hitpoints);
    w.WritePod(p.state);
    w.WriteBool(p.has_rapid_fire);
    w.WritePod(p.goals);
    w.WritePod(p.assists);
    w.WritePod(p.blocks);
    w.WritePod(p.steals);
    w.WritePod(p.clears);
    w.WritePod(p.shots_fired);
    w.WritePod(p.shots_hit);
    w.WriteString(p.accuracy);
    w.WritePod(p.missiles_fired);
    w.WritePod(p.missiles_landed);
    w.WritePod(p.nukes_activated);
    w.WritePod(p.nukes_detonated);
    w.WriteString(p.medic_hits);
    w.WriteBool(p.is_dummy);
    w.WriteString(p.picture_url);
    w.WriteString(p.team_name);
    w.WriteString(p.team_logo_url);
    w.WriteBool(p.down_by_resupply);
    w.WriteString(p.member_id);
    w.WriteString(p.ipl_id);
    w.WriteOptional(p.member_details, [&](const MemberDetails& md) {
        WriteMemberDetails(w, md);
    });
    w.WriteOptional(p.sm5_role_stats, [&](const PlayerSm5RoleStats& s) {
        WriteSm5RoleStats(w, s);
    });
    w.WriteOptional(
        p.competition_role_stats,
        [&](const PlayerCompetitionRoleStats& s) {
            WriteCompRoleStats(w, s);
        });
    w.WritePod(p.downtime_start_ms);
    w.WritePod(p.downtime_duration_ms);
    w.WriteVector(p.hit_border_flashes, [&](const HitBorderFlash& f) {
        w.WritePod(f.start_ms);
        const int32_t cat = static_cast<int32_t>(f.category);
        w.WritePod(cat);
        w.WriteBool(f.is_down);
    });
    w.WriteVector(p.player_events, [&](const ImportantEventItem& e) {
        WriteImportantEvent(w, e);
    });
}

bool ReadPlayer(BinaryReader& r, PlayerSnapshot& p) {
    if (!r.ReadPod(p.id) ||
        !r.ReadString(p.name) ||
        !r.ReadString(p.entity_id) ||
        !r.ReadPod(p.team_id) ||
        !r.ReadString(p.role) ||
        !r.ReadPod(p.score) ||
        !r.ReadPod(p.lives) ||
        !r.ReadPod(p.shots) ||
        !r.ReadPod(p.missiles) ||
        !r.ReadPod(p.special_points) ||
        !r.ReadPod(p.hitpoints) ||
        !r.ReadPod(p.state) ||
        !r.ReadBool(p.has_rapid_fire) ||
        !r.ReadPod(p.goals) ||
        !r.ReadPod(p.assists) ||
        !r.ReadPod(p.blocks) ||
        !r.ReadPod(p.steals) ||
        !r.ReadPod(p.clears) ||
        !r.ReadPod(p.shots_fired) ||
        !r.ReadPod(p.shots_hit) ||
        !r.ReadString(p.accuracy) ||
        !r.ReadPod(p.missiles_fired) ||
        !r.ReadPod(p.missiles_landed) ||
        !r.ReadPod(p.nukes_activated) ||
        !r.ReadPod(p.nukes_detonated) ||
        !r.ReadString(p.medic_hits) ||
        !r.ReadBool(p.is_dummy) ||
        !r.ReadString(p.picture_url) ||
        !r.ReadString(p.team_name) ||
        !r.ReadString(p.team_logo_url) ||
        !r.ReadBool(p.down_by_resupply) ||
        !r.ReadString(p.member_id) ||
        !r.ReadString(p.ipl_id)) {
        return false;
    }
    if (!r.ReadOptional(p.member_details, [&](MemberDetails& md) {
            return ReadMemberDetails(r, md);
        }) ||
        !r.ReadOptional(p.sm5_role_stats, [&](PlayerSm5RoleStats& s) {
            return ReadSm5RoleStats(r, s);
        }) ||
        !r.ReadOptional(
            p.competition_role_stats,
            [&](PlayerCompetitionRoleStats& s) {
                return ReadCompRoleStats(r, s);
            }) ||
        !r.ReadPod(p.downtime_start_ms) ||
        !r.ReadPod(p.downtime_duration_ms)) {
        return false;
    }
    if (!r.ReadVector(p.hit_border_flashes, [&](HitBorderFlash& f) {
            int32_t cat = 0;
            if (!r.ReadPod(f.start_ms) ||
                !r.ReadPod(cat) ||
                !r.ReadBool(f.is_down)) {
                return false;
            }
            f.category = static_cast<HitBorderCategory>(cat);
            return true;
        })) {
        return false;
    }
    return r.ReadVector(p.player_events, [&](ImportantEventItem& e) {
        return ReadImportantEvent(r, e);
    });
}

std::vector<uint8_t> SerializeSnapshot(const GameStateSnapshot& s) {
    BinaryWriter w;
    w.WritePod(s.version);
    w.WritePod(s.game_session_id);
    w.WriteBool(s.in_session);
    w.WriteBool(s.game_over);
    w.WriteString(s.game_type);
    w.WritePod(s.max_game_length_seconds);
    w.WritePod(s.game_start_time_local_ms);
    w.WritePod(s.latest_event_time_ms);
    w.WritePod(s.ball_carrier_player_id);
    w.WriteString(s.center_id);
    w.WriteString(s.center_name);

    w.WriteString(s.competition_slug);
    w.WriteString(s.competition_name);
    w.WriteString(s.competition_team_1_name);
    w.WriteString(s.competition_team_2_name);
    w.WriteString(s.competition_team_1_short_name);
    w.WriteString(s.competition_team_2_short_name);
    w.WriteString(s.competition_team_1_wins);
    w.WriteString(s.competition_team_1_wins_this_round);
    w.WriteString(s.competition_team_1_losses);
    w.WriteString(s.competition_team_2_wins);
    w.WriteString(s.competition_team_2_wins_this_round);
    w.WriteString(s.competition_team_2_losses);
    w.WriteString(s.next_scheduled_game_team_1_name);
    w.WriteString(s.next_scheduled_game_team_2_name);
    w.WriteString(s.current_competition_short_game_name);
    w.WriteString(s.next_scheduled_competition_short_game_name);
    w.WriteString(s.current_competition_long_game_name);
    w.WriteString(s.next_scheduled_competition_long_game_name);
    w.WriteString(s.current_competition_game_name_no_prefix);
    w.WriteString(s.next_scheduled_competition_game_name_no_prefix);
    w.WriteVector(s.competition_schedule, [&](const ScheduledGame& g) {
        WriteScheduledGame(w, g);
    });

    const uint32_t team_count = static_cast<uint32_t>(s.teams.size());
    w.WritePod(team_count);
    for (const auto& [tid, team] : s.teams) {
        w.WritePod(tid);
        w.WritePod(team.id);
        w.WriteString(team.name);
        w.WriteString(team.rgb);
        w.WritePod(team.score);
        w.WritePod(team.dummy_player_id);
        w.WriteVector(team.player_ids, [&](int pid) { w.WritePod(pid); });
    }

    const uint32_t player_count = static_cast<uint32_t>(s.players.size());
    w.WritePod(player_count);
    for (const auto& [pid, player] : s.players) {
        w.WritePod(pid);
        WritePlayer(w, player);
    }

    const uint32_t target_count = static_cast<uint32_t>(s.targets.size());
    w.WritePod(target_count);
    for (const auto& [tid, target] : s.targets) {
        w.WritePod(tid);
        w.WritePod(target.id);
        w.WriteString(target.entity_id);
        w.WriteString(target.member_id);
        w.WriteOptional(target.member_details, [&](const MemberDetails& md) {
            WriteMemberDetails(w, md);
        });
        w.WriteString(target.name);
        w.WriteString(target.rgb);
    }

    w.WriteVector(s.team_rankings, [&](int v) { w.WritePod(v); });

    const uint32_t pr_count =
        static_cast<uint32_t>(s.player_rankings_by_team.size());
    w.WritePod(pr_count);
    for (const auto& [tid, vec] : s.player_rankings_by_team) {
        w.WritePod(tid);
        w.WriteVector(vec, [&](int v) { w.WritePod(v); });
    }

    w.WriteVector(s.event_scroller, [&](const EventItem& e) {
        w.WritePod(e.timestamp_ms);
        w.WriteString(e.formatted_message);
    });
    w.WriteVector(s.important_events, [&](const ImportantEventItem& e) {
        WriteImportantEvent(w, e);
    });
    w.WriteVector(s.momentum_history, [&](const MomentumPoint& m) {
        w.WritePod(m.time_ms);
        w.WritePod(m.score_diff);
    });
    w.WriteVector(s.focus_player_ids, [&](int v) { w.WritePod(v); });

    return w.Data();
}

bool DeserializeSnapshot(
    const uint8_t* data,
    size_t size,
    GameStateSnapshot& s) {
    BinaryReader r(data, size);
    if (!r.ReadPod(s.version) ||
        !r.ReadPod(s.game_session_id) ||
        !r.ReadBool(s.in_session) ||
        !r.ReadBool(s.game_over) ||
        !r.ReadString(s.game_type) ||
        !r.ReadPod(s.max_game_length_seconds) ||
        !r.ReadPod(s.game_start_time_local_ms) ||
        !r.ReadPod(s.latest_event_time_ms) ||
        !r.ReadPod(s.ball_carrier_player_id) ||
        !r.ReadString(s.center_id) ||
        !r.ReadString(s.center_name) ||
        !r.ReadString(s.competition_slug) ||
        !r.ReadString(s.competition_name) ||
        !r.ReadString(s.competition_team_1_name) ||
        !r.ReadString(s.competition_team_2_name) ||
        !r.ReadString(s.competition_team_1_short_name) ||
        !r.ReadString(s.competition_team_2_short_name) ||
        !r.ReadString(s.competition_team_1_wins) ||
        !r.ReadString(s.competition_team_1_wins_this_round) ||
        !r.ReadString(s.competition_team_1_losses) ||
        !r.ReadString(s.competition_team_2_wins) ||
        !r.ReadString(s.competition_team_2_wins_this_round) ||
        !r.ReadString(s.competition_team_2_losses) ||
        !r.ReadString(s.next_scheduled_game_team_1_name) ||
        !r.ReadString(s.next_scheduled_game_team_2_name) ||
        !r.ReadString(s.current_competition_short_game_name) ||
        !r.ReadString(s.next_scheduled_competition_short_game_name) ||
        !r.ReadString(s.current_competition_long_game_name) ||
        !r.ReadString(s.next_scheduled_competition_long_game_name) ||
        !r.ReadString(s.current_competition_game_name_no_prefix) ||
        !r.ReadString(s.next_scheduled_competition_game_name_no_prefix) ||
        !r.ReadVector(s.competition_schedule, [&](ScheduledGame& g) {
            return ReadScheduledGame(r, g);
        })) {
        return false;
    }

    uint32_t team_count = 0;
    if (!r.ReadPod(team_count)) return false;
    s.teams.clear();
    for (uint32_t i = 0; i < team_count; ++i) {
        int tid = 0;
        TeamSnapshot team;
        if (!r.ReadPod(tid) ||
            !r.ReadPod(team.id) ||
            !r.ReadString(team.name) ||
            !r.ReadString(team.rgb) ||
            !r.ReadPod(team.score) ||
            !r.ReadPod(team.dummy_player_id) ||
            !r.ReadVector(team.player_ids, [&](int& pid) {
                return r.ReadPod(pid);
            })) {
            return false;
        }
        s.teams[tid] = std::move(team);
    }

    uint32_t player_count = 0;
    if (!r.ReadPod(player_count)) return false;
    s.players.clear();
    for (uint32_t i = 0; i < player_count; ++i) {
        int pid = 0;
        PlayerSnapshot player;
        if (!r.ReadPod(pid) || !ReadPlayer(r, player)) {
            return false;
        }
        s.players[pid] = std::move(player);
    }

    uint32_t target_count = 0;
    if (!r.ReadPod(target_count)) return false;
    s.targets.clear();
    for (uint32_t i = 0; i < target_count; ++i) {
        int tid = 0;
        TargetSnapshot target;
        if (!r.ReadPod(tid) ||
            !r.ReadPod(target.id) ||
            !r.ReadString(target.entity_id) ||
            !r.ReadString(target.member_id) ||
            !r.ReadOptional(target.member_details, [&](MemberDetails& md) {
                return ReadMemberDetails(r, md);
            }) ||
            !r.ReadString(target.name) ||
            !r.ReadString(target.rgb)) {
            return false;
        }
        s.targets[tid] = std::move(target);
    }

    if (!r.ReadVector(s.team_rankings, [&](int& v) { return r.ReadPod(v); })) {
        return false;
    }

    uint32_t pr_count = 0;
    if (!r.ReadPod(pr_count)) return false;
    s.player_rankings_by_team.clear();
    for (uint32_t i = 0; i < pr_count; ++i) {
        int tid = 0;
        std::vector<int> vec;
        if (!r.ReadPod(tid) ||
            !r.ReadVector(vec, [&](int& v) { return r.ReadPod(v); })) {
            return false;
        }
        s.player_rankings_by_team[tid] = std::move(vec);
    }

    return r.ReadVector(s.event_scroller, [&](EventItem& e) {
               return r.ReadPod(e.timestamp_ms) &&
                      r.ReadString(e.formatted_message);
           }) &&
           r.ReadVector(s.important_events, [&](ImportantEventItem& e) {
               return ReadImportantEvent(r, e);
           }) &&
           r.ReadVector(s.momentum_history, [&](MomentumPoint& m) {
               return r.ReadPod(m.time_ms) && r.ReadPod(m.score_diff);
           }) &&
           r.ReadVector(s.focus_player_ids, [&](int& v) {
               return r.ReadPod(v);
           });
}

void ShiftSnapshotSteadyClock(GameStateSnapshot& s, int64_t delta_ms) {
    if (delta_ms == 0) {
        return;
    }
    if (s.game_start_time_local_ms > 0) {
        s.game_start_time_local_ms += delta_ms;
    }
    for (auto& [pid, player] : s.players) {
        if (player.downtime_start_ms > 0) {
            player.downtime_start_ms += delta_ms;
        }
        for (auto& flash : player.hit_border_flashes) {
            if (flash.start_ms > 0) {
                flash.start_ms += delta_ms;
            }
        }
    }
}

}  // namespace

ReplayStore::ReplayStore(std::string storage_dir)
    : storage_dir_(std::move(storage_dir)) {}

ReplayStore::~ReplayStore() {
    std::lock_guard<std::mutex> lock(mutex_);
    ClearLocked();
}

void ReplayStore::SetEnabled(bool enabled) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (enabled_ == enabled) {
        return;
    }
    enabled_ = enabled;
    if (!enabled_) {
        ClearLocked();
    } else {
        std::error_code ec;
        std::filesystem::create_directories(storage_dir_, ec);
    }
}

bool ReplayStore::IsEnabled() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return enabled_;
}

void ReplayStore::SetBufferDurationSeconds(int seconds) {
    std::lock_guard<std::mutex> lock(mutex_);
    buffer_seconds_ = std::clamp(
        seconds,
        GlobalConfig::kMinReplayBufferSeconds,
        GlobalConfig::kMaxReplayBufferSeconds);
    if (!index_.empty()) {
        PruneExpiredChunksLocked(index_.back().recorded_steady_ms);
    }
}

int ReplayStore::GetBufferDurationSeconds() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return buffer_seconds_;
}

bool ReplayStore::OpenNewChunkLocked(int64_t steady_now_ms) {
    if (active_stream_.is_open()) {
        active_stream_.close();
    }
    std::error_code ec;
    std::filesystem::create_directories(storage_dir_, ec);

    const uint64_t cid = next_chunk_id_++;
    const std::filesystem::path chunk_path =
        std::filesystem::path(storage_dir_) /
        ("replay_chunk_" + std::to_string(cid) + ".bin");

    active_stream_.open(
        chunk_path,
        std::ios::binary | std::ios::out | std::ios::trunc);
    if (!active_stream_.is_open()) {
        return false;
    }

    ChunkInfo info;
    info.chunk_id = cid;
    info.path = chunk_path.string();
    info.first_steady_ms = steady_now_ms;
    info.last_steady_ms = steady_now_ms;
    chunks_.push_back(std::move(info));
    return true;
}

void ReplayStore::PruneExpiredChunksLocked(int64_t steady_now_ms) {
    const int64_t cutoff_ms =
        steady_now_ms - static_cast<int64_t>(buffer_seconds_) * 1000;

    while (chunks_.size() > 1) {
        const auto& oldest = chunks_.front();
        const auto& second = chunks_[1];
        if (oldest.last_steady_ms >= cutoff_ms ||
            second.first_steady_ms > cutoff_ms) {
            break;
        }

        const uint64_t expired_id = oldest.chunk_id;
        size_t popped_entries = 0;
        while (!index_.empty() && index_.front().chunk_id == expired_id) {
            index_.pop_front();
            ++popped_entries;
        }
        if (replaying_) {
            if (replay_index_cursor_ >= popped_entries) {
                replay_index_cursor_ -= popped_entries;
            } else {
                replay_index_cursor_ = 0;
            }
        }

        std::error_code ec;
        std::filesystem::remove(oldest.path, ec);
        chunks_.pop_front();
    }
}

void ReplayStore::ClearLocked() {
    if (active_stream_.is_open()) {
        active_stream_.close();
    }
    std::error_code ec;
    for (const auto& chunk : chunks_) {
        std::filesystem::remove(chunk.path, ec);
    }
    chunks_.clear();
    index_.clear();
    last_recorded_version_ = 0;
    replaying_ = false;
    replay_index_cursor_ = 0;
    has_cached_replay_snapshot_ = false;
}

void ReplayStore::Clear() {
    std::lock_guard<std::mutex> lock(mutex_);
    ClearLocked();
}

bool ReplayStore::RecordIfChanged(
    const GameStateSnapshot& snapshot,
    int64_t steady_now_ms) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!enabled_) {
        return false;
    }
    if (!index_.empty() && snapshot.version == last_recorded_version_) {
        return false;
    }

    const std::vector<uint8_t> payload = SerializeSnapshot(snapshot);
    if (payload.empty()) {
        return false;
    }

    const bool need_new_chunk =
        chunks_.empty() ||
        !active_stream_.is_open() ||
        (steady_now_ms - chunks_.back().first_steady_ms >= kChunkDurationMs) ||
        (chunks_.back().byte_size + payload.size() > kMaxChunkBytes);

    if (need_new_chunk && !OpenNewChunkLocked(steady_now_ms)) {
        return false;
    }

    ChunkInfo& active = chunks_.back();
    const uint64_t offset = active.byte_size;
    active_stream_.write(
        reinterpret_cast<const char*>(payload.data()),
        static_cast<std::streamsize>(payload.size()));
    if (!active_stream_.good()) {
        return false;
    }
    active_stream_.flush();

    active.byte_size += payload.size();
    active.last_steady_ms = std::max(active.last_steady_ms, steady_now_ms);
    active.entry_count += 1;

    IndexEntry entry;
    entry.recorded_steady_ms = steady_now_ms;
    entry.game_time_ms = snapshot.latest_event_time_ms;
    entry.version = snapshot.version;
    entry.chunk_id = active.chunk_id;
    entry.file_offset = offset;
    entry.byte_size = static_cast<uint32_t>(payload.size());
    index_.push_back(entry);

    last_recorded_version_ = snapshot.version;
    PruneExpiredChunksLocked(steady_now_ms);
    return true;
}

std::string ReplayStore::FindChunkPathLocked(uint64_t chunk_id) const {
    for (const auto& chunk : chunks_) {
        if (chunk.chunk_id == chunk_id) {
            return chunk.path;
        }
    }
    return "";
}

bool ReplayStore::ReadEntryLocked(
    const IndexEntry& entry,
    GameStateSnapshot& out_snapshot) const {
    const std::string path = FindChunkPathLocked(entry.chunk_id);
    if (path.empty()) {
        return false;
    }
    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) {
        return false;
    }
    in.seekg(static_cast<std::streamoff>(entry.file_offset));
    std::vector<uint8_t> buf(entry.byte_size);
    in.read(
        reinterpret_cast<char*>(buf.data()),
        static_cast<std::streamsize>(entry.byte_size));
    if (!in.good()) {
        return false;
    }
    return DeserializeSnapshot(buf.data(), buf.size(), out_snapshot);
}

size_t ReplayStore::FindIndexAtLocked(int64_t target_steady_ms) const {
    if (index_.empty()) {
        return 0;
    }
    auto it = std::upper_bound(
        index_.begin(),
        index_.end(),
        target_steady_ms,
        [](int64_t ts, const IndexEntry& e) {
            return ts < e.recorded_steady_ms;
        });
    if (it == index_.begin()) {
        return 0;
    }
    return static_cast<size_t>(std::distance(index_.begin(), it) - 1);
}

bool ReplayStore::GetSnapshotAt(
    int64_t target_steady_ms,
    GameStateSnapshot& out_snapshot) const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (index_.empty()) {
        return false;
    }
    const size_t idx = FindIndexAtLocked(target_steady_ms);
    return ReadEntryLocked(index_[idx], out_snapshot);
}

bool ReplayStore::GetSnapshotAtOffsetFromLatest(
    int64_t offset_ms,
    GameStateSnapshot& out_snapshot) const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (index_.empty()) {
        return false;
    }
    const int64_t target_ms =
        index_.back().recorded_steady_ms - std::max<int64_t>(0, offset_ms);
    const size_t idx = FindIndexAtLocked(target_ms);
    return ReadEntryLocked(index_[idx], out_snapshot);
}

bool ReplayStore::StartReplayFrom(
    int64_t target_steady_ms,
    int64_t current_steady_ms) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (index_.empty()) {
        return false;
    }
    const size_t idx = FindIndexAtLocked(target_steady_ms);
    GameStateSnapshot snap;
    if (!ReadEntryLocked(index_[idx], snap)) {
        return false;
    }
    replaying_ = true;
    replay_anchor_target_ms_ = target_steady_ms;
    replay_anchor_wall_ms_ = current_steady_ms;
    replay_index_cursor_ = idx;
    cached_replay_snapshot_ = std::move(snap);
    has_cached_replay_snapshot_ = true;
    return true;
}

bool ReplayStore::StartReplayOffsetFromLatest(
    int64_t offset_ms,
    int64_t current_steady_ms) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (index_.empty()) {
        return false;
    }
    const int64_t target_ms =
        index_.back().recorded_steady_ms - std::max<int64_t>(0, offset_ms);
    const size_t idx = FindIndexAtLocked(target_ms);
    GameStateSnapshot snap;
    if (!ReadEntryLocked(index_[idx], snap)) {
        return false;
    }
    replaying_ = true;
    replay_anchor_target_ms_ = target_ms;
    replay_anchor_wall_ms_ = current_steady_ms;
    replay_index_cursor_ = idx;
    cached_replay_snapshot_ = std::move(snap);
    has_cached_replay_snapshot_ = true;
    return true;
}

void ReplayStore::StopReplay() {
    std::lock_guard<std::mutex> lock(mutex_);
    replaying_ = false;
    has_cached_replay_snapshot_ = false;
}

bool ReplayStore::IsReplaying() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return replaying_;
}

bool ReplayStore::GetCurrentReplayState(
    int64_t current_steady_ms,
    GameStateSnapshot& out_snapshot) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!replaying_ || index_.empty()) {
        return false;
    }
    const int64_t elapsed_wall =
        std::max<int64_t>(0, current_steady_ms - replay_anchor_wall_ms_);
    const int64_t playback_steady_ms = replay_anchor_target_ms_ + elapsed_wall;

    size_t target_idx = replay_index_cursor_;
    while (target_idx + 1 < index_.size() &&
           index_[target_idx + 1].recorded_steady_ms <= playback_steady_ms) {
        ++target_idx;
    }

    if (!has_cached_replay_snapshot_ || target_idx != replay_index_cursor_) {
        GameStateSnapshot loaded;
        if (!ReadEntryLocked(index_[target_idx], loaded)) {
            return false;
        }
        replay_index_cursor_ = target_idx;
        cached_replay_snapshot_ = std::move(loaded);
        has_cached_replay_snapshot_ = true;
    }

    out_snapshot = cached_replay_snapshot_;
    ShiftSnapshotSteadyClock(
        out_snapshot,
        current_steady_ms - playback_steady_ms);
    return true;
}

size_t ReplayStore::GetEntryCount() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return index_.size();
}

size_t ReplayStore::GetChunkCount() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return chunks_.size();
}

int64_t ReplayStore::GetOldestTimestampMs() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return index_.empty() ? 0 : index_.front().recorded_steady_ms;
}

int64_t ReplayStore::GetLatestTimestampMs() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return index_.empty() ? 0 : index_.back().recorded_steady_ms;
}

}  // namespace live_renderer
