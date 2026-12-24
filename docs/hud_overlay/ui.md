# HUD Overlay UI (`lfdata_ui`)

`lfdata_ui` is a desktop GUI application for visually arranging, previewing,
and customizing offline HUD overlay layouts, and for launching HUD video
generation.

## Launching the UI

Run `lfdata_ui` in an activated virtual environment, or double-click `ui.bat` on
Windows:

```shell
lfdata_ui
```

The application remembers your window geometry, last opened configuration file,
last loaded TDF file, last loaded MP4 file (and video offset), and last
selected focus player across sessions.

## Menu Bar

The **File** menu provides:

* **Open Configuration File**: Loads an existing HUD layout YAML file.
* **Save Configuration File**: Saves changes to the active configuration file.
* **Save Configuration File As...**: Saves the configuration to a new YAML file.
* **Exit**: Prompts to save unsaved changes (if any) and closes the window.

## Window Layout

The window is organized into four panels:

### 1. Screen Layout (Top Left)

Displays a visual canvas representing the output video frame:

* Fits the renderable frame to the configured output resolution's aspect ratio,
  with the area outside the renderable frame filled in dark gray.
* Each enabled HUD element appears as a labeled bounding box.
* Click an element to select it and load its settings in **UI Element
  Properties**.
* Drag an element's box to reposition its anchor coordinates.
* Drag the bottom-right corner handle of an element to resize its width and
  height extents.

### 2. Rendered Preview (Bottom Left)

Shows an actual rendered HUD frame for the loaded TDF replay:

* Displays the renderable output area centered inside a dark gray surround
  (with at least 8 pixels of dark gray border on every side) so the output
  aspect ratio is clearly visible.
* **Player Focus**: Dropdown to choose which player's perspective and stats are
  rendered (or `None`).
* **Time Slider & Millisecond Input**: Scrubs through the game timeline in
  milliseconds, or enter an exact timestamp in milliseconds in the **Time**
  input field (`Enter` or focus-out). The label also displays the formatted
  `MM:SS` time. Clicking the rendered preview image focuses it so **Left
  Arrow** and **Right Arrow** step backward or forward by one frame (using the
  configured **Video FPS**).
* **Refresh Preview**: Forces an immediate re-render of the current preview
  frame. Previews also refresh automatically after layout or property edits.

### 3. UI Element Properties (Top Right)

Displays editable fields for the currently selected HUD element:

* **Enabled**: Turns the element on or off.
* **Anchor X (0-1) / Anchor Y (0-1)**: Normalized horizontal and vertical
  position within the frame (`0.0` to `1.0`).
* **Width Extent / Height Extent**: Normalized container dimensions.
* **Alignment**: Text/content alignment (`left`, `center`, or `right`).
* **Font Family / Font Size**: Font name (from `fonts/`) and relative font
  size.
* **Tilt (degrees)**: Perspective tilt angle (used by scrolling event logs).
* **Start Time Offset / Start Time (ms)** and **End Time Offset / End Time
  (ms)**: Controls when the element appears relative to `beginning of video`,
  `beginning of game`, or `end of game`.
* **Fade In (ms) / Fade Out (ms)**: Duration of visibility fade transitions.
* **Formatted Text**: Custom text template string (when applicable).

#### Animation Keyframes

Numeric layout properties (`Anchor X`, `Anchor Y`, `Width Extent`, `Height
Extent`, `Font Size`, and `Tilt`) have an animation checkbox. Checking one
opens the embedded **Animation Overview** panel, where you can inspect and edit
keyframe timings, reference points, and interpolation curves over the video
timeline.

#### Element-Specific Sections

* **Scoreboard Options**: Shown when `scoreboard` is selected. Configures
  `Additional Stats` (`never`, `after_game`, or `always`), `Draw Background`,
  `Draw Borders`, and `Fade (ms)`.
* **Hit Border Options**: Shown when `hit_border` is selected. Configures flash
  durations (`Duration (Active HP)`, `Duration (Down)`), `Max Scale`, and tint
  colors (`Tint Zapped (Active)`, `Tint Resupplied`, `Tint Other`, `Tint
  Penalized`).
* **Momentum Options**: Shown when `team_score_momentum` is selected.
  Configures `Scale` (`linear` or `logarithmic`) and `Opacity (0-1)`.

### 4. Global Settings (Bottom Right)

Configures project-wide settings and starts rendering:

* **Load TDF File...**: Opens a file dialog to load a `.tdf` replay file for
  previewing and rendering.
* **Background MP4 (`Load MP4 File...` / `Clear`)**: Optionally loads an MP4
  video file to render behind the HUD in **Rendered Preview** (cropped and
  centered to match the configured output aspect ratio).
* **Video Offset**: Offset in `MM:SS.mmm` (default `00:00.000`) added to the
  preview timeline so frame `0` of the HUD aligns with that position in the
  background video.
* **Video FPS**: Output frame rate (default: `60`).
* **Video Width / Video Height**: Output resolution in pixels (default: `1920`
  x `1080`).
* **Pregame Delay (ms)**: Time before the game starts in the output timeline.
* **UI Elements**: Alphabetical list of all HUD elements. Clicking an entry
  selects it in both **Screen Layout** and **UI Element Properties**.
* **Generate Video...**: Opens a Save dialog to export the full HUD video as
  `.webm`, `.mov`, or `.mp4` using the loaded TDF file, active player focus, and
  current layout configuration.
