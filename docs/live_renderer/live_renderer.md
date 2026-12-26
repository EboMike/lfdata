# LF Live Renderer (`live_renderer`)

`live_renderer` is a real-time C++/OpenGL application that connects to an
`lflive` server and renders live scoreboards, game timers, player profiles,
event scrollers, and game messages across one or more windows for livestreams.

## Command-Line Arguments

```shell
live_renderer [options]
```

* `--config <path>`: Path to the global configuration YAML file (default:
  `live_renderer_config.yaml`).
* `--preferences <path>`: Path to the local window preferences YAML file
  (overrides `preferences_file` in global config; default: `preferences.yaml`).
* `--default-profile-picture-url <url>`: Fallback URL used when a player has no
  profile picture (can also be set via `DEFAULT_PROFILE_PICTURE_URL` in `.env`).
* `--lfstats-api-key <key>`: API key for authenticating LFstats requests (can
  also be set via `LFSTATS_API_KEY` in `.env`).
* `--lfstats-test-mode` (or `--lfstats-test`): Load competition and player
  details from local test fixtures instead of live LFstats network requests.
* `--lfstats-test-data-dir <dir>`: Directory containing LFstats test fixtures.
* `--max-frames <n>`: Render at most `n` frames before exiting.

## Main Control Window

When launched, `live_renderer` opens the **LF Live Renderer - Control** window
alongside all configured visualization windows. Closing a visualization window
minimizes it rather than quitting; closing the Control window (or clicking
**Quit**) prompts to exit the program. Window positions, sizes, monitor
assignments, and the selected tournament are persisted automatically in the
local preferences file.

### Menu Bar

* **File > Open configuration**: Prompts for a global configuration YAML path
  (with a **Browse...** button), resets state, and loads the new configuration.
* **File > Settings**: Opens a modal dialog to edit and save:
  * **Server IP / Host** and **Consumer Port** for the `lflive` connection.
  * **UI Configuration File** path (with **Browse...**).
  * **Default Profile Picture URL**.
* **Help > About**: Displays application name, version, and author.

### Controls

* **Connection Status**: Shows live connection state to the `lflive` server.
* **Reconnect**: Reconnects to the `lflive` server and requests a fresh game
  state.
* **Tournament**: Opens the **Tournament Settings** dialog.
* **UI Editor**: Switches the Control window into **UI Editor Mode**.
* **Feeds**: Opens the **Feed Manager** window.
* **Stream Settings**: Opens the **Stream Settings** dialog to configure
  realtime event delay.
* **Stream Control**: Opens the **Stream Control** dialog to select live
  focus players and audio output device.
* **Automations**: Opens the **Automations** dialog to configure delayed
  actions triggered by game start or game end.
* **Color Correction**: Opens the **Color Correction** dialog to add, delete,
  rename, and select color profiles, load or save `.cube` 3D LUT files (stored
  under `colorprofiles/lut_<N>.cube`), and preview the active LUT.
* **Quit**: Opens a confirmation dialog to exit the application.

## Tournament Settings

Click **Tournament** in the Control window to configure the active tournament
and scheduled matches:

* **Tournament**: Dropdown populated from LFstats (displays `Loading...` while
  fetching or `ERROR` on failure). Defaults to **Social** (no tournament
  selected). Selecting a tournament loads player profile pictures, team logos,
  and the tournament schedule.
* **Current match** *(Overridable)*: Displays the chronologically next scheduled
  game without results yet, or `(tournament over)` if all games have results.
  Check **Override** next to the dropdown to manually select a different match
  or `(not set)`.
* **Next match** *(Overridable)*: Displays the game immediately following
  **Current match** in chronological order, or `(no more games)` if none
  follows. Check **Override** next to the dropdown to manually select a
  different match or `(not set)`.

## UI Editor Mode

In UI Editor Mode, only the currently selected visualization window is displayed
at a time (with an orange selection box and bottom-right resize handle so you
can drag to move or resize elements directly in the window). When editing a
template, the template preview window is shown alongside the most recently
edited visualization window, which stays open in read-only mode so live
template changes can be previewed in context without modifying the window.

Pressing `Ctrl+Z` in UI Editor Mode undoes the most recent action (such as
adding, deleting, reordering, dragging/resizing, or editing elements,
properties, windows, or templates). Canvas drags and slider adjustments undo in
a single step, and `Ctrl+Z` continues to edit text while typing inside a text
field or while a dialog modal is open. Saving and exiting resets undo history.

### Top Controls

* **New window**: Opens a modal to create a new visualization window (with its
  own initial scene) with a title and an optional **Enforce Aspect Ratio**
  setting.
* **New scene**: Opens a modal to create a new reusable scene and opens it for
  editing.
* **Previous / Next**: Cycles through configured visualization windows.
* **Add element**: Opens a modal to insert a new render element into the active
  scene or template (filtered to types valid in the current context).
* **New template**: Opens a modal to create a reusable `scorecard_row`,
  `scorecard_header_row`, `player_profile`, or `player_hud` template and opens
  it for editing.
* **Save & Exit** (or **Done with template** while editing a template): Saves
  the UI configuration YAML file and returns to normal mode (or exits template
  editing back to window editing). Closing the Control window in editor mode
  also saves and exits.

### Global Properties, Templates, and Window Properties

* **Global Properties**: Sets the **Default Font** (with a **Select...** font
  picker where supported), **Text Border Alpha** (0.0–1.0, default `1.0`), and
  **Text Border Size** (`Auto` or explicit pixel radius, `0` to disable).
* **Scenes**: Lists all scenes; use the checkbox beside each scene to mark
  whether it is eligible to be shown on the active window (at least one
  eligible scene must remain checked), and click a scene to edit its layout and
  elements in the active preview window.
* **Templates**: Lists all templates; click a template to edit its layout,
  **Template Aspect Ratio** (with presets and custom `W : H` inputs; the
  template fills the preview window with the aspect ratio enforced, and in UI
  windows its size is driven by the container's width when arranged vertically
  or height when arranged horizontally), **Template Padding & Margin**,
  **Border**, **Background**, and template-wide **Shake on Down** (for
  `player_profile` and `scorecard_row`) and **Dim While Down** (for
  `player_profile`).
* **Active Window & Scene**: Displays the active window's ID, title,
  resolution, **Window Scene** dropdown (to choose which scene the window
  displays), editable **Scene Name** and element count for the active scene,
  plus **Enforce Aspect Ratio** with presets (`16:9`, `4:3`,
  `16:10`, `21:9`, `1:1`, `9:16`, `Custom`) and custom `W : H` inputs. When an
  aspect ratio is specified, the window's dimensions are constrained to that
  ratio both in UI Editor Mode and in normal mode.
* **Elements List & Property Inspector**: Lists all elements in the active
  window or template (with children of a `group` element shown underneath the
  group, indented by 2 more spaces). Clicking or navigating to an element with
  the arrow keys selects it, highlights it in the preview, and opens controls to **Move Up**, **Move Down**, **Delete
  Element**, assign its **Parent Group** (when groups exist), and edit properties. Hold `Ctrl` while clicking elements in the
  list to select multiple elements at once: all selected elements are
  highlighted in the preview, dragging any selected element moves all of them
  by the same offset, and entering a value in any input field assigns that
  value to all selected items. When multiple items are selected, a **Group
  Translation** section at the bottom provides **X offset** / **Y offset**
  inputs to shift all selected elements by a relative delta, plus **Distribute
  along X** / **Distribute along Y** buttons to space non-overlapping elements
  evenly between their outermost edges. Configurable properties include
  an optional **Element Name** (used, for example, to reference a `user_image`
  from a `map` element or a `feed` element from a `player_hud` element),
  geometry (`X`, `Y`, `Width`, `Height`, `Z Position`, `Padding`, `Margin`),
  border settings (`Color`, `Thickness`, `Hardness`, `Roundness` drawn between
  margin and padding), **Counter Display** (`Render Mode` dropdown with
  `Number`, `Circle`, or `Ticks` for bounded numeric elements: `player_lives`,
  `player_ammo`, `player_missiles`, `player_hitpoints`,
  `player_special_points`; when `Circle` is selected, a `Label` dropdown chooses
  `center` [current value centered inside the circle instead of the icon],
  `center_logo` [icon centered inside the circle with no numeric text],
  `left_logo` [behaves like `center` with the icon placed to the left of the
  circle], `right_full` [`current/max` to the right of the circle], or
  `right_short` [current value only to the right of the circle]; when `Ticks` is
  selected, configure **Full Image**, **Empty Image**, **Orientation**
  (`horizontal` or `vertical`), **Minimum** (default `0`), **Maximum** (default
  `5`), **Tick Frequency** (default `1`), and **Scale** (default `1.0`)),
  typography/timer settings (including `Alignment`, `Vertical Alignment`
  [`top`, `middle`, `bottom`], **Tint Team Color** for player-context text
  elements, `team_name` / `team_score` (which use `Team Index` like
  `team_scorecard` and expand `{team_name}` / `{team_score}` or custom text
  patterns in team color), circle-mode
  counter logos [turning gray when the player is dead], and `user_text`,
  **Override Text Border Alpha** / **Override Text Border Size**, and an
  information icon button next to **Text Content / Pattern** that opens a
  **Template Arguments** reference window listing all supported
  placeholders, which can be clicked to insert directly into the text field;
  use `\n` in text strings to force a new line, and `<b>...</b>` or `<i>...</i>`
  for bold or italic text),
  image/movie assets (`Fit`, `Zoom` and `Zoom Anchor X` / `Zoom Anchor Y` when
  `Fit` is `crop` [defaulting to `1.0` and `0.5`, `0.5`], `Aliasing`
  [`Trilinear (High Quality)` by default, `Bilinear`, or `Nearest (Pixelated)`
  for image assets and backgrounds], `Opacity`, `Playback Speed`,
  `Tint Team Color`), feed settings (`Feed` dropdown, `Feed container name`,
  `Opacity`, `Fit Mode`, and `Zoom` / `Zoom Anchor X` / `Zoom Anchor Y` when
  `Fit Mode` is `crop`), scorecard/roster `Sort Order` (`Ranking`, `Index`, or
  `By Role`—in SM5, orders players as Commander, Heavy, Scout, Ammo, Medic,
  with ties broken by team roster index), scorecard/roster/`team_logo`
  `Team Index (0-based, -1 for all)`, templates and animations, backgrounds/team
  backgrounds, event scroller `Tilt`, message
  display timing, `game_momentum` (`Max Point Diff`, `Scale` [`Linear` or
  `Logarithmic`], and `Opacity`), `map` (`Map Definition YAML` file path and
  `Map Image Element` dropdown selecting a named `user_image` in the window),
  `player_hud_downtime_bar` (`Render Mode` [`Bar Image` or `Simple Line`],
  `Opacity`, and `Aliasing` for `Bar Image`, available in `player_hud` and
  `scorecard_row` templates), `player_hud` (**Player HUD Template** selecting
  a `player_hud` template and **Player Source** selecting `(None)`, a Stream
  Control focus player such as `Focus Player 1` / `Focus Player 2`, a live feed
  whose attached focus player provides the player context, or a named `feed`
  element in the scene whose currently assigned feed provides the focus
  player), and player down effects (**Shake on Down** for
  all elements with a player context—including `team_scorecard` /
  `game_scorecard` rows, `team_roster` cards, elements inside `scorecard_row`,
  `player_profile`, and `player_hud` templates, and standalone player
  elements—and **Dim While Down** for `player_profile`).

## Feed Manager

Click **Feeds** in the Control window to manage live RTSP/RTMP camera feeds or
looping video files shown in a responsive grid:

* Click **Add new feed** to open **Feed Settings** and enter a **Name**,
  either an **RTSP/RTMP URL** or a local **Video File** path (or pick one using
  **Browse...**; video files play on repeat as a feed, and relative paths like
  `my_video.mp4` or `folder/my_video.mp4` are resolved automatically), an
  optional **Latency (ms)** offset (defaults to `0`), an optional **Focus
  Player** assignment (`No focus player`, `Focus Player 1`, or `Focus Player 2`,
  matching the focus player slots in **Stream Control**), and an optional
  **Color Profile** selector (`None` or any profile configured in **Color
  Correction**, applied live when rendering the feed). The dialog validates
  and previews the stream live.
* Use **Automatic latency** (measures delay directly against the feed's stream
  using the red/green detector) or **Manual latency** (5-second countdown with
  beep and space/button response) inside **Feed Settings** to measure and
  populate **Latency (ms)** for that feed.
* Click any feed cell in the grid to edit its **Name**, **RTSP/RTMP URL**,
  **Video File**, **Latency (ms)**, or **Focus Player**, or click **Remove** to
  delete it.
* Use the container dropdown under a feed's name to assign that feed to one of
  the feed containers configured in the UI layout (or `(None)` to unassign it).
* Use the **Volume** slider underneath each feed to adjust that feed's audio
  playback volume (`0.00` to `1.00`).
* Click **Save/Update Sound Mix** to save the current per-feed volumes as a new
  named sound mix or update an existing sound mix.

Changes are saved to the global configuration YAML file.

## Stream Settings

Click **Stream Settings** in the Control window to delay incoming game events so
the overlay stays synchronized with a delayed video stream:

* **Add realtime delay**: Enables or disables wall-clock event delaying.
* **Stream Latency (ms)**: When **Add realtime delay** is checked, specifies the
  delay in milliseconds relative to the game's start timestamp (`YYYYMMDDHHMMSSmmm`).
  For example, if the game started at `4:23:10 PM` and **Stream Latency** is
  `2000`, an event at offset `5000 ms` is held until `4:23:17 PM`. Live video
  feeds are also buffered in memory and delayed by
  `max(0, Stream Latency - feed Latency)`.

## Stream Control

Click **Stream Control** in the Control window to manage live stream control
settings for the active game:

* **Focus Player 1** / **Focus Player 2**: Dropdowns listing all players
  currently playing in the active game (plus `(None)` to clear a slot),
  assigning the first two focus player slots.
* **Windows**: Lists every configured window. Any window with more than one
  eligible scene provides a dropdown to switch which scene renders in that
  window live. Underneath each window's scene selection, every `feed` element
  in the active scene is shown with a dropdown to choose which feed source is
  displayed in it.
* **Audio** — **Sound Mix**: Dropdown listing saved sound mixes. Selecting a
  mix linearly fades every feed's audio volume to that mix's levels over 1
  second and remembers the selection for the next startup.
* **Audio** — **Output Device**: Dropdown listing `System Default` and all
  available audio playback devices on the host. Selecting a device routes
  mixed feed audio to that device and saves the selection in local
  preferences.
* **Replay** — **Enable Replay**: Checkbox (off by default) to record game
  state changes into a disk-backed replay buffer so earlier moments can be
  replayed.
* **Replay** — **Replay Buffer**: Slider displaying the buffer duration in
  minutes and seconds (up to `15m 00s`), controlling how far back game state
  history is retained.

## Automations

Click **Automations** in the Control window to add, edit, or remove delayed
automation rules:

* **Add Automation**: Appends a new automation rule to the list.
* **Trigger**: Selects **Game start** (triggers when a game begins) or **End
  of game** (triggers when a game completes).
* **Delay (s)**: Number of seconds to wait after the trigger fires before
  running the action (`0.0` runs immediately).
* **Action**: Currently **Set scene**, which switches the selected **Window**
  to the selected **Scene**.
* **Remove**: Deletes that automation rule.
