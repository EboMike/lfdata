# lfdata

A Python project for using Laserforce laser tag game data, sourced from TDF
files, and creating HUD overlays to put on top of first-person videos, and to
create displays during livestreams with highly customizable layouts.

The livestream system deeply integrates with https://lfstats.com, which
maintains a database of games, competitions, players, and their stats.

This project is not affiliated with or endorsed by Laserforce. For more
information about Laserforce, check out https://laserforcetag.com/.

## How to use it

User documentation is available under `docs/`:

- **General Library & CLI**:
  - [lfdata Library and CLI](docs/lfdata/lfdata.md)
  - [Audio Matcher](docs/lfdata/audio_matcher.md)
- **Offline HUD Overlay**:
  - [HUD Overlay UI (`lfdata_ui`)](docs/hud_overlay/ui.md)
  - [HUD Overlay Video Generation](docs/hud_overlay/video.md)
  - [Merging HUD Overlays (`hudmerge`)](docs/hud_overlay/hud_merge.md)
- **Live Renderer**:
  - [TDF Feeder (`tdf-feeder`)](docs/live_renderer/tdf_feeder.md)
  - [LF Live Renderer (`live_renderer`)](docs/live_renderer/live_renderer.md)

## Setup

Before running the tool, you should set up a Python virtual environment and
install the required dependencies.

> [!IMPORTANT] Python virtual environments are **not** cross-platform. A virtual
> environment created under Windows contains Windows binaries and will not run
> under WSL or Linux. If you use both Windows and WSL, create separate
> environments (e.g., `venv` for Windows, and `venv-wsl` for WSL/Linux).

### Automated Setup (Recommended)

You can automatically set up the virtual environment and install the package
with dev dependencies in editable mode using the provided setup scripts:

- **On Windows (CMD / PowerShell)**:
  ```cmd
  setup.bat
  ```
- **On WSL / Linux / macOS**:
  ```bash
  chmod +x setup.sh
  ./setup.sh
  ```

### Manual Setup

If you prefer to set up the environment manually:

#### 1. Create a Virtual Environment

- **On Windows**:
  ```powershell
  python -m venv venv
  ```
- **On WSL / Linux**:
  ```bash
  python3 -m venv venv-wsl
  ```

#### 2. Activate the Virtual Environment

- **On Windows (CMD/PowerShell)**:
  ```powershell
  .\venv\Scripts\Activate.ps1
  ```
- **On WSL / Linux**:
  ```bash
  source venv-wsl/bin/activate
  ```
- **On Git Bash / macOS**:
  ```bash
  source venv/bin/activate
  ```

#### 3. Install Dependencies

Once activated, install the required dependencies:

```bash
pip install -r requirements.txt
```

Or by installing the package in editable mode with development dependencies:

```bash
pip install -e .[dev]
```

## Running the Tool

You can run the tool using the provided launcher scripts, which automatically
configure the Python environment and run within the virtual environment:

### On Windows (CMD / PowerShell)

```cmd
run.bat --input_tdf assets/sm5_sanitized.tdf --print_replay
```

### On Bash (Git Bash / Linux / macOS)

```bash
./run.sh --input_tdf assets/sm5_sanitized.tdf --print_replay
```

## Options

- `--input_tdf <path>`: (Required) Path to the TDF file.
- `--print_replay`: (Optional) Prints all parsed game replay events to stdout.

## Nicer projects

If you want to see actual artisanal organic lf-based code instead of this slop,
check out:

- https://github.com/spookybear0/laserforce_ranking
- https://github.com/zmaniacz/lfstats-next
