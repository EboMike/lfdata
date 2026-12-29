#include "live_renderer/components/text_component.hpp"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <vector>
#include "live_renderer/components/counter_component.hpp"
#include "live_renderer/components/scorecard_helper.hpp"
#include "live_renderer/iplaylaserforce/center_short_names.hpp"
#include "live_renderer/render/font_renderer.hpp"

namespace live_renderer {

namespace {

void ReplaceAll(std::string& str, const std::string& from, const std::string& to) {
    if (from.empty()) return;
    size_t start_pos = 0;
    while ((start_pos = str.find(from, start_pos)) != std::string::npos) {
        str.replace(start_pos, from.length(), to);
        start_pos += to.length();
    }
}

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
        out.push_back(static_cast<char>(
            std::tolower(static_cast<unsigned char>(input[i]))));
    }
    return out;
}

std::string NormalizeGameFormat(std::string_view fmt) {
    std::string lower = ToLowerTrimmed(fmt);
    if (lower == "sm5" || lower == "space marines" ||
        lower == "space marines 5") {
        return "sm5";
    }
    return lower;
}

bool MatchesCenter(std::string_view centre_name, std::string_view target_center) {
    const std::string norm_target = ToLowerTrimmed(target_center);
    if (norm_target.empty()) {
        return false;
    }
    if (ToLowerTrimmed(centre_name) == norm_target) {
        return true;
    }
    const std::string short_name = CenterShortNames::GetShortName(centre_name);
    return ToLowerTrimmed(short_name) == norm_target;
}

std::string FormatPlayerTotalGames(const PlayerSnapshot& player) {
    if (player.is_dummy || !player.member_details.has_value() ||
        player.member_details->centres.empty()) {
        return "";
    }
    int total_missions = 0;
    for (const auto& centre : player.member_details->centres) {
        total_missions += centre.missions;
    }
    return std::to_string(total_missions);
}

std::string FormatPlayerTotalGamesThisFormat(
    const PlayerSnapshot& player,
    std::string_view game_type) {
    if (player.is_dummy || !player.member_details.has_value() ||
        player.member_details->centres.empty()) {
        return "";
    }
    const std::string target_fmt = NormalizeGameFormat(game_type);
    if (target_fmt.empty()) {
        return "";
    }
    int total_missions = 0;
    for (const auto& centre : player.member_details->centres) {
        for (const auto& summary : centre.summary) {
            if (NormalizeGameFormat(summary.game_type) == target_fmt) {
                total_missions += summary.missions;
            }
        }
    }
    return std::to_string(total_missions);
}

std::string FormatPlayerTotalGamesThisFormatCenter(
    const PlayerSnapshot& player,
    std::string_view game_type,
    std::string_view center) {
    if (player.is_dummy || !player.member_details.has_value() ||
        player.member_details->centres.empty()) {
        return "";
    }
    const std::string target_fmt = NormalizeGameFormat(game_type);
    if (target_fmt.empty() || ToLowerTrimmed(center).empty()) {
        return "";
    }
    int total_missions = 0;
    bool found_center = false;
    for (const auto& centre : player.member_details->centres) {
        if (!MatchesCenter(centre.name, center)) {
            continue;
        }
        found_center = true;
        for (const auto& summary : centre.summary) {
            if (NormalizeGameFormat(summary.game_type) == target_fmt) {
                total_missions += summary.missions;
            }
        }
    }
    return found_center ? std::to_string(total_missions) : "";
}

std::string FormatPlayerTopCenter(
    const PlayerSnapshot& player,
    size_t rank_index) {
    if (player.is_dummy || !player.member_details.has_value()) {
        return "";
    }
    const auto& centres = player.member_details->centres;
    if (rank_index >= centres.size()) {
        return "";
    }
    std::vector<const MemberCentreDetails*> sorted;
    sorted.reserve(centres.size());
    for (const auto& c : centres) {
        sorted.push_back(&c);
    }
    std::stable_sort(
        sorted.begin(),
        sorted.end(),
        [](const MemberCentreDetails* a, const MemberCentreDetails* b) {
            return a->missions > b->missions;
        });
    const MemberCentreDetails* target = sorted[rank_index];
    return CenterShortNames::GetShortName(target->name) + " (" +
           std::to_string(target->missions) + ")";
}

std::string FormatSm5RoleDisplayName(std::string_view role) {
    std::string lower;
    lower.reserve(role.size());
    for (unsigned char ch : role) {
        if (!std::isspace(ch)) {
            lower.push_back(static_cast<char>(std::tolower(ch)));
        }
    }
    if (lower == "commander") return "Commander";
    if (lower == "heavy") return "Heavy";
    if (lower == "scout") return "Scout";
    if (lower == "ammo") return "Ammo";
    if (lower == "medic") return "Medic";
    if (lower.empty()) return "";
    lower[0] = static_cast<char>(
        std::toupper(static_cast<unsigned char>(lower[0])));
    return lower;
}

std::string FormatPlayerTopSm5Role(
    const PlayerSnapshot& player,
    size_t rank_index) {
    if (player.is_dummy || !player.sm5_role_stats.has_value()) {
        return "";
    }
    const auto& roles = player.sm5_role_stats->roles;
    std::vector<const PlayerSm5RoleCount*> sorted;
    sorted.reserve(roles.size());
    for (const auto& r : roles) {
        if (!r.role.empty() && r.games > 0) {
            sorted.push_back(&r);
        }
    }
    if (rank_index >= sorted.size()) {
        return "";
    }
    std::stable_sort(
        sorted.begin(),
        sorted.end(),
        [](const PlayerSm5RoleCount* a, const PlayerSm5RoleCount* b) {
            if (a->games != b->games) return a->games > b->games;
            return a->role < b->role;
        });
    const PlayerSm5RoleCount* target = sorted[rank_index];
    return FormatSm5RoleDisplayName(target->role) + " (" +
           std::to_string(target->games) + ")";
}

bool HasMatchingCompetitionRoleStats(const PlayerSnapshot& player) {
    if (player.is_dummy || !player.competition_role_stats.has_value()) {
        return false;
    }
    auto to_lower_trim = [](std::string_view s) {
        std::string out;
        out.reserve(s.size());
        for (unsigned char ch : s) {
            if (!std::isspace(ch)) {
                out.push_back(static_cast<char>(std::tolower(ch)));
            }
        }
        return out;
    };
    const std::string p_role = to_lower_trim(player.role);
    const std::string s_role = to_lower_trim(
        player.competition_role_stats->role);
    return !p_role.empty() && p_role == s_role;
}

std::string FormatPlayerCompetitionRoleAvgHitDiff(
    const PlayerSnapshot& player) {
    if (!HasMatchingCompetitionRoleStats(player) ||
        !player.competition_role_stats->avg_hit_diff.has_value()) {
        return "";
    }
    char buf[32];
    std::snprintf(
        buf,
        sizeof(buf),
        "%.2f",
        *player.competition_role_stats->avg_hit_diff);
    return std::string(buf);
}

std::string FormatPlayerCompetitionRoleHighestScore(
    const PlayerSnapshot& player) {
    if (!HasMatchingCompetitionRoleStats(player) ||
        !player.competition_role_stats->highest_score.has_value()) {
        return "";
    }
    return std::to_string(*player.competition_role_stats->highest_score);
}

std::vector<std::vector<TextRun>> SplitRunsByNewline(
    const std::vector<TextRun>& runs) {
    std::vector<std::vector<TextRun>> lines(1);
    for (const auto& run : runs) {
        if (run.is_image) {
            lines.back().push_back(run);
            continue;
        }
        size_t pos = 0;
        while (pos <= run.text.size()) {
            size_t nl = run.text.find('\n', pos);
            std::string_view part = (nl == std::string::npos)
                ? std::string_view(run.text).substr(pos)
                : std::string_view(run.text).substr(pos, nl - pos);
            if (!part.empty()) {
                TextRun line_run;
                line_run.text = std::string(part);
                line_run.hex_color = run.hex_color;
                line_run.bold = run.bold;
                line_run.italic = run.italic;
                lines.back().push_back(std::move(line_run));
            }
            if (nl == std::string::npos) break;
            lines.emplace_back();
            pos = nl + 1;
        }
    }
    return lines;
}

void EmitLineCommands(
    const ElementConfig& element,
    const std::vector<TextRun>& runs,
    const std::array<float, 4>& pixel_rect,
    bool rapid_fire,
    float font_size_px,
    RenderBatch& batch,
    float tilt_deg,
    const std::array<float, 4>& container_rect,
    bool clip_to_container) {
    if (runs.empty()) return;

    // Fast-path: single plain text run
    if (runs.size() == 1 && !runs[0].is_image) {
        RenderCommand cmd;
        cmd.type = RenderCommand::Type::Text;
        cmd.pixel_rect = pixel_rect;
        cmd.text = runs[0].text;
        cmd.font = element.font;
        cmd.hex_color = runs[0].hex_color;
        cmd.font_size_px = font_size_px;
        cmd.alignment = element.alignment.empty() ? "left" : element.alignment;
        cmd.vertical_alignment = element.vertical_alignment.empty()
            ? "middle"
            : element.vertical_alignment;
        cmd.black_outline = true;
        cmd.outline_alpha = element.text_border_alpha.value_or(1.0f);
        cmd.outline_size_px = element.text_border_size.value_or(-1.0f);
        cmd.rapid_fire_effect = rapid_fire;
        cmd.bold = runs[0].bold;
        cmd.italic = runs[0].italic;
        cmd.opacity = element.opacity;
        cmd.tilt_deg = tilt_deg;
        cmd.container_rect = container_rect;
        cmd.clip_to_container = clip_to_container;
        batch.commands.push_back(cmd);
        return;
    }

    // Multi-run layout with inline images, colors, or bold/italic styles
    std::vector<float> run_widths;
    run_widths.reserve(runs.size());
    float total_width = 0.0f;

    for (const auto& run : runs) {
        float w = 0.0f;
        if (run.is_image) {
            w = font_size_px;
        } else {
            w = FontRenderer::MeasureText(
                run.text, element.font, font_size_px, run.bold, run.italic);
        }
        run_widths.push_back(w);
        total_width += w;
    }

    float cur_x = pixel_rect[0];
    const std::string align =
        element.alignment.empty() ? "left" : element.alignment;
    const std::string v_align =
        element.vertical_alignment.empty() ? "middle" : element.vertical_alignment;
    if (align == "center") {
        cur_x += std::max(0.0f, (pixel_rect[2] - total_width) * 0.5f);
    } else if (align == "right") {
        cur_x += std::max(0.0f, pixel_rect[2] - total_width);
    }

    float img_y = pixel_rect[1];
    if (v_align == "bottom") {
        img_y += std::max(0.0f, pixel_rect[3] - font_size_px);
    } else if (v_align != "top") {
        img_y += std::max(0.0f, (pixel_rect[3] - font_size_px) * 0.5f);
    }

    for (size_t i = 0; i < runs.size(); ++i) {
        const auto& run = runs[i];
        const float rw = run_widths[i];

        if (run.is_image) {
            RenderCommand icmd;
            icmd.type = RenderCommand::Type::TexturedQuad;
            icmd.pixel_rect = {
                cur_x,
                img_y,
                font_size_px,
                font_size_px
            };
            icmd.texture_asset = run.image_asset;
            icmd.opacity = element.opacity;
            icmd.aliasing = element.aliasing.empty()
                ? "trilinear" : element.aliasing;
            icmd.tilt_deg = tilt_deg;
            icmd.container_rect = container_rect;
            icmd.clip_to_container = clip_to_container;
            batch.commands.push_back(icmd);
        } else if (!run.text.empty()) {
            RenderCommand tcmd;
            tcmd.type = RenderCommand::Type::Text;
            tcmd.pixel_rect = {cur_x, pixel_rect[1], rw, pixel_rect[3]};
            tcmd.text = run.text;
            tcmd.font = element.font;
            tcmd.hex_color = run.hex_color;
            tcmd.font_size_px = font_size_px;
            tcmd.alignment = "left";
            tcmd.vertical_alignment = v_align;
            tcmd.black_outline = true;
            tcmd.outline_alpha = element.text_border_alpha.value_or(1.0f);
            tcmd.outline_size_px = element.text_border_size.value_or(-1.0f);
            tcmd.rapid_fire_effect = rapid_fire;
            tcmd.bold = run.bold;
            tcmd.italic = run.italic;
            tcmd.opacity = element.opacity;
            tcmd.tilt_deg = tilt_deg;
            tcmd.container_rect = container_rect;
            tcmd.clip_to_container = clip_to_container;
            batch.commands.push_back(tcmd);
        }

        cur_x += rw;
    }
}

}  // namespace

std::string TextComponent::ResolvePlayerText(
    std::string_view element_type,
    const PlayerSnapshot& player,
    std::string_view default_text,
    std::string_view game_type,
    std::string_view center) {
    if (element_type == "player_name") {
        return player.is_dummy ? "" : player.name;
    }
    if (element_type == "player_score") {
        return std::to_string(player.score);
    }
    if (element_type == "player_lives") {
        return std::to_string(player.lives);
    }
    if (element_type == "player_ammo") {
        return std::to_string(player.shots);
    }
    if (element_type == "player_missiles") {
        return std::to_string(player.missiles);
    }
    if (element_type == "player_hitpoints") {
        if (!player.is_dummy && !player.role.empty()) {
            std::string role_lower = player.role;
            std::transform(
                role_lower.begin(),
                role_lower.end(),
                role_lower.begin(),
                ::tolower);
            if (role_lower.find("commander") == std::string::npos &&
                role_lower.find("heavy") == std::string::npos) {
                return "";
            }
        }
        return std::to_string(player.hitpoints);
    }
    if (element_type == "player_special_points") {
        return player.is_dummy ? "" : std::to_string(player.special_points);
    }
    if (element_type == "player_goals") {
        return std::to_string(player.goals);
    }
    if (element_type == "player_assists") {
        return std::to_string(player.assists);
    }
    if (element_type == "player_clears") {
        return std::to_string(player.clears);
    }
    if (element_type == "player_steals") {
        return std::to_string(player.steals);
    }
    if (element_type == "player_zaps") {
        return std::to_string(player.blocks);
    }
    if (element_type == "player_role") {
        return player.is_dummy ? "" : player.role;
    }
    if (element_type == "player_medic_hits" ||
        element_type == "medic_hits_string" ||
        element_type == "player_medic_hits_string") {
        return player.medic_hits;
    }
    if (element_type == "player_shots_fired") {
        return std::to_string(player.shots_fired);
    }
    if (element_type == "player_shots_landed") {
        return std::to_string(player.shots_hit);
    }
    if (element_type == "player_accuracy") {
        return player.accuracy;
    }
    if (element_type == "player_accuracy_string") {
        if (player.shots_fired == 0) return "";
        return std::to_string(player.shots_hit) + "/" +
               std::to_string(player.shots_fired) + " (" +
               player.accuracy + ")";
    }
    if (element_type == "nukes_activated" ||
        element_type == "player_nukes_activated") {
        return std::to_string(player.nukes_activated);
    }
    if (element_type == "nukes_detonated" ||
        element_type == "player_nukes_detonated") {
        return std::to_string(player.nukes_detonated);
    }
    if (element_type == "missiles_fired" ||
        element_type == "player_missiles_fired") {
        return std::to_string(player.missiles_fired);
    }
    if (element_type == "missiles_landed" ||
        element_type == "player_missiles_landed") {
        return std::to_string(player.missiles_landed);
    }
    if (element_type == "missile_accuracy_string" ||
        element_type == "player_missile_accuracy_string") {
        std::string role_lower = player.role;
        std::transform(
            role_lower.begin(),
            role_lower.end(),
            role_lower.begin(),
            ::tolower);
        if (!player.is_dummy && role_lower != "commander" &&
            role_lower != "heavy") {
            return "";
        }
        return std::to_string(player.missiles_landed) + "/" +
               std::to_string(player.missiles_fired);
    }
    if (element_type == "nuke_accuracy_string" ||
        element_type == "player_nuke_accuracy_string") {
        const std::string role_lower = ToLowerTrimmed(player.role);
        if (!player.is_dummy && role_lower != "commander") {
            return "";
        }
        return std::to_string(player.nukes_detonated) + "/" +
               std::to_string(player.nukes_activated);
    }
    if (element_type == "player_total_games") {
        return FormatPlayerTotalGames(player);
    }
    if (element_type == "player_total_games_this_format") {
        return FormatPlayerTotalGamesThisFormat(player, game_type);
    }
    if (element_type == "player_total_games_this_format_center") {
        return FormatPlayerTotalGamesThisFormatCenter(
            player, game_type, center);
    }
    if (element_type == "player_top_center_1") {
        return FormatPlayerTopCenter(player, 0);
    }
    if (element_type == "player_top_center_2") {
        return FormatPlayerTopCenter(player, 1);
    }
    if (element_type == "player_top_center_3") {
        return FormatPlayerTopCenter(player, 2);
    }
    if (element_type == "player_top_sm5_role_1") {
        return FormatPlayerTopSm5Role(player, 0);
    }
    if (element_type == "player_top_sm5_role_2") {
        return FormatPlayerTopSm5Role(player, 1);
    }
    if (element_type == "player_top_sm5_role_3") {
        return FormatPlayerTopSm5Role(player, 2);
    }
    if (element_type == "player_competition_role_avg_hit_diff") {
        return FormatPlayerCompetitionRoleAvgHitDiff(player);
    }
    if (element_type == "player_competition_role_highest_score") {
        return FormatPlayerCompetitionRoleHighestScore(player);
    }
    if (element_type == "team_name") {
        return player.team_name;
    }

    if (!default_text.empty()) {
        std::string res(default_text);
        ReplaceAll(res, "{name}", player.is_dummy ? "" : player.name);
        ReplaceAll(res, "{player_name}", player.is_dummy ? "" : player.name);
        ReplaceAll(res, "{score}", std::to_string(player.score));
        ReplaceAll(res, "{player_score}", std::to_string(player.score));
        ReplaceAll(res, "{lives}", std::to_string(player.lives));
        ReplaceAll(res, "{player_lives}", std::to_string(player.lives));
        ReplaceAll(res, "{ammo}", std::to_string(player.shots));
        ReplaceAll(res, "{player_ammo}", std::to_string(player.shots));
        ReplaceAll(res, "{shots}", std::to_string(player.shots));
        ReplaceAll(res, "{missiles}", std::to_string(player.missiles));
        ReplaceAll(res, "{player_missiles}", std::to_string(player.missiles));
        ReplaceAll(res, "{hitpoints}", std::to_string(player.hitpoints));
        ReplaceAll(
            res,
            "{special_points}",
            player.is_dummy ? "" : std::to_string(player.special_points));
        ReplaceAll(
            res,
            "{player_special_points}",
            player.is_dummy ? "" : std::to_string(player.special_points));
        ReplaceAll(res, "{role}", player.is_dummy ? "" : player.role);
        ReplaceAll(res, "{player_role}", player.is_dummy ? "" : player.role);
        ReplaceAll(res, "{goals}", std::to_string(player.goals));
        ReplaceAll(res, "{player_goals}", std::to_string(player.goals));
        ReplaceAll(res, "{assists}", std::to_string(player.assists));
        ReplaceAll(res, "{player_assists}", std::to_string(player.assists));
        ReplaceAll(res, "{clears}", std::to_string(player.clears));
        ReplaceAll(res, "{player_clears}", std::to_string(player.clears));
        ReplaceAll(res, "{steals}", std::to_string(player.steals));
        ReplaceAll(res, "{player_steals}", std::to_string(player.steals));
        ReplaceAll(res, "{zaps}", std::to_string(player.blocks));
        ReplaceAll(res, "{player_zaps}", std::to_string(player.blocks));
        ReplaceAll(res, "{medic_hits}", player.medic_hits);
        ReplaceAll(res, "{player_medic_hits}", player.medic_hits);
        ReplaceAll(res, "{medic_hits_string}", player.medic_hits);
        ReplaceAll(res, "{player_medic_hits_string}", player.medic_hits);
        ReplaceAll(res, "{shots_fired}", std::to_string(player.shots_fired));
        ReplaceAll(
            res, "{player_shots_fired}", std::to_string(player.shots_fired));
        ReplaceAll(res, "{shots_landed}", std::to_string(player.shots_hit));
        ReplaceAll(
            res, "{player_shots_landed}", std::to_string(player.shots_hit));
        ReplaceAll(res, "{accuracy}", player.accuracy);
        ReplaceAll(res, "{player_accuracy}", player.accuracy);
        ReplaceAll(
            res, "{nukes_activated}", std::to_string(player.nukes_activated));
        ReplaceAll(
            res, "{nukes_detonated}", std::to_string(player.nukes_detonated));
        ReplaceAll(
            res, "{missiles_fired}", std::to_string(player.missiles_fired));
        ReplaceAll(
            res,
            "{player_missiles_fired}",
            std::to_string(player.missiles_fired));
        ReplaceAll(
            res, "{missiles_landed}", std::to_string(player.missiles_landed));
        ReplaceAll(
            res,
            "{player_missiles_landed}",
            std::to_string(player.missiles_landed));
        {
            const std::string role_lower = ToLowerTrimmed(player.role);
            const std::string nuke_acc =
                (!player.is_dummy && role_lower != "commander")
                    ? ""
                    : (std::to_string(player.nukes_detonated) + "/" +
                       std::to_string(player.nukes_activated));
            ReplaceAll(res, "{nuke_accuracy_string}", nuke_acc);
            ReplaceAll(res, "{player_nuke_accuracy_string}", nuke_acc);
        }
        ReplaceAll(
            res, "{player_total_games}", FormatPlayerTotalGames(player));
        ReplaceAll(
            res,
            "{player_total_games_this_format}",
            FormatPlayerTotalGamesThisFormat(player, game_type));
        ReplaceAll(
            res,
            "{player_total_games_this_format_center}",
            FormatPlayerTotalGamesThisFormatCenter(player, game_type, center));
        ReplaceAll(
            res, "{player_top_center_1}", FormatPlayerTopCenter(player, 0));
        ReplaceAll(
            res, "{player_top_center_2}", FormatPlayerTopCenter(player, 1));
        ReplaceAll(
            res, "{player_top_center_3}", FormatPlayerTopCenter(player, 2));
        ReplaceAll(
            res,
            "{player_top_sm5_role_1}",
            FormatPlayerTopSm5Role(player, 0));
        ReplaceAll(
            res,
            "{player_top_sm5_role_2}",
            FormatPlayerTopSm5Role(player, 1));
        ReplaceAll(
            res,
            "{player_top_sm5_role_3}",
            FormatPlayerTopSm5Role(player, 2));
        ReplaceAll(
            res,
            "{player_competition_role_avg_hit_diff}",
            FormatPlayerCompetitionRoleAvgHitDiff(player));
        ReplaceAll(
            res,
            "{player_competition_role_highest_score}",
            FormatPlayerCompetitionRoleHighestScore(player));
        ReplaceAll(res, "{team_name}", player.team_name);
        return res;
    }

    return std::string(default_text);
}

void TextComponent::GenerateCommands(
    const ElementConfig& element,
    std::string_view raw_text,
    const std::array<float, 4>& pixel_rect,
    const std::string& base_color,
    bool rapid_fire,
    float window_height,
    RenderBatch& batch,
    float tilt_deg,
    const std::array<float, 4>& container_rect,
    bool clip_to_container) {
    if (raw_text.empty()) return;

    const float font_size_px = RichTextLayout::ComputePixelFontSize(
        element.font_size > 0.0f ? element.font_size : 20.0f,
        window_height);

    std::string normalized_storage;
    std::string_view effective_text = raw_text;
    if (raw_text.find("\\n") != std::string_view::npos) {
        normalized_storage.assign(raw_text);
        ReplaceAll(normalized_storage, "\\n", "\n");
        effective_text = normalized_storage;
    }

    std::string color;
    if (!element.color.empty() && element.color != "#ffffff") {
        color = element.color;
    } else if (!base_color.empty()) {
        color = base_color;
    } else {
        color = "#ffffff";
    }

    const auto runs = RichTextLayout::ParseMarkup(effective_text, color);
    if (runs.empty()) return;

    const auto lines = SplitRunsByNewline(runs);
    if (lines.size() == 1) {
        EmitLineCommands(
            element, lines[0], pixel_rect, rapid_fire, font_size_px, batch,
            tilt_deg, container_rect, clip_to_container);
        return;
    }

    const float line_h = font_size_px;
    const float scaled_spacing =
        RichTextLayout::ComputePixelVerticalSpacing(
            element.vertical_spacing, window_height);
    const float step_y = line_h + scaled_spacing;
    const size_t num_lines = lines.size();
    const float total_h =
        (static_cast<float>(num_lines) * line_h) +
        (static_cast<float>(num_lines - 1) * scaled_spacing);
    float block_start_y = pixel_rect[1];
    if (element.vertical_alignment == "bottom") {
        block_start_y += std::max(0.0f, pixel_rect[3] - total_h);
    } else if (element.vertical_alignment != "top") {
        block_start_y += std::max(0.0f, (pixel_rect[3] - total_h) * 0.5f);
    }

    for (size_t line_idx = 0; line_idx < num_lines; ++line_idx) {
        if (lines[line_idx].empty()) continue;
        std::array<float, 4> line_rect{
            pixel_rect[0],
            block_start_y + (static_cast<float>(line_idx) * step_y),
            pixel_rect[2],
            line_h
        };
        EmitLineCommands(
            element, lines[line_idx], line_rect, rapid_fire, font_size_px,
            batch, tilt_deg, container_rect, clip_to_container);
    }
}

std::string DimHexHalf(const std::string& hex) {
    if (hex.size() < 7 || hex[0] != '#') {
        return hex;
    }
    int r = 255;
    int g = 255;
    int b = 255;
    try {
        r = std::stoi(hex.substr(1, 2), nullptr, 16) / 2;
        g = std::stoi(hex.substr(3, 2), nullptr, 16) / 2;
        b = std::stoi(hex.substr(5, 2), nullptr, 16) / 2;
    } catch (...) {
        return hex;
    }
    char buf[16];
    if (hex.size() >= 9) {
        std::snprintf(
            buf, sizeof(buf), "#%02x%02x%02x%s",
            r, g, b, hex.substr(7, 2).c_str());
    } else {
        std::snprintf(buf, sizeof(buf), "#%02x%02x%02x", r, g, b);
    }
    return std::string(buf);
}

std::string ComputeTintedHexColor(
    const ElementConfig& element,
    const std::string& target_hex) {
    const bool has_custom_color =
        !element.color.empty() && element.color != "#ffffff";
    const float text_tint = element.text_tint_team_color.has_value()
        ? std::clamp(*element.text_tint_team_color, 0.0f, 1.0f)
        : (element.tint_team_color > 0.0f
               ? std::clamp(element.tint_team_color, 0.0f, 1.0f)
               : (has_custom_color ? 0.0f : 1.0f));

    const std::string base_hex =
        element.color.empty() ? "#ffffff" : element.color;
    const auto base_rgba = ScorecardHelper::ParseHexColor(base_hex, 1.0f);
    const auto team_rgba = ScorecardHelper::ParseHexColor(
        target_hex.empty() ? "#ffffff" : target_hex, 1.0f);
    auto to_byte = [](float v) -> int {
        return std::clamp(static_cast<int>(v * 255.0f + 0.5f), 0, 255);
    };
    const int r = to_byte(
        base_rgba[0] + (team_rgba[0] - base_rgba[0]) * text_tint);
    const int g = to_byte(
        base_rgba[1] + (team_rgba[1] - base_rgba[1]) * text_tint);
    const int b = to_byte(
        base_rgba[2] + (team_rgba[2] - base_rgba[2]) * text_tint);
    char blended_hex[16];
    std::snprintf(blended_hex, sizeof(blended_hex), "#%02x%02x%02x", r, g, b);
    return std::string(blended_hex);
}

void TextComponent::GenerateUserTextCommands(
    const ElementConfig& element,
    const GameStateSnapshot& state,
    const std::array<float, 4>& pixel_rect,
    float window_height,
    RenderBatch& batch,
    const std::string& team_color,
    const std::string& team_name) {
    std::string raw_text = element.text;
    if (element.type == "team_name" || !team_name.empty()) {
        ReplaceAll(raw_text, "{team_name}", team_name);
    }
    const std::string text = RichTextLayout::SubstitutePlaceholders(
        raw_text, state);
    if (!team_color.empty()) {
        ElementConfig resolved_element = element;
        resolved_element.color.clear();
        const std::string blended_hex =
            ComputeTintedHexColor(element, team_color);
        GenerateCommands(
            resolved_element,
            text,
            pixel_rect,
            blended_hex,
            false,
            window_height,
            batch);
        return;
    }
    GenerateCommands(
        element,
        text,
        pixel_rect,
        element.color,
        false,
        window_height,
        batch);
}

std::string TextComponent::GetRoleImageAsset(std::string_view role) {
    if (role.empty()) return "assets/sm5/commander.png";

    std::string lower_role;
    lower_role.reserve(role.size());
    for (char c : role) {
        lower_role.push_back(
            static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    }

    if (lower_role.find("ammo") != std::string::npos) {
        return "assets/sm5/ammo.png";
    }
    if (lower_role.find("commander") != std::string::npos) {
        return "assets/sm5/commander.png";
    }
    if (lower_role.find("heavy") != std::string::npos) {
        return "assets/sm5/heavy.png";
    }
    if (lower_role.find("scout") != std::string::npos) {
        return "assets/sm5/scout.png";
    }
    if (lower_role.find("medic") != std::string::npos) {
        return "assets/sm5/medic.png";
    }

    return "assets/sm5/" + lower_role + ".png";
}

void TextComponent::GeneratePlayerElementCommands(
    const ElementConfig& element,
    const PlayerSnapshot& player,
    const std::string& team_color,
    const std::array<float, 4>& pixel_rect,
    float window_height,
    RenderBatch& batch,
    std::string_view game_type,
    std::string_view center) {
    const std::string state_color =
        ScorecardHelper::GetRowTextColor(player, team_color);

    // In SM5, player_role is visualized with an image from assets/sm5/
    if (element.type == "player_role") {
        if (player.is_dummy) {
            return;
        }
        std::string role_name = player.role.empty() ? "commander" : player.role;
        std::string role_asset = GetRoleImageAsset(role_name);
        if (!role_asset.empty()) {
            const float font_size_px = RichTextLayout::ComputePixelFontSize(
                element.font_size > 0.0f ? element.font_size : 20.0f,
                window_height);

            const float icon_size =
                font_size_px > 0.0f ? font_size_px : 20.0f;

            float icon_x = pixel_rect[0];
            const std::string align =
                element.alignment.empty() ? "left" : element.alignment;
            if (align == "center") {
                icon_x += std::max(0.0f, (pixel_rect[2] - icon_size) * 0.5f);
            } else if (align == "right") {
                icon_x += std::max(0.0f, pixel_rect[2] - icon_size);
            }
            const float icon_y =
                pixel_rect[1] +
                std::max(0.0f, (pixel_rect[3] - icon_size) * 0.5f);

            RenderCommand cmd;
            cmd.type = RenderCommand::Type::TexturedQuad;
            cmd.pixel_rect = {icon_x, icon_y, icon_size, icon_size};
            cmd.texture_asset = role_asset;
            cmd.opacity = element.opacity;
            cmd.aliasing = element.aliasing.empty()
                ? "trilinear" : element.aliasing;
            const float tint_amount = element.text_tint_team_color.has_value()
                ? std::clamp(*element.text_tint_team_color, 0.0f, 1.0f)
                : (element.tint_team_color > 0.0f
                       ? element.tint_team_color
                       : 1.0f);
            cmd.color_rgba = ScorecardHelper::ComputeTeamTint(
                state_color, tint_amount);
            batch.commands.push_back(cmd);
            return;
        }
    }

    if (!player.is_dummy &&
        CounterComponent::IsBoundedNumericElement(element.type) &&
        (CounterComponent::IsCircleMode(element) ||
         CounterComponent::IsTicksMode(element))) {
        CounterComponent::GenerateCommands(
            element, player, pixel_rect, window_height, batch, team_color);
        return;
    }

    const std::string text = ResolvePlayerText(
        element.type, player, element.text, game_type, center);

    const bool is_up = (player.state == 0 && player.lives > 0);
    const bool active_rapid_fire = player.has_rapid_fire && is_up;

    const bool dim_hp = element.type == "player_hitpoints" &&
        !player.is_dummy && (player.state == 2 || player.state == 3);
    ElementConfig color_el = element;
    std::string effective_state_color = state_color;
    if (dim_hp) {
        const std::string base =
            color_el.color.empty() ? "#ffffff" : color_el.color;
        color_el.color = DimHexHalf(base);
        if (effective_state_color.empty()) {
            effective_state_color = DimHexHalf("#ffffff");
        }
    }

    const std::string blended_hex =
        ComputeTintedHexColor(color_el, effective_state_color);

    ElementConfig resolved_element = element;
    resolved_element.color.clear();
    GenerateCommands(
        resolved_element,
        text,
        pixel_rect,
        blended_hex,
        active_rapid_fire,
        window_height,
        batch);
}

}  // namespace live_renderer
