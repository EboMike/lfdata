# LF Live Renderer

The live renderer is the counterpart to the LF Live parser, as described in
@live_parser.md.

## General functionality

The live renderer is a separate binary written in C++. On startup, it will
connect to a LF Live parser as a consumer by connecting to TCP consumer port.

On startup, the renderer will open one or more windows as set in its
visualization configuration file.

While data is being sent, all windows are being updated with the current data.

All windows remain open, even while there is no active session. A new session or
a new game will reuse the existing windows.

In addition to the windows, there is another window with control elements for
the binary itself, for example to load a different visualization configuration
file.

The renderer will use a GPU if possible.

## Competition-related values

Users can select one competition in the main window. This will determine several
values:

- **Current competition**: The selected competition is the current competition.
- **Current game**: Going through the scheduled games in the selected
  competition in chronological order, the first game that hasn't finished yet
  (no score yet) is the "current game".
- **Next game**: The scheduled game chronoligically immediate after the current
  game is the next game.

## Render Components

The windows will be populated using various elements that each use one of these
components, which themselves might use more components:

### Template

A template is a reusable list of elements. It has a fixed size and contains a
list of elements. The list of possible elements depends on what the template is
used for.

### Text

A text element, which might be formatted using the formatting elements described
in the parser definition (for example `<font color="#00ff00">`), as well as
HTML-style `<b>...</b>` (bold) and `<i>...</i>` (italic) tags. It could also
contain image assets. Literal newline characters and `\n` sequences in text
strings force a new line.

Strings also support placeholders. These are:

- **{game_type}**: The current game type (SM5, Laserball)
- **{center}**: Name of the center (Loveland, Syracuse, etc.)
- **{next_scheduled_game_team_1_name}**: Name of the team that is scheduled to
  play in the next game as team 1. Empty string if there is none.
- **{next_scheduled_game_team_2_name}**: Name of the team that is scheduled to
  play in the next game as team 2. Empty string if there is none.
- **{competition_team_1_name}**: Name of the first team in the current game, if
  the current game is a scheduled competition game.
- **{competition_team_2_name}**: Name of the second team in the current game, if
  the current game is a scheduled competition game.
- **{competition_team_1_short_name}**: Short name of the first team in the
  current scheduled competition game, or empty string if none.
- **{competition_team_2_short_name}**: Short name of the second team in the
  current scheduled competition game, or empty string if none.
- **{competition_team_1_wins}**: Number of matches won by team 1 in the
  competition so far, or empty string if none.
- **{competition_team_1_wins_this_round}**: Number of games won by team 1 in
  the current match so far, or empty string if none.
- **{competition_team_1_losses}**: Number of matches lost by team 1 in the
  competition so far, or empty string if none.
- **{competition_team_2_wins}**: Number of matches won by team 2 in the
  competition so far, or empty string if none.
- **{competition_team_2_wins_this_round}**: Number of games won by team 2 in
  the current match so far, or empty string if none.
- **{competition_team_2_losses}**: Number of matches lost by team 2 in the
  competition so far, or empty string if none.
- **{competition_name}**: Name of the current competition, or empty string if
  none is selected.
- **{current_competition_short_game_name}**: Short game name for the current
  competition game (e.g., `R1 M3 G2`), or empty string if none.
- **{next_scheduled_competition_short_game_name}**: Short game name for the
  next scheduled competition game, or empty string if none.
- **{current_competition_long_game_name}**: Long game name for the current
  competition game (e.g., `R1 M3 G2: Team A vs Team B`), or empty string if
  none.
- **{next_scheduled_competition_long_game_name}**: Long game name for the next
  scheduled competition game, or empty string if none.
- **{current_competition_game_name_no_prefix}**: Game name without the short
  game name prefix for the current competition game (e.g.,
  `Team A vs Team B`), or empty string if none.
- **{next_scheduled_competition_game_name_no_prefix}**: Game name without the
  short game name prefix for the next scheduled competition game (e.g.,
  `Team A vs Team B`), or empty string if none.
- **{team_point_diff}**: Positive score difference between the two teams, or
  empty string if the score difference is 0 (tied) or fewer than two teams
  exist.

Some placeholders exist in the context of a template that involves one player
(player profile, player score row):

- **{player_name}**: The name of the player
- **{player_score}**: The score of the player
- **{player_lives}**: The player's number of lives
- **{player_ammo}**: The player's current number of shots left
- **{player_missiles}**: The player's number of missiles
- **{hitpoints}**: The player's remaining hitpoints (shields)
- **{player_special_points}**: The player's number of special points
- **{player_goals}**: The player's number of goals
- **{player_assists}**: The player's number of assists
- **{player_clears}**: The player's number of clears
- **{player_steals}**: The player's number of steals
- **{player_zaps}**: The player's number of zaps
- **{player_medic_hits}**: The player's number of medic hits
- **{player_shots_fired}**: The player's number of shots fired
- **{player_shots_landed}**: The player's number of shots landed
- **{player_accuracy}**: The player's accuracy
- **{player_missiles_fired}**: The player's number of missiles fired
- **{player_missiles_landed}**: The player's number of missiles landed
- **{player_total_games}**: The player's total number of games played across all
  formats, empty string if unknown
- **{player_total_games_this_format}**: The player's total number of games
  played in this format (SM5/Laserball/etc), empty string if unknown
- **{player_total_games_this_format_center}**: The player's total number of
  games played in this format (SM5/Laserball/etc) at this center, empty string
  if unknown
- **{player_top_center_1}**: Short name (when mapped, otherwise full name) and
  mission count of the center where the player has played the most games, or
  empty string if unknown
- **{player_top_center_2}**: Short name (when mapped, otherwise full name) and
  mission count of the player's second most played center, or empty string if
  fewer than 2 centers
- **{player_top_center_3}**: Short name (when mapped, otherwise full name) and
  mission count of the player's third most played center, or empty string if
  fewer than 3 centers
- **{player_top_sm5_role_1}**: Most played SM5 role and game count (e.g.
  `Commander (300)`), or empty string if unknown
- **{player_top_sm5_role_2}**: Second most played SM5 role and game count, or
  empty string if fewer than 2 SM5 roles played
- **{player_top_sm5_role_3}**: Third most played SM5 role and game count, or
  empty string if fewer than 3 SM5 roles played
- **{player_competition_role_avg_hit_diff}**: Average hit diff across all games
  played by this player in the active tournament in their current SM5 role (or
  across social games when no tournament is set), formatted to two decimal
  places, or empty string if no data
- **{player_competition_role_highest_score}**: Highest score across all games
  matching the same tournament/social and role criteria, or empty string if no
  data

Text elements by default have a black outline around them.

Parameters:

- **Color**: Text color
- **Font size**: The font size. This is a number that will describe the size
  irrespective of the image resolution. A font size of 20 will take up about
  1/40 of the root container's height when it is 800 pixels high (the window
  height for top-level elements, or the template height for elements inside a
  template, so text keeps the same proportions in the template preview and
  inside containers).
- **Alignment**: Horizontal alignment relative to container dimensions. Left,
  center, right.
- **Vertical alignment**: Vertical alignment relative to container dimensions.
  Top, middle, bottom (defaults to middle).
- **Vertical spacing**: Extra spacing between lines. This scales proportionally
  with the window height (relative to an 800-pixel-high window), ensuring line
  spacing scales consistently when a window is resized.

### Image

An image asset, potentially loaded dynamically from a page, or defined in the
editor by pointing to an image on the local file system.

Images with alpha channels are supported.

Parameters:

- **Opacity**: A float value from 0.0 (invisible) to 1.0 (opaque).
- **Image file**: If set, points to a local file with the image data.
- **Fit**: How the image should be sized and positioned within the boundaries of
  the element.
  - **Scale**: Scale to fit within boundaries, keeping aspect ratio.
  - **Crop**: Scale to fill boundaries, keeping aspect ratio.
    - **Zoom**: Zoom factor (>= `1.0`, defaults to `1.0`) applied when `Fit`
      is `crop`, cropping more of the image.
    - **Zoom Anchor X / Y**: Normalized coordinates (`0.0` to `1.0`, defaults
      to `0.5`, `0.5`) specifying the center of the zoom in `crop` mode.
  - **Stretch**: Stretch to fill boundaries, ignoring aspect ratio.
- **Aliasing**: Texture filtering mode when scaling the image.
  - **Trilinear** (`trilinear`, default): Mipmapped trilinear filtering for
    higher-quality downscaling and smooth upscaling.
  - **Bilinear** (`bilinear`): Standard linear filtering without mipmaps.
  - **Nearest** (`nearest`): Nearest-neighbor sampling for crisp pixel art.
- **Tint team color**: Can be used only if the image is in the context of a team
  (for example a team score card). Float value. If >0.0, the image will be
  tinted with the team color (higher value = higher tint).

### Video

A video clip element that will be played repeatedly. Audio is ignored.

Parameters:

- **Opacity**: A float value from 0.0 (invisible) to 1.0 (opaque).
- **Video file**: If set, points to a local file with the video data.
- **Fit**: How the video should be sized and positioned within the boundaries of
  the element.
  - **Scale**: Scale to fit within boundaries, keeping aspect ratio.
  - **Crop**: Scale to fill boundaries, keeping aspect ratio.
    - **Zoom**: Zoom factor (>= `1.0`, defaults to `1.0`) applied when `Fit`
      is `crop`, cropping more of the image.
    - **Zoom Anchor X / Y**: Normalized coordinates (`0.0` to `1.0`, defaults
      to `0.5`, `0.5`) specifying the center of the zoom in `crop` mode.
  - **Stretch**: Stretch to fill boundaries, ignoring aspect ratio.
- **Playback speed**: Multiplier for the playback speed, defaults to 1.0.
- **Tint team color**: Can be used only if the video is in the context of a team
  (for example a team score card). Float value. If >0.0, the video will be
  tinted with the team color (higher value = higher tint).

### Background

This is not a component by itself, but it can be used by other components, such
as lists. It will be rendered immediately underneath the element it is assigned
to.

Parameters:

- **Color**: If set, a simple RGB color.
- **Image**: If set, an image. Has all the parameters of "Image" components.
- **Video**: If set, a video. Has all the parmaters of "Video" components.
- **Opacity**: A float value from 0.0 (invisible) to 1.0 (opaque).
- **Corner radius**: The corner radius of the background. Defaults to 0.0.

### Padding and Margin

Every element has padding and margin. Each one of these has a value for left,
right, up, down:

- **Padding**: Insets around the element's content. Expands the extents of the
  element when rendered. The element's background covers the padding area.
- **Margin**: Insets outside the padding area. Expands the extents of the
  element when rendered. The element's background is not rendered in the margin
  area.

### Lists

A list of elements. This could be a list of players, or a list of scores within
a score card.

Note that this is a superclass and not part of an actual UI layout. A layout
would contain a subclass like "Player list" or "Scorecard element".

Parameters:

- **Orientation**: Horizontal or vertical
- **Sort order**: Order of the elements, depends on subclass.
- **Template**: A template for each element.
- **Header Template**: An optional template for a header.
- **Elements**: All, or a specific one by its 0-based index.
- **Background**: The background for this element.

### Team Scorecard

A team scorecard is a List subclass. Its template is a "scorecard row". Its
header template is a "scorecard header row". Each list element is the score for
one player. The sort order is `ranking`, `index`, or `role` ("By Role"). For
SM5, "By Role" sorts players as Commander, Heavy, Scout, Ammo, Medic, breaking
ties by the player's index within the team roster.

Parameters:

- **Add totals**: Boolean. If enabled, will add a final row, always at the end,
  with the stats of the dummy player for the team.
- **Team index**: If used as a stand-alone element, the 0-based index of the
  team to show the scorecard for (ordered by team ID, or `-1` for all/auto).
- **Scorecard row template**
- **Scorecard header row template**

### Game Scorecards

A list subclass with the elements being team scorecards. Its template is a
"scorecard row". Its header template is a "scorecard header row". Because a game
scorecard is a nested list, it has two background settings: one for the game
scorecard as a whole (behind all teams), and one for each individual team
scorecard.

- **Add totals**: Boolean. If enabled, will add a final row, always at the end,
  with the stats of the dummy player for each team.
- **Sort order**: `ranking` (Team ranking / Player ranking), `index` (Team
  index / Player index), or `role` ("By Role", which keeps teams sorted by
  ranking and sorts each team's players by role).
- **Scorecard row template**
- **Scorecard header row template**
- **Background**: Background for the overall game scorecard.
- **Team background**: Background for each team scorecard within it.

### Team Roster

A list subclass. Its template is a "player profile". Each list element is the
player on one team.

- **Sort order**: `ranking` ("Player ranking"), `index` ("Player index"), or
  `role` ("By Role", sorting SM5 players as Commander, Heavy, Scout, Ammo,
  Medic, breaking ties by team roster index).
- **Player profile Template**

### Player HUD

A top-level element (`player_hud`) that renders a `player_hud` template in the
context of a resolved player:

- **Player HUD Template**: ID of a `player_hud` template.
- **Player Source**: Either a Stream Control focus player slot
  (`focus_player_index`, e.g. Focus Player 1 or Focus Player 2), a configured
  live feed (`feed_name`), or a named `feed` element in the scene
  (`feed_element_name`), which resolves the attached player via the feed's
  `focus_player_index` and Stream Control (following whichever feed source is
  currently displayed by that feed element). If no player resolves, nothing is
  rendered.

### Event scroller

A list of recent event messages. It scrolls up as new events are being added to
the bottom. The scroller is optionally slightly tilted, like a Star Wars
scroller.

Parameters:

- **Tilt**: The tilt amount of the scroller, defaults to 10 degrees.

In addition, it has all parameters of a text element.

### Messages display

A fixed number of text fields, one underneath each other, that can display
messages, for example important game messages.

When a message is issued, it will be shown in the first line from the top that
is not currently showing a line. Once a message is shown, it will be displayed
for a fixed amount of the and then fade out.

Messages have numerical IDs. If a message with the same ID is issued again, it
will replace the existing message, if it is still displayed, and its fade-out
timer reset.

Parameters:

- **Number of lines**: Number of lines to allocate for showing messages
- **Display time**: The number of seconds a message is shown before it fades
  out. Defaults to 4.0.
- **Fadeout time**: The number of seconds it takes for a message to fade out.
  Defaults to 1.0.

## Render elements

Every render elements has a position and a size. These are given in relation to
the size of the parent (like the size of the window they're in).

Every element also has a Z position, an integer. Elements with higher Z order
render on top of elements with a lower one.

These are the possible render elements on the top level:

### User-defined text

A text component with a user-defined text.

Parameters:

- **Text**: The actual text

### Game timer

Displays the game clock. Note that this must be computed and updated by this
binary. The reference point is the length of the game, and the time at which the
beginning of the game was processed and visualized.

Parameters:

- **Timer Mode**: `"remaining"` (default) or `"elapsed"`.
  - `"remaining"`: Counts down from the regularly scheduled game time until
    `00:00` (it may stop earlier if the game ends prior to the scheduled
    duration). During the last second, the format switches from `MM:SS` to
    `SS:ss` (where `ss` is 1/100th of a second).
  - `"elapsed"`: Counts up from `00:00` as the game progresses.

### User-defined image

An image component with a user-defined image.

### Map

A top-level element (`map`) that references a map definition YAML file
(`map_definition_file`) and a named `user_image` element (`map_image_name`).
The map definition YAML file contains a `locations` list, where each location
has a `name` and normalized `x`/`y` coordinates in `[0.0, 1.0]` relative to
the referenced `user_image` element (`(0.0, 0.0)` at top-left, `(1.0, 1.0)`
at bottom-right). An example map definition file is provided at
`configs/maps/example_map.example.yaml`.

### Team Name

A text component (`team_name`, behaving like `user_text` with a team context)
displaying a team's name (preferring the `lfstats` competition team name when
available, falling back to `TeamSnapshot::name`). When `text` is empty, it
defaults to `{team_name}`; custom text patterns also expand `{team_name}` and
global placeholders. Supports `Team Index (0-based, -1 for all)` (`team_index`,
defaulting to the first team when `< 0`, matching `team_scorecard`),
typography, borders, backgrounds, and **Tint Team Color** in team color.

### Team Score

A text component (`team_score`, behaving like `user_text` with a team context)
displaying a team's live score (`TeamSnapshot::score`). When `text` is empty,
it defaults to `{team_score}`; custom text patterns also expand `{team_score}`,
`{team_name}`, and global placeholders. Supports `Team Index (0-based, -1 for
all)` (`team_index`, defaulting to the first team when `< 0`), **Tint Team
Color**, and team-tinted backgrounds and borders. Available at top-level, in
`scorecard_header_row`, `scorecard_row`, `player_profile`, and `player_hud`
contexts.

### Team Logo

An image component displaying a team's logo (loaded from the team's `lfstats`
logo URL, falling back to `image_file` or `assets/ball.png`). Supports `Team
Index (0-based, -1 for all)` (`team_index`, defaulting to the first team when
`< 0`, matching `team_scorecard`), along with image fit, aliasing, opacity, and
team color tinting.

### Team Scorecard

A team scorecard component.

### Game Scorecard

A game scorecard component.

### Team roster

A team roster component.

### Event scroller

An event scroller component.

### Group

A container element (`group`) that supports position, dimensions, background,
border, padding, and margin, and can contain any number of child elements
(`elements`). Child elements' `x` and `y` positions are relative to the `x`
and `y` of the group they belong to.

## Render elements within templates

These elements are only available within certain templates:

### Player name

A text component with the name of the player.

### Player role

A text component with an image asset showing the role of the player.

### Game momentum

A time-series graph (`game_momentum`) whose X axis spans from `0` (left) to the
scheduled end of the game (right). For each X position up to the current elapsed
game time, a solid vertical bar is drawn that always includes the vertical
center pixel (`[mid_y - 0.5, mid_y + 0.5]`): extending upward in Team 1's color
when Team 1 is ahead, extending downward in Team 2's color when Team 2 is ahead,
or drawn at the center pixel in gray (`#808080`) when tied. Bar alpha is scaled
by `opacity`.

Parameters:

- **Max point diff** (`momentum_max_diff`, default `30000`): Score difference
  that reaches the top or bottom edge of the graph.
- **Scale** (`momentum_scale`, default `linear`): `linear` or `logarithmic`.

### Player score

A text component with the player's current score.

### Player lives

A bounded numeric element with the player's current lives. Supports `render_mode`
(`number` or `circle`).

### Player ammo

A bounded numeric element with the player's current ammo. Supports `render_mode`
(`number` or `circle`).

### Player missiles

A bounded numeric element with the player's current missiles. Supports
`render_mode` (`number` or `circle`).

### Player hitpoints

A bounded numeric element with the player's current hitpoints (shields).
Supports `render_mode` (`number` or `circle`). Nothing is shown for players
whose role cannot have more than 1 hitpoint (anyone other than Commander and
Heavy).

### Player special points

A bounded numeric element with the player's current special points. Supports
`render_mode` (`number` or `circle`).

In `number` mode, bounded numeric elements render as plain numbers. In `circle`
mode, they render like `lfdata` counters: an arc starting in the bottom-left
quadrant (invisible at 0, complete circle at max) with role-based maximums and
interval gaps (1 for missiles/hitpoints; 20 Commander, 15 Scout/Ammo, 10 Medic,
none Heavy for special points), using the `lfdata` color schema (red < 20%,
yellow < 50%, green >= 50%; always green for special points), or gray
(`#808080`) on the arc, icon, and text when the player is dead (out of lives
or state `4`). While the player is alive, any circle-mode icon (`center_logo`,
`left_logo`, `right_full`, `right_short`) is also tinted in the player's team
color according to the element's `text_tint_team_color` / `tint_team_color`
setting. The `label` property controls how the number is rendered in
`circle` mode:

- `center`: Renders only the current value centered inside the circle instead of
  the icon, automatically sized to fit inside the circle without touching it.
- `center_logo`: Renders only the centered icon inside the circle without any
  numeric text.
- `left_logo`: Behaves like `center` (current value centered inside the
  circle), but places the icon to the left of the circle.
- `right_full` (default): Renders the centered icon inside the circle and
  `current/max` text to the right of the circle.
- `right_short`: Renders the centered icon inside the circle and only the
  current value to the right of the circle.

In `ticks` mode, bounded numeric elements render `(maximum - minimum) /
tick_frequency` image ticks in a horizontal or vertical line:

- `tick_full_image` / `tick_empty_image`: Image assets for filled and empty
  ticks. Tick `i` is rendered as full when `value >= minimum + (i + 1) *
  tick_frequency`.
- `orientation`: `horizontal` or `vertical`.
- `minimum` / `maximum`: Numeric bounds (default `0` and `5`).
- `tick_frequency`: Value step per tick (default `1`).
- `tick_scale`: Scale multiplier for tick image size (default `1.0`).

### Player profile picture

An image component with an image of the player, loaded from the lfstats page.

### Eliminiation image

An image that is shown if player is eliminated (out of lives).

### Team Name

A text component (`team_name`) displaying the team's name (`{team_name}` or a
custom `user_text` pattern) with a team context (so **Tint Team Color**,
background tint, and border tint use the team color).

### Team Score

A text component (`team_score`, behaving like `user_text` with a team context)
displaying a team's live score (`TeamSnapshot::score`). When `text` is empty,
it defaults to `{team_score}`; custom text patterns also expand `{team_score}`,
`{team_name}`, and global placeholders. Supports `Team Index (0-based, -1 for
all)` (`team_index`, defaulting to the first team when `< 0`), **Tint Team
Color**, and team-tinted backgrounds and borders. Available at top-level, in
`scorecard_header_row`, `scorecard_row`, `player_profile`, and `player_hud`
contexts.

### Team Logo

An image component with a team logo, loaded from the lfstats page.

## Important game messages

A "messages display" component that shows all important game messages.

## Tmeplates

Template define a collection of render elements to be used in lists.

### Scorecard row

Render elements used for within a score card. It may contain the following
elements:

- User-defined text (`user_text`, in the context of the row's player and team)
- User-defined image (`user_image`, in the context of the row's player and team)
- Player name
- Player role
- Player profile picture
- Team logo
- Player score
- Player lives
- Player ammo
- Player missiles
- Player hitpoints
- Player special points
- Player goals
- Player assists
- Player clears
- Player steals
- Player zaps
- Player medic hits (`player_medic_hits`, `medic_hits_string`)
- Player shots fired
- Player shots landed
- Player accuracy
- Nukes activated
- Nukes detonated
- Nuke accuracy string (shown as "nukes detonated/nukes activated", for
  example "2/3". Empty string for any role other than Commander.)
- Player accuracy string (shown as "shots landed/shots fired (accuracy)", for
  example "30/60 (50%)". Empty string if no shots fired.)
- Missiles fired
- Missiles landed
- Missile accuracy string (shown as "missiles landed/missiles landed", for
  example "3/5". Empty string if player role has no missiles, otherwise always
  shown, even "0/0").

Note that the content of a scorecard row is generally rendered in the color of
the team.

If the given player is out of lives, it is rendered in gray.

If the give player is down ("down" or "resettable"), it is rendered in a darker
tone.

If the given player has rapid fire, the text is rendered with a repeated
gradient moving right that brightens the text itself (without affecting
surrounding pixels).

### Scorecard header row

Render element used for within a score card. It may contain text and image
assets.

Note that the content of a scorecard header row is generally rendered in the
color of the team.

### Player profile

Render elements used for a player profile. It may contain the following
elements:

- Player name
- Player role
- Player profile picture
- Player score
- Player lives
- Player ammo
- Player missiles
- Player hitpoints
- Player special points
- Player profile picture
- Team logo
- Player medic hits (`player_medic_hits`, `medic_hits_string`)
- Player shots fired
- Player shots landed
- Player accuracy
- Nukes activated
- Nukes detonated
- Nuke accuracy string (shown as "nukes detonated/nukes activated", for
  example "2/3". Empty string for any role other than Commander.)
- Player accuracy string (shown as "shots landed/shots fired (accuracy)", for
  example "30/60 (50%)". Empty string if no shots fired.)
- Missiles fired
- Missiles landed
- Missile accuracy string (shown as "missiles landed/missiles landed", for
  example "3/5". Empty string if player role has no missiles, otherwise always
  shown, even "0/0").
- Elimination image

### Player HUD

Render elements used for a player's HUD overlay (`player_hud` template type,
default 16:9 aspect ratio), evaluated in the context of a single player:

- `player_hud_downtime_bar`: Horizontal downtime progress bar (available in
  `player_hud` and `scorecard_row` templates) whenever the player is down
  (`state` 2 or 3 — including when `down_by_resupply` is true — alive, and
  within `downtime_duration_ms` from `downtime_start_ms`). Supports two `render_mode`
  options:
  - `bar_image` (default): Renders `assets/downtime-empty.png` on the left
    (elapsed fraction `[0, progress]`) and `assets/downtime-full.png` on the
    right (`[progress, 1]`).
  - `simple_line`: Renders a solid horizontal line filling the element extents,
    with a yellow left half and red right half, shrinking from left to right
    as `progress` advances so only the rightmost red portion remains near the
    end.
- Player and team elements (same behavior as in `scorecard_row` /
  `player_profile`): `user_text`, `user_image`, `player_name`, `player_role`,
  `player_profile_picture`, `team_name`, `team_score`, `team_logo`,
  `player_score`, `player_lives`, `player_ammo`, `player_missiles`,
  `player_hitpoints`, `player_special_points`, `player_goals`, `player_assists`,
  `player_clears`, `player_steals`, `player_zaps`, `player_medic_hits`,
  `medic_hits_string`, `player_shots_fired`, `player_shots_landed`,
  `player_accuracy`, `player_accuracy_string`, `missiles_fired`,
  `missiles_landed`, `missile_accuracy_string`, `nukes_activated`,
  `nukes_detonated`, and `nuke_accuracy_string`.

## Effect controls

Depending on the context, UI elements have various properties to determine their
rendering behavior.

### General definitions

Various elements may have these controls:

- **Shake**: Defines a random translation in X and Y for a certain of time. A
  shake is controlled via duration and strength. Duration is the number of
  seconds the effect will last. Strength is the maximum amount the element could
  be translated randomly in X or Y (positively or negatively). As the effect
  progresses, the strength will be reduced. By the time the number of seconds
  given in "duration" has elapsed, the maximum strength would be 0.

### Player-context effects

All elements with a player context support **Shake on down**, including:

- Standalone player elements (`player_name`, `player_profile_picture`, etc.)
- `team_scorecard` / `game_scorecard` elements (shakes the entire row of any
  player who is down)
- `team_roster` elements (shakes the entire profile card of any player who is
  down)
- `scorecard_row` and `player_profile` templates and the individual elements
  within them (hierarchical: template/container shake combines with per-element
  shake)

- **Shake on down**: How much this element (or player row/card) will shake if
  the player is down (out of hit points, or missiled, or nuked, or zapped in a
  role without hit points; does not play when the player is down due to being
  resupplied).
- **Dim while down**: A number between 0.0 and 1.0 that indicates by how much
  the profile will be made darker while the player is down (`player_profile`
  templates and elements within them).

## UI configuration file

The UI configuration YAML file has the following parts:

### Templates

A list of template definitions. For each one:

- Template ID (numerical primary key)
- Template name (Display name)
- Template type (scorecard row, player profile, etc.)
- Template aspect ratio (`[width, height]` ratio; in the template editor, the
  template fills the preview window with this aspect ratio enforced, and
  element coordinates span `[0, 1]` in both axes. In UI windows, vertical
  containers use the container width and compute height from the aspect ratio,
  while horizontal containers use the container height and compute width from the
  aspect ratio)
- Margin, padding, border, and background (same box model as UI elements)
- List of render elements

### Scenes

A list of UI scene definitions. Each scene is a reusable UI layout that can be
shown by a window (and switched or transitioned between). For each one:

- Scene ID (numerical primary key)
- Scene name (Display name)
- List of render elements (elements with matching non-empty `name` across two
  scenes are matched and interpolated during scene transitions)

### Windows

A list of windows to render. For each one:

- Window ID (numerical primary key)
- Window title
- Window position and size in pixels
- Window aspect ratio (optional `[width, height]` ratio; when specified, window
  dimensions are enforced to match this ratio in both UI editor mode and normal
  mode)
- Preferred monitor ID, if available (depends on the host OS, and whether
  physical devices have permanent IDs)
- Scene ID (`scene_id` referencing a scene in `scenes`; legacy configs with
  `elements` directly on a window are migrated to a dedicated scene on load)
- Eligible scene IDs (`eligible_scene_ids` list of scene IDs eligible to be
  shown on this window; defaults to `[scene_id]` if omitted, and always
  contains `scene_id`)

### Automations

A list of automation rules (`automations` in `UIConfig`) evaluated by
`AutomationEngine` against `GameStateSnapshot` lifecycle transitions (skipped
while UI Editor mode is active):

- `id`: Numerical identifier
- `trigger`: `"game_start"` (fires once per `game_session_id` / session start)
  or `"end_of_game"` (fires once when `game_over` becomes true for the session)
- `delay_seconds`: Non-negative delay in seconds after the trigger fires before
  executing the action
- `action`: Currently `"set_scene"` (switches `window_id` to `scene_id` via
  `WindowManager::SwitchWindowScene()`)
- `window_id` / `scene_id`: Target window and scene IDs

## Main configuration file

The global configuration YAML file has these settings:

- IP address and port to connect as a consumer of live LF data
- The UI configuration file to use
- Default profile picture fallback URL to use if a player has no picture

## Command line options

- **--config**: Path to global configuration YAML file.
- **--preferences**: Path to local preferences YAML file (persists window
  positions/monitors and the currently selected tournament slug).
- **--default-profile-picture-url**: Default fallback URL for player profile
  pictures. Can also be set via `DEFAULT_PROFILE_PICTURE_URL` in a local `.env`
  file.
- **--lfstats-api-key**: API key to authenticate requests against LFstats. Can
  also be configured via the `LFSTATS_API_KEY` setting in a local `.env` file.
- **--lfstats-test-mode** (or **--lfstats-test**): Run in LFstats test mode,
  using local fixture data instead of live network services.
- **--lfstats-test-data-dir**: Directory path containing LFstats test fixtures.
- **--max-frames**: Maximum number of frames to render before exiting.

## Main control window

The main control window has a connection status indicator on top.

Underneath, it has buttons with the following options:

- **Reconnect**: Reconnect to the lflive data server if the connection is lost.
  If there is an active connection, it will reload the connection, which should
  cause the server to resend the current game state.
- **Tournament**: Opens the tournament settings dialog, described below.
- **UI Editor**: Begins the UI editor mode, described below.
- **Feeds**: Opens a window with the feed manager, described below.
- **Stream Settings**: Opens a dialog with `Add realtime delay` (checkbox) and
  `Stream Latency` (ms). When enabled, incoming protocol events are delayed
  until `game_start_wall_time_ms + event_offset_ms + stream_latency_ms`, and
  live feeds are buffered in memory and delayed by
  `max(0, stream_latency_ms - feed_latency_ms)`.
- **Stream Control**: Opens a dialog with live stream control settings.
  Currently exposes **Focus Player 1** and **Focus Player 2** dropdowns
  populated with the names of all non-dummy players currently in the game,
  assigning the first two slots of the global focus player list in
  `GameStateSnapshot` (`focus_player_ids`, which supports any number of focus
  players and resets when a session is cleared or reset).
  `MainControlWindow::GetFocusPlayerSlotOptions()` defines the focus player
  slots shared with Feed Settings, and `MainControlWindow::GetFocusPlayer()`
  resolves the `PlayerSnapshot` for a given slot index. Below focus players, a
  **Windows** section lists every configured window; whenever a window has more
  than one eligible scene (`WindowConfig::eligible_scene_ids`), a scene dropdown
  allows live switching of that window's rendered scene via
  `WindowManager::SwitchWindowScene()`. Underneath the scene selection for each
  window, every `feed` element in that window's active scene is listed with a
  dropdown to select which configured feed source (`ElementConfig::feed_name`)
  is displayed in it. Below that, an **Audio** section provides a
  **Sound Mix** dropdown (selecting a saved `SoundMixConfig` fades every feed's
  volume linearly over 1 second via `AudioMixer::FadeStreamVolume()`, and is
  persisted in `LocalPreferences::selected_sound_mix_name` to be restored on
  startup) and an
  **Output Device** dropdown
  (`"System Default"` or any enumerated host audio playback device) backed by
  `IAudioOutput` / `SdlAudioOutput` and persisted in
  `LocalPreferences::audio_output_device`.
- **Automations**: Opens the **Automations** editor modal to add, edit, and
  remove delayed automation rules (persisted in `UIConfig::automations`).
- **Automations**: Opens a modal dialog to configure delayed actions triggered by
  game start or game end.
- **Color Correction**: Opens a modal dialog to manage `GlobalConfig::color_profiles`
  (`id`, `name`), select the active profile, load/save Adobe `.cube` 3D LUT
  files (persisted under `colorprofiles/lut_<N>.cube`), and visualize the active
  `Lut3D` strip preview.
- **Quit**: Terminate the program, with a confirmation dialog.

The main window also has a menu:

- **File**:
  - **Open configuration**: Opens a new global configuration file. After doing
    that, will reset the entire program state.
  - **Settings**: Opens modal dialog with global settings, with "Save" and
    "Cancel" buttons. Will update the configuration file on "Save".
- **Help**:
  - **About**: A modal dialog with the application name, version, and author.

The main control window, and its dialogs, can show data that is dynamically
loaded. While data is being populated for a control element, the element should
be disabled, and if it has text, it should display "Loading...". If data could
not be loaded (for example, the server is unreachable), the element should
remain disabled and say "ERROR".

Selecting a tournament in the Tournament Settings dialog automatically loads the
competition details and updates player metadata (such as profile picture URLs
matched by player entity ID) in the live state store. If a player does not have
a picture URL in the competition data, the configured default profile picture
URL is used.

## Feed Manager

The feed manager allows for adding and removing any number of live feeds.
Currently, RTSP feeds, RTMP feeds, and looping local video files are
supported.

The manager is a grid that shows all feeds. Underneath the grid are the "Add new
feed" and "Save/Update Sound Mix" buttons (saving or updating a named
`SoundMixConfig` with each feed's current volume in `GlobalConfig::sound_mixes`).
The number of columns in the grid depends on the window size. Each
column should be at least 320 pixels wide.

Each cell in the grid is a live rendering of the feed, the name of the feed
near the bottom (horizontally centered), a dropdown below the name listing
all configured feed containers, and a volume slider (`0.00`–`1.00`) controlling
that feed's live volume (`FeedConfig::volume` / `AudioMixer::SetStreamVolume()`).
Selecting a container in the dropdown assigns
that feed to the corresponding feed container element(s) in the UI config.

Feed connections are opened on startup and maintained continuously (with
automatic reconnect on disconnect or error), even when the Feed Manager window
is closed, so any feed is immediately ready when assigned to a container.

When a live feed (RTSP, RTMP, or looping video file) contains an audio track,
`RtspFeedReader` probes its presence and decodes the audio stream alongside
video into canonical 48 kHz stereo 32-bit float PCM samples. `DelayedFeedBuffer` delays audio chunks by the same
effective feed delay as video frames, and `FeedStreamManager` routes decoded
audio into `AudioMixer`, which supports per-stream volume/mute controls, master
volume/mute, and mixing into a single clamped output stream. `IAudioOutput` (with `SdlAudioOutput` for host playback and
`NullAudioOutput` for headless tests) outputs the mixed stream to the selected
host audio device.

Clicking on "Add new feed" opens a dialog to add a feed. The dialog has a "Name"
edit field, a text field for the RTSP/RTMP URL or video file path (with a
"Browse..." button to pick a local video file, which plays on repeat; relative
video paths such as `my_video.mp4` or `folder/my_video.mp4` are expanded
relative to the global config directory or caller directory and normalized back
to config-relative paths on save via `ConfigSerializer`), a
"Latency (ms)" text field (defaulting to `0`), and a "Focus Player" dropdown
listing "No focus player" (`-1`) plus every focus player slot available in
Stream Control (currently "Focus Player 1" and "Focus Player 2", stored by
0-based `focus_player_index` in `FeedConfig`). Underneath the latency field are
two buttons, "Automatic latency" and "Manual latency", which launch the existing
automatic or manual latency measurement flow to determine and update the feed's
latency setting. `FeedStreamManager::GetAttachedPlayer()` looks up the stream's
configured `focus_player_index` and resolves the corresponding `PlayerSnapshot`
through Stream Control. A "Color Profile" dropdown lists "None" (`-1`) plus
all configured `GlobalConfig::color_profiles` (stored by `color_profile_id` in
`FeedConfig`); when selected, its `Lut3D` is applied to decoded feed RGBA
frames in `FeedManagerWindow` and `WindowManager::RenderFeedQuad`. There are
"OK" and "Cancel" buttons at the bottom.

The dialog will validate the URL and connect after the URL has been entered, and
show an error text underneath the text field if the URL is invalid.

Clicking on a feed in the grid in the feed manager brings up an edit dialog that
is identical to the "add new feed" dialog (plus a "Remove" button).

## Feed Latency Measurement

Inside **Feed Settings** (under **Feeds**), clicking **Automatic latency** or
**Manual latency** opens the latency measurement window:

### Manual

The latency meter is a separate window that counts down from 5 to 0, in seconds.
During this duration, it will show the respective number in the window, filling
almost the entire screen. On the bottom, there is text: "On 0, press space or
click the button".

When the timer hits 0, it will play a 0.2 seconds long beep at 1000Hz.

After the user presses the space bar, the screen will show the number of
milliseconds that have passed between the counter reaching 0 and the user
pressing space, and the latency setting will be updated to this value.

Nothing else will happen after this point and the window can be closed.

### Automatic

The window shows a text field to enter an RTMP IP address (with an example
`rtmp://127.0.0.1:1935/live/gopro` underneath), and a button that says "Go".

After pressing Go, the screen will the split into two halves:

The top part shows a red background, and a text says "Point camera to the red
background and keep it there". Underneath that will be countdown timer.

The bottom part will show the feed obtained from the RTMP IP.

Once it is detected that the RTMP feed is seeing the red background (i.e. the
majority of pixels are of a red shade similar to the one in the top image), the
countdown will count down from 3 to 0. On 0, the background will change to
green.

The code will measure the time it took from when the top screen turned green
until the green was detected in the RTMP feed. This is the latency.

Once detected, the screen will now show the millisecond latency, and the latency
setting will be updated to this value.

Nothing else will happen after this point and the window can be closed.

## Tournament Settings

This dialog shows a few options.

Note that some of them are marked "Overridable". This means that these options
are automatically determined and their setting cannot be changed, but there is a
checkbox next to them labeled "Override". If checked, it allows the user to
change the setting.

- **Tournament**: A dropdown with all tournaments. Shows the currently
  tournament. There is also the option "Social", which implies that no
  tournament is selected. This is the default if no tournament had been
  previously selected.
- **Current match**: (Overridable) A dropdown showing the game that is currently
  being played. This is chronologically the next game in the tournament schedule
  that doesn't have results yet. If all games have results, the displayed value
  is "(tournament over)", and its value is the same as "not set".
- **Next match**: (Overridable) A dropdown showing the game that chronologically
  immediately follows the one set in "Current match". If there is no game after
  the one in "Current match", the displayed value is "(no more games)", and its
  value is the same as "not set".

## UI Editor Mode

While in UI editor mode, the main control window will be replaced by the UI
editor control window.

In this mode, only one UI window is shown at a time.

It has the following buttons:

- **New window**: Creates a new window (and an initial scene for it). Opens a
  modal dialog to ask for the name of the window title.
- **New scene**: Creates a new scene. Opens a modal dialog to ask for the scene
  name.
- **Next**: Cycles to the next window to be the one visible.
- **Previous**: Cycles to the previous window to be the one visible.
- **Add element**: Adds a new render element to the active scene or template.
- **New template**: Creates a new template. Opens a modal dialog to ask for the
  template name, and a dropbox with possible template types.
- **Save & Exit**: Saves all changes and goes back to the main view. Closing the
  UI editor window is equivalent to clicking "Save & Exit".

There is also a list box with all scenes (clicking one selects it for editing in
the active preview window, and each row includes a checkbox indicating whether
that scene is eligible to be shown on the currently active window — at least one
eligible scene must remain checked) and a list box with all templates. Clicking on a
template will hide all windows and only show that template so it can be edited.
While editing templates, the following buttons are disabled: "New window", "New
scene", "next", "previous", "new template". "Save & Exit" will change to "Done
with template".

There is also a list box with all elements in the current window. Clicking or
navigating to an element with the arrow keys selects it, highlights it in the
window, and shows all its properties for editing. Children of a `group` element
are listed underneath the group,
indented by 2 more spaces per nesting level, and can be added to a group or
moved between groups via **Parent Group**. Holding `Ctrl` while clicking elements in the list toggles
multi-selection: all selected elements are highlighted in the preview window,
dragging any selected element moves all selected elements by the same offset,
and entering a value in any property input field assigns that value to all
selected elements. Multi-selection also reveals a **Group Translation** section
at the bottom of the inspector with **X offset** / **Y offset** inputs (added to
every selected element's position) and **Distribute along X** / **Distribute
along Y** buttons (spacing non-overlapping elements evenly between the outermost
selected edges).

For the active window (and optionally when creating a new window), the editor
also provides an **Enforce Aspect Ratio** option with common presets (such as
`16:9`, `4:3`, `16:10`, `21:9`, `1:1`, `9:16`) and custom width:height values.
When specified, the window's dimensions are enforced to maintain that aspect
ratio both during editing and in normal rendering mode.

UI Editor Mode also maintains an undo stack (up to 100 actions) covering
window creation, template creation, aspect ratio updates, global/window/
template/element property edits, adding/deleting/reordering elements, and canvas
drag/resize operations (coalesced per drag). Pressing `Ctrl+Z` (when no modal
dialog is open and text input is not active in the Control window) undoes the
most recent action and restores the prior configuration and active window/
template/element selection. Undo history resets when entering UI Editor Mode,
opening a new configuration, or saving and exiting.

## General code requirements

The renderer updates multiple windows with many graphical elements in realtime,
so it must be very efficient. The render threads can never block on I/O
operations.

Any elements that do not change should cache as much of their intermediate
states and objects as possible.

Remote images fetched from LFstats (player profile pictures and team logos) are
cached on disk under `<caller_dir>/cache/` (relative to the directory where the
launch script is executed, or `cache/` in the current working directory when
launched directly), organized into `player_images/` and `team_logos/`
subdirectories. Cached images are treated as immutable with no TTL and are
reused across runs without re-fetching.

- Every update to the live renderer must increase the version number in
  src/live_renderer/version.hpp to verify that a new executable was built.

## Game State Replay Buffer

When **Enable Replay** is enabled in **Stream Control** (`replay_enabled` in
`GlobalConfig`, off by default), `ReplayStore` records each `GameStateSnapshot`
change (detected via `snapshot.version`) as a binary-serialized record in
rotating chunk files on disk (`replay_buffer/replay_chunk_<id>.bin`). An
in-memory index maps monotonic timestamps to chunk offsets for `O(log N)`
seeking to any earlier moment and sequential replay playback, while expired
chunks older than **Replay Buffer** (`replay_buffer_seconds`, up to 900 s / 15
minutes) are pruned by deleting whole chunk files.
