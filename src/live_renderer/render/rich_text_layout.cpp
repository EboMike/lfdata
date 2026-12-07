#include "live_renderer/render/rich_text_layout.hpp"
#include <cctype>
#include <regex>

namespace live_renderer {

namespace {

bool StartsWithIgnoreCase(std::string_view str, std::string_view prefix) {
    if (str.size() < prefix.size()) return false;
    for (size_t idx = 0; idx < prefix.size(); ++idx) {
        const unsigned char a = static_cast<unsigned char>(str[idx]);
        const unsigned char b = static_cast<unsigned char>(prefix[idx]);
        if (std::tolower(a) != std::tolower(b)) return false;
    }
    return true;
}

}  // namespace

std::string RichTextLayout::ComputeTeamPointDiff(
    const GameStateSnapshot& state,
    std::string* out_leading_team_rgb) {
    if (out_leading_team_rgb) {
        out_leading_team_rgb->clear();
    }
    if (state.teams.size() < 2) {
        return "";
    }

    const TeamSnapshot* best = nullptr;
    const TeamSnapshot* second = nullptr;
    for (const auto& [id, team] : state.teams) {
        (void)id;
        if (best == nullptr || team.score > best->score) {
            second = best;
            best = &team;
        } else if (second == nullptr || team.score > second->score) {
            second = &team;
        }
    }

    if (best == nullptr || second == nullptr) {
        return "";
    }
    const int diff = best->score - second->score;
    if (diff <= 0) {
        return "";
    }
    if (out_leading_team_rgb) {
        *out_leading_team_rgb = best->rgb;
    }
    return std::to_string(diff);
}

std::string RichTextLayout::SubstitutePlaceholders(
    std::string_view raw_text,
    const GameStateSnapshot& state) {
    std::string result(raw_text);

    auto replace_all = [](std::string& str, const std::string& from, const std::string& to) {
        size_t start_pos = 0;
        while ((start_pos = str.find(from, start_pos)) != std::string::npos) {
            str.replace(start_pos, from.length(), to);
            start_pos += to.length();
        }
    };

    replace_all(result, "{game_type}", state.game_type);
    replace_all(result, "{center}", state.center_name.empty() ? state.center_id : state.center_name);
    replace_all(result, "{competition_name}", state.competition_name);
    replace_all(result, "{competition_team_1_name}", state.competition_team_1_name);
    replace_all(result, "{competition_team_2_name}", state.competition_team_2_name);
    replace_all(
        result,
        "{competition_team_1_short_name}",
        state.competition_team_1_short_name);
    replace_all(
        result,
        "{competition_team_2_short_name}",
        state.competition_team_2_short_name);
    replace_all(
        result,
        "{competition_team_1_wins}",
        state.competition_team_1_wins);
    replace_all(
        result,
        "{competition_team_1_wins_this_round}",
        state.competition_team_1_wins_this_round);
    replace_all(
        result,
        "{competition_team_1_losses}",
        state.competition_team_1_losses);
    replace_all(
        result,
        "{competition_team_2_wins}",
        state.competition_team_2_wins);
    replace_all(
        result,
        "{competition_team_2_wins_this_round}",
        state.competition_team_2_wins_this_round);
    replace_all(
        result,
        "{competition_team_2_losses}",
        state.competition_team_2_losses);
    replace_all(result, "{next_scheduled_game_team_1_name}", state.next_scheduled_game_team_1_name);
    replace_all(result, "{next_scheduled_game_team_2_name}", state.next_scheduled_game_team_2_name);
    replace_all(
        result,
        "{current_competition_short_game_name}",
        state.current_competition_short_game_name);
    replace_all(
        result,
        "{next_scheduled_competition_short_game_name}",
        state.next_scheduled_competition_short_game_name);
    replace_all(
        result,
        "{current_competition_long_game_name}",
        state.current_competition_long_game_name);
    replace_all(
        result,
        "{next_scheduled_competition_long_game_name}",
        state.next_scheduled_competition_long_game_name);
    replace_all(
        result,
        "{current_competition_game_name_no_prefix}",
        state.current_competition_game_name_no_prefix);
    replace_all(
        result,
        "{next_scheduled_competition_game_name_no_prefix}",
        state.next_scheduled_competition_game_name_no_prefix);
    replace_all(result, "{team_point_diff}", ComputeTeamPointDiff(state));

    return result;
}

std::vector<TextRun> RichTextLayout::ParseMarkup(
    std::string_view text,
    const std::string& default_color) {
    std::vector<TextRun> runs;
    if (text.empty()) return runs;

    std::vector<std::string> color_stack;
    color_stack.push_back(default_color);
    int bold_depth = 0;
    int italic_depth = 0;
    std::string buffer;

    auto flush_buffer = [&]() {
        if (buffer.empty()) return;
        TextRun run;
        run.text = std::move(buffer);
        run.hex_color = color_stack.back();
        run.bold = (bold_depth > 0);
        run.italic = (italic_depth > 0);
        runs.push_back(std::move(run));
        buffer.clear();
    };

    size_t i = 0;
    while (i < text.size()) {
        if (text[i] == '<') {
            std::string_view rest = text.substr(i);
            if (StartsWithIgnoreCase(rest, "<b>")) {
                flush_buffer();
                bold_depth++;
                i += 3;
                continue;
            }
            if (StartsWithIgnoreCase(rest, "</b>")) {
                flush_buffer();
                if (bold_depth > 0) bold_depth--;
                i += 4;
                continue;
            }
            if (StartsWithIgnoreCase(rest, "<i>")) {
                flush_buffer();
                italic_depth++;
                i += 3;
                continue;
            }
            if (StartsWithIgnoreCase(rest, "</i>")) {
                flush_buffer();
                if (italic_depth > 0) italic_depth--;
                i += 4;
                continue;
            }
            if (StartsWithIgnoreCase(rest, "</font>")) {
                flush_buffer();
                if (color_stack.size() > 1) color_stack.pop_back();
                i += 7;
                continue;
            }
            if (StartsWithIgnoreCase(rest, "<font") &&
                rest.size() > 5 &&
                (rest[5] == ' ' || rest[5] == '\t' || rest[5] == '>')) {
                size_t tag_end = text.find('>', i);
                if (tag_end != std::string_view::npos) {
                    flush_buffer();
                    std::string color = color_stack.back();
                    size_t q1 = text.find('"', i);
                    size_t q2 = (q1 != std::string_view::npos && q1 < tag_end)
                        ? text.find('"', q1 + 1)
                        : std::string_view::npos;
                    if (q1 != std::string_view::npos &&
                        q2 != std::string_view::npos &&
                        q2 < tag_end) {
                        color = std::string(text.substr(q1 + 1, q2 - q1 - 1));
                    } else {
                        size_t sq1 = text.find('\'', i);
                        size_t sq2 = (sq1 != std::string_view::npos && sq1 < tag_end)
                            ? text.find('\'', sq1 + 1)
                            : std::string_view::npos;
                        if (sq1 != std::string_view::npos &&
                            sq2 != std::string_view::npos &&
                            sq2 < tag_end) {
                            color = std::string(text.substr(sq1 + 1, sq2 - sq1 - 1));
                        }
                    }
                    color_stack.push_back(std::move(color));
                    i = tag_end + 1;
                    continue;
                }
            }
        } else if (text[i] == '[' && text.substr(i, 5) == "[img:") {
            size_t bracket_end = text.find(']', i);
            if (bracket_end != std::string_view::npos) {
                flush_buffer();
                std::string asset =
                    std::string(text.substr(i + 5, bracket_end - i - 5));
                TextRun img_run;
                img_run.is_image = true;
                img_run.image_asset = std::move(asset);
                runs.push_back(std::move(img_run));
                i = bracket_end + 1;
                continue;
            }
        }

        buffer.push_back(text[i]);
        i++;
    }

    flush_buffer();
    return runs;
}

}  // namespace live_renderer

