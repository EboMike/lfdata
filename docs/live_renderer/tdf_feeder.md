# TDF Feeder (`tdf-feeder`)

`tdf-feeder` streams a recorded LF TDF file line by line over TCP to a running
`lflive` parser server, paced in real time (or at a custom speed multiplier).
This lets you simulate live games without connecting to an arena server.

## Running `tdf-feeder`

You can run `tdf-feeder` (or `tdf_feeder`) in an activated virtual environment,
via Python (`python -m lflive.tdf_feeder`), or using the launcher scripts
`run_tdf_feeder.bat` (Windows) and `./run_tdf_feeder.sh` (Bash):

```shell
tdf-feeder assets/sm5_sanitized.tdf 127.0.0.1:8000
```

## Command-Line Arguments

### Positional Arguments

* `positional_file`: Path to the `.tdf` file to stream (optional if `--file` is
  provided).
* `positional_target`: Optional target in `host:port` (or `host`) format, such
  as `127.0.0.1:8000`. Overrides `--host` and `--port`.

### Optional Arguments

* `-f`, `--file <path>`: Path to the `.tdf` file to stream.
* `--host`, `--ip <host>`: Target `lflive` server IP address or hostname
  (default: `127.0.0.1`).
* `-p`, `--port <port>`: Target `lflive` TCP ingest port (default: `8000`).
* `--speed <float>`: Playback speed multiplier (default: `1.0` for real-time;
  values greater than `1.0` speed up playback, and values between `0` and `1`
  slow it down).
* `--rewrite_timestamps`: Rewrites the game start timestamp in the streamed TDF
  header to the current local system time so the simulated game appears as if
  it is happening right now.

## Examples

Stream a game in real time to the default local `lflive` ingest port (`8000`):

```shell
tdf-feeder assets/sm5_sanitized.tdf
```

Stream at 4x speed to a remote host and rewrite timestamps to now:

```shell
tdf-feeder --file game.tdf --host 192.168.1.50 --port 8000 \
  --speed 4.0 --rewrite_timestamps
```

Or using positional `host:port` target syntax:

```shell
tdf-feeder game.tdf 192.168.1.50:8000 --speed 2.0
```
