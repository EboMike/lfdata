# Audio Matcher

`match-audio` and `tune-audio` locate reference sound effects (such as the
game start siren or pre-game start-sound samples) in video or audio recordings
to pinpoint when a game starts. This helps align POV footage (such as GoPro
recordings) with TDF replay timelines.

> **Prerequisites:** `ffmpeg` must be installed and available on your `PATH`,
> and the package should be installed with video dependencies
> (`pip install -e .[video]`).

## Running Audio Matching (`match-audio`)

### Launcher Scripts and CLI

Convenience wrapper scripts are available in the repository root:

* **PowerShell (Windows)**:
  ```powershell
  .\match-audio.ps1 <video_path> [reference_wav] [options]
  ```
* **Command Prompt (Windows)**:
  ```cmd
  match-audio.bat <video_path> [reference_wav] [options]
  ```
* **Bash (Linux / macOS / WSL)**:
  ```bash
  ./match-audio.sh <video_path> [reference_wav] [options]
  ```

When installed in an activated virtual environment, you can invoke `match-audio`
directly or via Python:

```bash
match-audio <video_or_audio> --config <config_yaml> [options]
match-audio <video_or_audio> <reference_wav> [options]
python -m lfdata.video.audio_matcher <video_or_audio> --config <config_yaml>
```

At least one of `reference`, `--config`, or `--start-sounds-dir` must be
provided.

### Command-Line Arguments

| Argument | Default | Description |
|---|---|---|
| `video` | Required | Target video or audio file to analyze. |
| `reference` | `None` | Reference WAV file (optional with `--config`). |
| `--config <path>` | `None` | Path to a YAML sound definition file. |
| `--start-sounds-dir <path>` | `None` | Directory of pre-game start samples. |
| `--threshold <float>` | Config / `0.2` | Min confidence (`0.0` to `1.0`). |
| `--min-interval-ms <int>` | Ref duration | Minimum ms between detections. |
| `--start-ms <int>` | `None` | Search window start offset in ms. |
| `--end-ms <int>` | `None` | Search window end offset in ms. |
| `--freq-min <float>` | Config / Auto | Lower bandpass frequency in Hz. |
| `--freq-max <float>` | Config / Auto | Upper bandpass frequency in Hz. |
| `--max-matches <int>` | `None` | Maximum number of matches to return. |
| `--cluster-sequence` | `False` | Group repeated detections into clusters. |
| `--template-duration-ms <int>` | `None` | Crop template ms (`0` = full). |
| `--two-stage` | Auto | Enable two-stage matching. |
| `--no-two-stage` | Auto | Disable automatic two-stage matching. |
| `--json` | `False` | Output matches as a JSON array. |

### Examples

Match using a tuned YAML configuration file:

```bash
./match-audio.sh gopro_game1.mp4 --config configs/audio/sm5_game_start.yaml
```

Match directly against a reference WAV inside the first 60 seconds:

```bash
./match-audio.sh gopro_game1.mp4 assets/sounds/countdown.wav \
  --start-ms 0 --end-ms 60000 --threshold 0.25
```

Output structured JSON for scripts:

```bash
./match-audio.sh gopro_game1.mp4 \
  --config configs/audio/sm5_game_start.yaml --json
```

### Python API

```python
from lfdata.video.audio_matcher import AudioMatcher

matcher = AudioMatcher()
results = matcher.match_with_config(
    video_or_audio_path='pov_video.mp4',
    config='configs/audio/sm5_game_start.yaml',
    start_ms=0,
    end_ms=60000,
)
for match in results:
    print(
        f'{match.timestamp_ms} ms '
        f'({match.method}, conf={match.confidence:.3f})'
    )
```

## Configuration File Format

Sound definitions and benchmark test cases are stored in YAML files (see
`configs/audio/sm5_game_start.example.yaml` for a template):

```yaml
name: sm5_game_start
description: SM5 pre-game countdown klaxon / General Quarters alert
reference_sound_path: path/to/General Quarters.wav
start_sounds_dir: ../../assets/sm5/start_sounds
chunk_duration_ms: 1500
chunk_step_ms: 750
consensus_tolerance_ms: 200
sample_min_freq_hz: 150.0
sample_max_freq_hz: 8000.0
agreement_tolerance_ms: 500
freq_min_hz: 1400.0
freq_max_hz: 2400.0
threshold: 0.2
test_cases:
  - video_path: path/to/game_pov.mp4
    expected_timestamp_ms: 20200
    tolerance_ms: 500
    search_start_ms: 0
    search_end_ms: 60000
    target_type: siren
    description: Example POV video game 1 start
```

### Key Configuration Fields

* `name`, `description`: Identifier and notes for the sound configuration.
* `reference_sound_path`: Path to the reference WAV file (relative to the YAML
  file).
* `start_sounds_dir`: Optional directory of pre-game start-sound samples.
* `freq_min_hz`, `freq_max_hz`: Frequency bandpass limits in Hz for the
  reference sound.
* `threshold`: Minimum detection confidence (`0.0` to `1.0`).
* `template_duration_ms`: Optional template crop length in milliseconds.
* `min_energy_ratio`: Optional in-band energy ratio threshold for noise gating.
* `chunk_duration_ms`, `chunk_step_ms`, `consensus_tolerance_ms`: Chunking and
  consensus settings for pre-game start-sound matching.
* `sample_min_freq_hz`, `sample_max_freq_hz`: Frequency bounds in Hz for
  pre-game sample matching.
* `agreement_tolerance_ms`: Maximum ms difference for siren and start-sound
  detections to count as agreeing.
* `test_cases`: List of benchmark recordings with `video_path`,
  `expected_timestamp_ms`, `tolerance_ms`, optional `search_start_ms`,
  `search_end_ms`, `target_type` (`siren` or `audio_file`),
  `target_audio_path`, and `description`.

## Evaluating, Diagnosing, and Tuning (`tune-audio`)

Use `tune-audio` (or `tune-audio.ps1`, `tune-audio.bat`, `./tune-audio.sh`) to
evaluate accuracy on test cases, diagnose failures, or optimize parameters.

### `evaluate`

Checks the current YAML parameters against all `test_cases`:

```bash
./tune-audio.sh evaluate configs/audio/my_sound.yaml
```

Optional overrides: `--freq-min`, `--freq-max`, `--threshold`,
`--template-duration`, `--min-energy-ratio`, `--full-video`, `--json`.

### `analyze`

Diagnoses why test cases failed and suggests parameter adjustments:

```bash
./tune-audio.sh analyze configs/audio/my_sound.yaml --iterate --save
```

Options: `--iterate` (tests candidate suggestions), `--save` (writes the best
configuration back to the YAML file), `--json`, plus the same parameter
overrides as `evaluate`.

### `tune`

Runs an automated parameter search across frequency bounds and thresholds:

```bash
./tune-audio.sh tune configs/audio/my_sound.yaml --save
```

Options: `--save` (updates the YAML file with the best parameters), `--json`.

## Workflow for a New Sound Effect

1. Extract a clean 1–3 second 16-bit PCM WAV sample of the sound effect.
2. Collect 3–5 representative POV recordings and note the exact ground-truth
   onset timestamp (in milliseconds) for each.
3. Copy `configs/audio/sm5_game_start.example.yaml` to
   `configs/audio/<sound_name>.yaml` and fill in your reference path and test
   cases.
4. Run `./tune-audio.sh tune configs/audio/<sound_name>.yaml --save`.
5. Run `./tune-audio.sh evaluate configs/audio/<sound_name>.yaml` to verify
   pass rates and timing error.
