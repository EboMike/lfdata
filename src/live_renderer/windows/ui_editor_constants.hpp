#ifndef LIVE_RENDERER_WINDOWS_UI_EDITOR_CONSTANTS_HPP_
#define LIVE_RENDERER_WINDOWS_UI_EDITOR_CONSTANTS_HPP_

namespace live_renderer {

inline constexpr const char* const kTopLevelElementTypes[] = {
    "user_text",
    "competition_name",
    "competition_team_1_name",
    "competition_team_2_name",
    "next_scheduled_game_team_1_name",
    "next_scheduled_game_team_2_name",
    "team_point_diff",
    "game_timer",
    "game_momentum",
    "user_image",
    "map",
    "team_name",
    "team_score",
    "team_logo",
    "movie",
    "feed",
    "team_scorecard",
    "game_scorecard",
    "team_roster",
    "player_hud",
    "event_scroller",
    "important_game_messages",
    "group"
};

inline constexpr const char* const kScorecardRowElementTypes[] = {
    "user_text",
    "user_image",
    "player_hud_downtime_bar",
    "player_name",
    "player_role",
    "player_profile_picture",
    "team_name",
    "team_score",
    "team_logo",
    "player_score",
    "player_lives",
    "player_ammo",
    "player_missiles",
    "player_hitpoints",
    "player_special_points",
    "player_goals",
    "player_assists",
    "player_clears",
    "player_steals",
    "player_zaps",
    "player_medic_hits",
    "medic_hits_string",
    "player_shots_fired",
    "player_shots_landed",
    "player_accuracy",
    "player_accuracy_string",
    "missiles_fired",
    "missiles_landed",
    "missile_accuracy_string",
    "nukes_activated",
    "nukes_detonated",
    "nuke_accuracy_string"
};

inline constexpr const char* const kScorecardHeaderElementTypes[] = {
    "user_text",
    "team_name",
    "team_score",
    "user_image",
    "movie"
};

inline constexpr const char* const kPlayerProfileElementTypes[] = {
    "user_text",
    "user_image",
    "player_name",
    "player_role",
    "player_score",
    "player_lives",
    "player_ammo",
    "player_missiles",
    "player_hitpoints",
    "player_special_points",
    "player_profile_picture",
    "elimination_image",
    "team_name",
    "team_score",
    "team_logo",
    "player_medic_hits",
    "medic_hits_string",
    "player_shots_fired",
    "player_shots_landed",
    "player_accuracy",
    "player_accuracy_string",
    "missiles_fired",
    "missiles_landed",
    "missile_accuracy_string",
    "nukes_activated",
    "nukes_detonated",
    "nuke_accuracy_string"
};

inline constexpr const char* const kPlayerHudElementTypes[] = {
    "user_text",
    "user_image",
    "player_hud_downtime_bar",
    "player_hud_border",
    "player_hud_player_events",
    "player_name",
    "player_role",
    "player_profile_picture",
    "team_name",
    "team_score",
    "team_logo",
    "player_score",
    "player_lives",
    "player_ammo",
    "player_missiles",
    "player_hitpoints",
    "player_special_points",
    "player_goals",
    "player_assists",
    "player_clears",
    "player_steals",
    "player_zaps",
    "player_medic_hits",
    "medic_hits_string",
    "player_shots_fired",
    "player_shots_landed",
    "player_accuracy",
    "player_accuracy_string",
    "missiles_fired",
    "missiles_landed",
    "missile_accuracy_string",
    "nukes_activated",
    "nukes_detonated",
    "nuke_accuracy_string"
};

inline constexpr const char* const kTemplateTypes[] = {
    "scorecard_row",
    "scorecard_header_row",
    "player_profile",
    "player_hud"
};

}  // namespace live_renderer

#endif  // LIVE_RENDERER_WINDOWS_UI_EDITOR_CONSTANTS_HPP_

