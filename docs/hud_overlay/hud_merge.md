# Merging HUD Overlays (`hudmerge`)

`hudmerge` combines a recorded POV video (such as GoPro footage, or two
sequential GoPro clips) with the color HUD video and alpha mask video generated
by [`lfdata`](video.md).

> **Prerequisites:** `ffmpeg` and `ffprobe` must be installed and available on
> your `PATH`.

## Running `hudmerge`

Invoke `hudmerge` directly in your virtual environment, or use the convenience
scripts `merge-hud.bat`, `merge-hud.ps1`, or `./merge-hud.sh`:

```shell
hudmerge gopro.mp4 hud.mp4 hud-alpha.mp4 -o final.mp4
```

## Features

* **Aspect-Ratio-Aware Scaling and Cropping**: When the GoPro base footage
  and HUD overlay share the same aspect ratio, scales the HUD overlay and
  alpha mask using Lanczos resampling to match the base video resolution.
  When their aspect ratios differ (for example, `1920x1080` GoPro footage with
  a `1080x1920` portrait HUD) or when `--resolution` is specified, maintains
  the GoPro aspect ratio by scaling it to fill the target frame and
  center-cropping any overflow.
* **10-bit Preservation**: Automatically detects 10-bit base footage,
  composites the HUD overlay in 10-bit (`yuv420p10`), and selects a 10-bit
  HEVC encoder (`hevc_nvenc` / `libx265`) unless overridden with `--codec`.
* **Automatic Duration Synchronization**: Truncates output to the shorter of
  the base video and HUD overlay durations.
* **Fade-Out**: Smoothly fades both video and audio out at the end of the
  merged clip.
* **Multi-GoPro Concatenation**: Seamlessly concatenates a second sequential
  GoPro clip (`--gopro_2`) in a single FFmpeg pass without separate file
  concatenation.
* **3D LUT Support**: Optionally applies a `.cube` color-correction LUT to the
  base footage during the merge.
* **Hardware Acceleration**: Automatically selects an available GPU encoder
  (`h264_nvenc` for 8-bit, `hevc_nvenc` for 10-bit, or falls back to
  `libx264`/`libx265`), unless overridden with `--codec`.

## Command-Line Arguments

### Positional Arguments

* `gopro`: Path to the primary base GoPro video file.
* `hud`: Path to the HUD color overlay video file.
* `hud_alpha`: Path to the HUD alpha mask video file.

### Optional Arguments

* `--gopro_2`, `--gopro-2 <path>`: Optional path to a second sequential base
  GoPro video file.
* `-o`, `--output <path>`: Output video path (defaults to
  `<gopro_stem>-merged<gopro_ext>`).
* `--start_ms`, `--gopro_start_ms <ms>`: Start offset in milliseconds into the
  base GoPro video to align with the start of the HUD overlay (default: `0`).
* `--hud_start_ms`, `--hud-start-ms <ms>`: Start offset in milliseconds into
  the HUD overlay videos (default: `0`).
* `--duration_ms`, `--duration-ms <ms>`: Maximum output video duration in
  milliseconds.
* `--fade_duration_ms <ms>`: Duration of the ending video/audio fade-out in
  milliseconds (default: `5000`).
* `--crf <int>`: Constant Rate Factor quality setting for encoding (default:
  `18`).
* `--preset <name>`: Encoding speed/compression preset (default: `medium`).
* `--codec <name>`: Explicit FFmpeg video encoder (for example, `h264_nvenc`
  or `libx264`). Defaults to auto-detecting a GPU encoder.
* `--lut`, `--cube <path>`: Path to a 3D LUT (`.cube`) file to apply to the base
  GoPro footage.
* `--ffmpeg_parameters`, `--ffmpeg-parameters <str>`: Additional raw FFmpeg
  arguments appended before the output path.
* `--resolution <WxH>`: Optional output resolution as `WIDTHxHEIGHT` (for
  example, `1080x1920`). Defaults to the GoPro resolution when aspect ratios
  match, or the HUD resolution when they differ.
* `--dry-run`: Prints the generated FFmpeg command without executing it.

## Examples

### Basic Merge

```shell
hudmerge gopro.mp4 hud.mp4 hud-alpha.mp4 -o final.mp4
```

### Aligning GoPro Start Time and Applying a LUT

If `match-audio` reports the game starts at `20240` ms in `gopro.mp4`:

```shell
hudmerge gopro.mp4 hud.mp4 hud-alpha.mp4 \
  --start_ms 20240 --lut arena_lut.cube -o final.mp4
```

### Merging Two Sequential GoPro Clips

```shell
hudmerge gopro_part1.mp4 hud.mp4 hud-alpha.mp4 \
  --gopro_2 gopro_part2.mp4 -o final.mp4
```

### Previewing the FFmpeg Command

```shell
hudmerge gopro.mp4 hud.mp4 hud-alpha.mp4 --dry-run
```
