# lfdata Library and CLI

`lfdata` is a Python library and command-line tool for importing LF TDF files,
simulating game replays, inspecting game state, and persisting game data to a
SQL database.

## Installation and Setup

Before using the library or CLI tools, create a Python virtual environment and
install dependencies:

* **Windows**: run `setup.bat`
* **Linux / macOS / WSL**: run `./setup.sh`

Or install manually inside an activated virtual environment:

```shell
pip install -e .[all]
```

## Python Library Usage

### Parsing a TDF File

Use `parse_tdf` or `TdfImporter` from `lfdata` to load a TDF file into an
`LFGame` model object:

```python
from lfdata import TdfImporter, parse_tdf

game = parse_tdf('assets/sm5_sanitized.tdf')
print(f'Game {game.game_id} ({game.game_type}), duration: {game.duration} ms')

# Or instantiate TdfImporter directly:
importer = TdfImporter('assets/sm5_sanitized.tdf')
game = importer.parse()
```

### Replaying Events and Inspecting Game State

Use `LFReplaySystem` to step through game events or evaluate the state at a
specific millisecond timestamp:

```python
from lfdata.replay import LFReplaySystem, LFReplayVerifier

replay = LFReplaySystem(game=game)

# Run the entire replay and inspect event records
records = replay.run()
for record in records:
    print(f'{record.time_ms:07d}\t{record.description}')

# Or advance to a specific timestamp in milliseconds
replay.run_up_to(60000)
for team in replay.game_state.teams.values():
    print(f'{team.name}: {team.score}')

# Verify simulated final stats against the TDF entity_end values
verifier = LFReplayVerifier(game)
is_valid = verifier.verify()
```

### Dumping State Snapshots (`TdfStateDumper`)

Use `TdfStateDumper` to export simulated game states across time in CSV, JSON,
JSONL, or plain-text format:

```python
from lfdata.dump_tdf import (
    TdfDumpFormat,
    TdfDumpTrigger,
    TdfPlayerSelection,
    TdfStateDumper,
)

dumper = TdfStateDumper(
    game=game,
    trigger=TdfDumpTrigger.PLAYER_CHANGE,
    output_format=TdfDumpFormat.CSV,
    player_selection=TdfPlayerSelection.ALL,
)
csv_output = dumper.dump_to_string()
```

### Saving to a Database (`DatabaseStorage`)

Use `DatabaseStorage` with any SQLAlchemy-compatible database URL:

```python
from lfdata.storage import DatabaseStorage

db = DatabaseStorage('sqlite:///lfdata.db')
db.save_game(game)
loaded_game = db.get_game(game.game_id)
```

## Command-Line Interface (`lfdata`)

You can run `lfdata` directly after installing the package, or via the launcher
scripts (`run.bat` on Windows, `./run.sh` on Bash):

```shell
lfdata --input_tdf assets/sm5_sanitized.tdf --print_replay
```

### TDF Inspection and Replay Arguments

* `--input_tdf <path>`: (Required) Path to the TDF file to read.
* `--print_replay`: Prints all parsed replay events with timestamps in
  milliseconds.
* `--verify_tdf_replay`: Runs all replay events and verifies final simulated
  stats against TDF `entity_end` values. Exits with code `0` on success or `1`
  on mismatch.
* `--state_at <ms>`: Prints team rankings, scores, and player stats at the
  specified millisecond timestamp.
* `--state_start_ms <ms>`: Start timestamp in milliseconds for periodic state
  printing.
* `--state_end_ms <ms>`: End timestamp in milliseconds for periodic state
  printing (defaults to mission end or game duration).
* `--state_interval_ms <ms>`: Interval in milliseconds between printed states
  when using `--state_start_ms` (default: `15000`).
* `--boost_grace_period_ms <ms>`: Grace period in milliseconds for boost
  eligibility (default: `700`).
* `--no-cache`: Bypasses disk caching of replay simulation snapshots.

For video and HUD generation options on `lfdata`, see
[HUD Video Generation](../hud_overlay/video.md).

## State Dump Utility (`dump-tdf`)

The `dump-tdf` tool (also available via `dump-tdf.bat`, `dump-tdf.ps1`, and
`./dump-tdf.sh`) dumps player and game states across a replay:

```shell
dump-tdf game.tdf --trigger player_change --format csv -o states.csv
```

### `dump-tdf` Arguments

* `input_tdf` / `--input_tdf <path>`: Path to the TDF file to inspect.
* `--trigger <mode>`: When to record a snapshot: `player_change` (default),
  `event`, `interval`, or `final`.
* `-f`, `--format <fmt>`: Output format: `csv` (default), `json`, `jsonl`, or
  `text`.
* `--players <scope>`: Include `all` players (default) or only `changed`
  players per entry.
* `--interval_ms <ms>`: Sampling interval in milliseconds when `--trigger` is
  `interval` (default: `1000`).
* `-o`, `--output <path>`: Output file path (defaults to standard output).
