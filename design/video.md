# Video generation

Video generation will take one game replay and create a video from its game
state.

The generator will create individual frames for the game which can be saved as
image files and optionally encoded into a video file.

Unless specified otherwise, the generator will create 60 frames per second,
starting with the beginning of the game, until the game is over, plus an 10
seconds after that. These numbers are configurable.

A video can be shown with information specific to one player. In this case,
there will be various UI elements that pertain to this one player.

Since this can be a lengthy process, the code should be multithreaded where
possible.

The process is done in multiple steps:

## Visual element generator

For each frame, the element generator creates a list of UI elements to be
rendered. A UI element includes:

- Element type (text, etc.)
- Element text (if text)
- Element style (font, color, etc.)

Some elements only show up during certain moments and might fade out. Some
elements might animate over time. The alpha value must be provided for each
element.

## Image generator

For each frame, the image generator will take the list of UI elements and create
an image for each frame.

By default, each image has a transparent background, but a solid background
color is configurable.

Each image is saved as a PNG file in the target directory. PNG will have a
suffix with the frame number, always padded with 5 digits.

For example, the very first frame at the beginning of the game has suffix
`00000`. The frame for 100 seconds in for a video with 30 frames per second has
suffix `03000` (100 seconds times 30 frames). The frame for 123434 milliseconds
into the game has suffix `03703`.

## Video file generator

If configured, the video configurator will use `ffmpeg` to encode all PNG files
into a video.

## HUD video merger (`hudmerge`)

The `hudmerge` tool combines a base GoPro video with the color HUD and alpha HUD
videos:

- Scales HUD overlays to match GoPro video resolution when both share the same
  aspect ratio.
- When GoPro and HUD aspect ratios differ (or when `--resolution` is
  specified), uses the target output resolution (defaulting to the HUD
  resolution on aspect mismatch), scales the GoPro video while preserving
  aspect ratio to fill the target frame, and center-crops any horizontal or
  vertical overflow.
- Automatically synchronizes durations to `min(gopro_len, hud_len)`.
- Fades out video and audio in the final 5 seconds.
- Accepts custom `--ffmpeg_parameters` to forward additional arguments or
  override encoder settings for FFmpeg.

## Configuration

The video generation process can be configured with an optional configuration
file. This file is a YAML file.

### General definitions

#### Styling

Several parts of the configuration involve text styling. A text styling is:
Font, style (normal, italics, bold), size, color, background color. Colors are
RGBA.

Also, elements can be generally enabled and disabled.

By default, those are:

- Font: `GoogleSans-Bold`
- Style: normal
- Size: 20
- Color: #ffffffff
- Background color: #00000000
- Fade out time: 2 seconds

The font size is a number that will describe the size irrespective of the image
resolution. A font size of 20 will take up about 1/40 of the image's height.

All text should have a black outline.

#### Positioning

UI elements describe their position through their anchor point in X and Y values
relative to the image. 0.0 is the left-most or top-most point, 1.0 is the
right-most or bottom-most point.

The position includes alignment (left, center, right). The anchor point is
typically the top of the element, and depending on the alignment, the left,
center, or right of the element.

### Main Options

- Video FPS
- Number of milliseconds of footage to add after the game is over
- Main player: The player for whom specific data should be shown
- Image resolution
- Animation function (`linear`, `ease-in-out`, ...). Default is `ease-in-out`.

### UI Element Types

- **Text**: A text, typically on one line.
- **Multi-line text**: Similar to `Text`. By default, up to 3 lines long. Each
  line is independent and does not break into multiple lines. When a new text is
  added, it goes into the first empty line from the top. Each lines has its
  independent timer and fades out after the timer expires. Example:
  - A text is set, "text 1", duration 5 seconds. It shows up on the top line.
  - 3 seconds in: A new text is set, "text 2", duration 8 seconds. It shows up
    in the second line because the first is still full.
  - 6 seconds in: A new text is set, "text 3", duration 1 second. It shows up on
    the top line because it is available again.
  - 8 seconds in: A new text is set, "text 4", duration 1 second. It shows up on
    the top line because it is available.
  - For player events, if all lines are full when a new event arrives, the
    oldest active event (earliest start time) is removed and its slot is used
    for the new event.
- **Downtime bar**: A horizontal bar indicating that the current player is down.
  This is a combination of the images `assets/downtime-full.png` and
  `assets/downtime-empty.png`. Immediately after the player is down, only
  `downtime-full.png` is visible. As time progresses, more of
  `downtime-empty.png` is visible, starting from the left. So as 30% of the
  downtime has progressed, the left 30% of the image is `downtime-empty.png`,
  the remainder is `downtime-full.png`.
- **Counter**: An indicator for a number, with a max counter. This element has
  several components:
  - A circle that is a complete circle the number equals max, and that is
    invisible if the number is 0. The arc begins in the bottom left quadrant.
    The arc indicating less than 20% is red. The arc indicting less than 50% is
    yellow. The remainder is green.
  - An icon in its center.
  - A string to its right indicating the current and the max with a slash, like
    `15/20`. The color uses the same schema as the circle.
  - Optionally, counters can have visual indicators at regular intervals to
    indicate specific values. For example, an indicator "every 20" would add a
    gap in the arc at the 20, 40, 60 marks up to the end.
- **Scoreboard**: Tables with scores of each team, details below.
- **Event scroller**: A list of events that happened up to this point. Whenever
  an event of any type happens, it will be added to the bottom and the scroller
  will smoothly scroll up. The scroller is slightly tilted, like a Star Wars
  scroller, with a configurable tilt (defaults to 10 degrees). The name of a
  player will be shown in their team's color. Do NOT include "miss" events (like
  `(Player) misses`).
- **Team score momentum**: A time-series graph (`team_score_momentum`, disabled
  by default) whose X axis spans from `0` (left) to the scheduled end of the
  game (right). For each X position up to the current game time, a vertical bar
  is drawn from the vertical center pixel: extending upward in Team 1's color
  when Team 1 is ahead, extending downward in Team 2's color when Team 2 is
  ahead, or drawn at the center pixel in gray (`#808080`) when tied. The limit
  (top and bottom edges) is automatically set to the maximum absolute score
  difference reached at any point in the game. Supports `scale` (`linear` or
  `logarithmic`, default `linear`) and `opacity` (default `1.0`).

### UI Element options

All elements are enabled by default but can be disabled in the configuration.

The default position is in X, Y. If specified, the extents are the length and
width as X, Y using the same units.

"Icon" is a PNG file in the `assets` directory.

| Element                                                                             | Element Type    | Default Position | Extents    | Anchor | Icon     | Font size |
| ----------------------------------------------------------------------------------- | --------------- | ---------------- | ---------- | ------ | -------- | --------- |
| Game type                                                                           | Text            | 0.98, 0.96       |            | right  |          | 12        |
| Time: how far into the game, as `MM:SS` (nothing else). Stops when the game is over | Text            | 0.98, 0.22       |            | right  |          | 40        |
| Player name                                                                         | Text            | 0.5, 0.05        |            | center |          | 24        |
| Player role (Just the role name, nothing else)                                      | Text            | 0.5, 0.09        |            | center |          | 16        |
| Player's number of lives                                                            | Counter         | 0.25, 0.92       | 0.05, 0.05 | left   | lives    | 18        |
| Player's number of shots, if applicable                                             | Counter         | 0.35, 0.92       | 0.05, 0.05 | left   | shots    | 18        |
| Player's number of missiles, if applicable                                          | Counter         | 0.45, 0.92       | 0.05, 0.05 | left   | missiles | 18        |
| Player's number of hitpoints, if applicable                                         | Counter         | 0.55, 0.92       | 0.05, 0.05 | left   | shields  | 18        |
| Player's number of special points, if applicable. Special rule: always green        | Counter         | 0.65, 0.92       |            | left   | sp       | 18        |
| Player's score (not Laserball)                                                      | Text            | 0.98, 0.05       |            | right  |          | 36        |
| Scoreboard                                                                          | Scoreboard      | 0.02, 0.3        | 0.4, 0.4   | left   |          | 15        |
| Downtime                                                                            | Downtime bar    | 0.3, 0.14        | 0.4, 0.03  | left   |          | 18        |
| Player events: Events relevant to the current player                                | Multi-line text | 0.5, 0.18        |            | center |          | 18        |
| Important game events: Events that affect the entire game, for example nukes        | Multi-line text | 0.5, 0.3         |            | center |          | 20        |
| All game events                                                                     | Event Scroller  | 0.75, 0.6        | 0.25, 0.25 | left   |          | 16        |
| Date of the game                                                                    | Text            | 0.98, 0.92       |            | right  |          | 18        |
| User defined text 1 (disabled by default)                                           | Text            | 0.1, 0.6         |            | left   |          | 20        |
| User defined text 2 (disabled by default)                                           | Text            | 0.1, 0.7         |            | left   |          | 20        |
| Team Scores (Laserball only)                                                        | Text            | 0.02, 0.2        |            | left   |          | 64        |
| Ball Carrier (Laserball only)                                                       | Text            | 0.16, 0.23       |            | left   |          | 24        |
| Ball Indicator (Laserball only)                                                     | Text            | 0.35, 0.025      |            | center |          | 72        |
| Ball Indicator 2 (Laserball only)                                                   | Text            | 0.65, 0.025      |            | center |          | 72        |
| Team score momentum (disabled by default)                                           | Momentum graph  | 0.3, 0.85        | 0.4, 0.08  | left   |          |           |

Special considerations:

- **Time**:
  - Use the font `advanced_pixel_lcd-7` by default.
  - The timer has two modes, "elapsed" and "remaining" (default is remaining).
    For "elapsed", it will begin to count from 00:00 as the game progresses. For
    "remaining", it will count down the time starting from the regularly
    scheduled game time until 00:00 (it may stop earlier if the game ends prior
    to the scheduled duration). During the last second, the time format will
    switch from `MM:SS` to `SS:ss` (i.e. the last two digits will be 1/100th of
    a second).
- **Missiles** and **hit points**: Visual indicators at every point.
- **Special points**: Visual indicators at the interval depending on the role:
  - **Commander**: Every 20.
  - **Scout** and **Ammo**: Every 15.
  - **Medic**: Every 10.
  - **Heavy**: None.
- **Date of the game**: The date is extracted from the game TDF file. This field
  takes an optional additional parameter, `format`, that specifies how to format
  the date using a Python date formatting string.
- **Team Scores**: This is Laserball only and shows the scores of the teams like
  "1 : 3". Each number will be in the color of the team that it belongs to.
- **Ball Carrier**: This is a ball icon, followed by the name of the player
  currently carrying the ball, in the color of their team.
- **Ball Indicator**: If the focus player currently has the ball, the ball
  indicator is simply the icon of a ball. It will flash at the interval of once
  per second (1 second on, 1 second off).
- **Ball Indicator 2**: Same as ball indicator, but its visibility is the
  opposite of the other ball indicator. That is, if this one is shown, the other
  is not, and vice versa.

## Scoreboard

The scoreboard shows as a table for each team underneath each other. The
scoreboards are ordered by whichever team has the most goals. If the order
changes, the scoreboards animate to change their ordering.

The header text is white and by default uses the font `D Day Stencil`.

Depending on the game format, the scoreboard will show:

### In SM5

- Player (and penalties)
- Player role
- Player score
- Player lives
- Player shots
- Player missiles
- Player special points

Additional stats (not shown by default):

- **Nukes**, as `{nukes detonated}/{nukes activated}` (empty string for roles
  other than Commander)
- **Misl Acc** (Missile Accuracy), as `{missiles landed}/{missiles fired}`
  (empty string for roles other than Heavy and Commander). "Landed" is hitting a
  player or a target. "Fired" is anything that subtracts a missile from the
  player's supply.
- **Accuracy**, as `{shots landed}/{shots fired} ({accuracy}%)` (for example
  `20/80 (25%)`). The number part (`20/80`) is right-aligned and the percentage
  part (`(25%)`) is left-aligned. This is `0/0 (0%)` if no shots were fired.
  "Landed" is anything that hits a target, like a teammate, opponent, or base.
  "Fired" is anything that subtracts a shot from the player's supply.
- **Hit ratio**, as `{times zapping another player}/{times zapped} ({ratio})`.
  The number part (`20/40`) is right-aligned and the ratio part (`(0.50)`) is
  left-aligned. A zap is a single shot fired that hit the target. Only shots
  against opposing players count. Missiles do not count. The ratio is the first
  number divided by the second number, as `N.NN`. If the player was never
  zapped, the ratio is equal to the number another player was zapped. Example:
  `20/40 (0.50)`.
- **Medic hits**, the number of times a medic was tagged. This is a string that
  might display these values:
  - **Enemy medic hits**: How many times the enemy medic was zapped. Increases
    by 2 if the enemy medic was missiled (or 1 if the medic only had 1 life
    left).
  - **Own medic hits**: How many times the own medic was zapped. Increases by 2
    if the own medic was missiled (or 1 if own medic only had 1 life left). This
    is displayed as a negative number, so three own medic hits are "-3".
  - **Enemy medic lives taken by nukes**: Only applies to commanders. This is
    the number of lives that were taken from an enemy medic by nukes. Only
    counts for lives that the enemy medic still had, so if the enemy medic had 5
    lives, a nuke would add 3 to this count. If the enemy medic had 2 lives
    before the nuke, a nuke would add 2 to this count. The final string is
    "{enemy medic hits}/{enemy medic hits through nuke}/{own medic hit}". The
    second and third components are only shown if not 0. Examples:
  - "1/3/-1": 1 enemy medic hit, 3 medic hits through nukes, 1 own medic hit
  - "2/-3": 2 enemy medic hits, 3 own medic hits
  - "0/5": 0 enemy medic hits, 5 medic hits through nukes
- **Nuke cancels**: The number of times the player canceled a nuke by tagging
  the commander. If the player canceled a nuke of their own commander, it will
  be shown as a second, negative number. Note that this second number only
  applies to a player canceling the nuke of the commander of their own team. It
  does NOT apply to a commander getting their own nuke canceled by somebody
  else. Examples:
  - `0`: The player did not cancel any nukes
  - `2`: The player canceled 2 enemy nukes
  - `2/-1`: The player canceled 2 enemy nukes, and 1 of their own commander
  - `0/-1`: The player canceled 1 nuke of their own commander
  - `0`: The player, a commander, did not cancel nukes, but an enemy player
    canceled this player's nuke.

### In Laserball

The order of the scoreboards is by whichever team has the most goals. If it is
the same, then it is by whichever team has the higher combined score.

- Player (and penalties)
- Goals
- Assists
- Steals
- Clears
- Blocks

Additional stats (not shown by default):

- **Accuracy**, as `{shots landed}/{shots fired} ({accuracy}%)` (for example
  `20/80 (25%)`). The number part is right-aligned and the percentage part is
  left-aligned. This is `0/0 (0%)` if no shots were fired. "Landed" is anything
  that hits a target, like a teammate, opponent, or base. "Fired" is anything
  that subtracts a shot from the player's supply.
- **Hit ratio**, as `{times zapping another player}/{times zapped} ({ratio})`.
  The number part is right-aligned and the ratio part is left-aligned. A zap is
  a single shot fired that hit the target. Only shots against opposing players
  count. The ratio is the first number divided by the second number, as `N.NN`.
  If the player was never zapped, the ratio is equal to the number another
  player was zapped. Example: `20/40 (0.50)`.

### Any other format

Columns omitted if the game type does not have them:

- Player (and penalties)
- Player role
- Player score
- Player lives
- Player shots
- Player missiles
- Player special points

### General scoreboard rules

The column with the player name shows the name. If the player has any penalties,
it will show one `assets/penalty.png` per penalty to the right of the name,
offset so that each card overlaps half of the previous card (for example, if the
position is 500 and the width is 40, the first card is at 500, then 520, then
540). There are more than 3 cards, only show 3 cards, and a
`x{number of penalties}` next to the cards.

Ensure that the player column is wide enough to show the longest player name,
plus penalties.

As a last row, there is a sum of each value each column.

The tables will have a semi-transparent, semi-saturated background in the color
of the team. The player rows will use the fully saturated color of the team. If
a player is down, the row's text show in a dimmed color. If a player has no
lives, the row's text will be in gray.

The scoreboard does not have any lines or background color by default, but they
can be enabled separately.

For roles, do not write the text. Instead, use the PNG file in `assets/sm5` with
the role name in lower case.

In case of Laserball, for the player who currently has the ball, animate the
color of the row so that its color pulses between the normal color and white.
Also give the row a semitransparent blue background. Also render the ball (PNG
file in `assets/ball.png`) to the left of the player's name.

A scoreboard has a configurable value regarding its additional stats. The
options are:

- **Never**: Additional stats are never shown
- **After game**: Additional stats are only shown after the game has finished
- **Always**: Additional stats are shown at all times

The default is "After game". When additional stats are not shown, the respective
columns are not shown in the scoreboard either. When additional stats switch
between enabled and disabled states (or vice versa), they smoothly fade in or
out. The fade duration is configurable via `additional_stats_fade_ms`
(defaulting to 1000ms).

## SM5 rules

### Player events

The following player events might be shown. Each event shows up for 3 seconds by
default:

| Message to display                              | Trigger event                                                |
| ----------------------------------------------- | ------------------------------------------------------------ |
| Zapped <player name>                            | Zapped an enemy                                              |
| Zapped by <player name>                         | Zapped by an enemy                                           |
| FRIENDLY zap <player name>                      | Zapped a teammate                                            |
| FRIENDLY zap by <player name>                   | Zapped by a teammate                                         |
| Missiled <player name>                          | Missiled an enemy                                            |
| Missiled by <player name>                       | Missiled by an enemy                                         |
| FRIENDLY missile <player name>                  | Missiled a teammate                                          |
| FRIENDLY missile by <player name>               | Missiled by a teammate                                       |
| Resupplied shots by <ammo name>                 | An ammo resupplied this player                               |
| Resupplied lives by <medic name>                | A medic resupplied this player                               |
| Double-resupply by <ammo name> and <medic name> | Both ammo and medic resupplied this player within a second   |
| Resupplied shots for <player name>              | Focus player (ammo) resupplied another player                |
| Resupplied lives for <player name>              | Focus player (medic) resupplied another player               |
| DOUBLE resupplied shots for <player name>       | Focus player (ammo) and medic resupplied same player in 1s   |
| DOUBLE resupplied lives for <player name>       | Focus player (medic) and ammo resupplied same player in 1s   |
| Shot-boosted by <ammo name>                     | An ammo used their ammo boost and this player received shots |
| Life-boosted by <medic name>                    | A medic used their life boost and this player received lives |
| Received a penalty                              | Focus player receives a penalty                              |
| Zapped base <base name>                         | Player zapped a base, base is not destroyed yet              |
| Missiled base <base name>                       | Player missiled a base                                       |
| Destroyed base <base name>                      | Player destroyed a base, not with a missile                  |

When the focus player is zapping the same base multiple times within 8 seconds,
each zap replaces the previous message instead of creating a new message:

- First zap: "Zapped base <base name>"
- Second zap: "2x Zapped base <base name>" (and increments for further zaps)
- Destroy zap: "Destroyed base <base name>" (if it resulted in destruction)

#### Reset rules

For all zap and missile events against a player, these rules apply:

- If the targeted player was in the "Resettable" state, append ` (Reset)` to the
  message. For example, `Zapped by Player A (Reset)`.
- If this is second zap event against the targeted player within one second and
  the player was already downed by the first event (i.e. out of hit points),
  append ` (Double)` to the message. For example:
  ```
  Zapped by Player A
  Zapped by Player B (Double)
  ```

### Important game events

The following global events will be shown:

| Message to display                 | Trigger event                                                                                                  |
| ---------------------------------- | -------------------------------------------------------------------------------------------------------------- |
| <player name> activates nuke       | A commander is activating a nuke                                                                               |
| <player name> detonates nuke       | A nuke has been activated                                                                                      |
| <player name> nuke canceled        | A commander is down after activating and before detonating a nuke (see SM5 rules for the exact message to use) |
| <player name> eliminated           | A player ran out of lives                                                                                      |
| <medic name> has <lives> lives     | If a medic on either team lose a life, and their current number of lives is greater than 0 and divisible by 5  |
| <commander name> has <nukes> nukes | If a commander just obtained a multiple of 20 special points. "has a nuke" if the commander has 20 points.     |
| Commander <commander> defends nuke against <attacker> | Commander starts a nuke, is zapped by an enemy, puts that attacker down, and detonates the nuke.              |
| <teammate> defends <commander>'s nuke against <attacker> | Commander starts a nuke, is zapped by an enemy, a teammate downs the attacker, and the nuke detonates.         |
| <teammate> prevents <attacker> from stopping <commander>'s nuke | Commander starts a nuke, is zapped by an enemy, attacker's teammate downs attacker via FF, and nuke detonates. |

By default, global events will be shown for 5 seconds. The "activates nuke"
event is shown until the nuke detonates or is canceled.

## Laserball rules

### Player events

The following player events might be shown. Each event shows up for 3 seconds by
default:

| Message to display            | Trigger event                                            |
| ----------------------------- | -------------------------------------------------------- |
| Blocked <player name>         | Blocked (zapped) an enemy                                |
| Blocked by <player name>      | Got blocked (zapped) by an enemy                         |
| Stole ball from <player name> | Stole the ball from an enemy                             |
| Ball stolen by <player name>  | Got the ball stolen by an enemy                          |
| Ball passed by <player name>  | Ball was passed to the player by a teammate              |
| Passed ball to <player name>  | The player passed to ball to a teammate                  |
| SCORED A GOAL                 | The player scored a goal                                 |
| Cleared ball to <player name> | Cleared the ball, which was given to a teammate          |
| Cleared ball by <player name> | A teammate cleared the ball, it was given to this player |
| Received a penalty            | Focus player receives a penalty                          |

### Important game events

The following global events will be shown:

| Message to display          | Trigger event             |
| --------------------------- | ------------------------- |
| ROUND STARTS                | A new round has started   |
| ROUND END                   | The current round is over |
| <player name> scored a goal | A player scored a goal    |

By default, global events will be shown for 5 seconds.
