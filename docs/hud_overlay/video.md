# HUD Overlay Video Generation

`lfdata` renders offline HUD overlay videos (and single-frame test images) from
LF TDF replay files. You can customize layouts with a YAML configuration file or
visually with [`lfdata_ui`](ui.md), then composite the overlay onto base
footage using [`hudmerge`](hud_merge.md).

## Prerequisites

* **FFmpeg**: `ffmpeg` must be installed and available on your `PATH`.
* **Fonts**: Install or place the fonts referenced by your configuration inside
  the `fonts/` directory (default fonts are not bundled in the repository).
* **TDF file**: A `.tdf` replay file for the game you want to render.

## Launcher Scripts

You can run `lfdata` directly, or use the convenience wrappers in the
repository root:

* `create-video.bat`, `create-video.ps1`, `./create-video.sh`: Generate HUD
  videos.
* `create-chapters.bat`, `create-chapters.ps1`: Generate YouTube chapter files.
* `run.bat`, `./run.sh`: General `lfdata` launcher.

## Testing a Single Frame

Rendering a full video takes time. Test your layout and player focus on a single
timestamp first:

```shell
lfdata --input_tdf 4_43_12345678.tdf --video_player CmdrTaco --image-at 50000
```

This saves `image_at_50000.png` (50 seconds into the game) in the current
directory (or the folder specified by `--image-outdir`). You can also inspect
element coordinates and text without rendering an image:

```shell
lfdata --input_tdf 4_43_12345678.tdf --video_player CmdrTaco \
  --video_state_at 50000
```

## Generating a HUD Video

To render the overlay as an MP4 color/alpha pair (recommended):

```shell
lfdata --input_tdf 4_43_12345678.tdf --video_player CmdrTaco \
  --fps 60 --video_out hud.mp4 --alpha_video_out hud-alpha.mp4
```

This creates `hud.mp4` (RGB overlay on a black background) and `hud-alpha.mp4`
(alpha mask).

## Command-Line Arguments

* `--input_tdf <path>`: (Required) Path to the TDF file.
* `--video_player <name>`: Player codename to focus the HUD on. Leave unset for
  an unfocused overview.
* `--config <path>`: Path to a HUD layout YAML configuration file.
* `--fps <int>`: Output video frame rate (overrides config, default `60`).
* `--video_out <path>`: Output video filename. The extension selects the format
  (`.mp4`, `.webm`, or `.mov`).
* `--alpha_video_out <path>`: Optional filename for the separate alpha mask
  video (requires `--video_out`).
* `--video_start_ms <ms>`: Game time in ms to start rendering (default `0`).
* `--video_end_ms <ms>`: Game time in ms to stop rendering (defaults to 10
  seconds after the game ends).
* `--pregame_delay_ms <ms>`: Pregame delay offset in ms before game start.
* `--image-at <ms>`: Render a single PNG frame at the given game time in ms.
* `--image-outdir <dir>`: Output directory for rendered PNGs (default `.`).
* `--video_state_at <ms>`: Print HUD element state at the given game time in ms
  instead of rendering frames.
* `--no_pipe`: Write temporary PNG frames to disk before encoding with FFmpeg
  instead of streaming raw frames over a pipe. Slower, but useful if piping
  fails.
* `--chapters_out <path>`: Write YouTube-formatted chapter timestamps to a text
  file.
* `--render_start_ms <ms>`: Rendered video start trim offset in ms for
  adjusting exported chapters (default `0`).
* `--render_end_ms <ms>`: Optional rendered video end trim offset in ms for
  filtering exported chapters.
* `--no-cache`: Bypass disk caching of replay simulation snapshots.

## Output Video Formats

### MP4 (`--video_out hud.mp4 --alpha_video_out hud-alpha.mp4`)

Recommended format. Produces two fast, widely compatible H.264 files: one for
the RGB overlay and one for the alpha channel. Use [`hudmerge`](hud_merge.md) to
combine them directly onto GoPro footage, or composite them manually in a video
editor:

* **Adobe Premiere Pro**: Place your base footage on `V1`, `hud.mp4` on `V2`,
  and `hud-alpha.mp4` on `V3`. Apply the **Track Matte Key** effect to `V2`,
  set **Matte** to `Video 3`, and set **Composite Using** to `Matte Luma`.

### WebM (`--video_out hud.webm`)

Produces a compact single video with an embedded alpha channel (`VP9` + alpha).
Useful for browser/OBS overlays, though some NLEs do not decode WebM alpha
natively.

### QuickTime (`--video_out hud.mov`)

Generates a ProRes 4444 `.mov` file with an embedded alpha channel. Offers very
high fidelity at the cost of much larger file sizes.

## Configuration File

See `video_config_example.yaml` for a full reference of global settings (`fps`,
`resolution`, `extra_footage_ms`, `animation`, `codec`, `use_pipe`, default
`font`/`size`/`color`/`background_color`) and per-element layout/style blocks
under `elements`.
