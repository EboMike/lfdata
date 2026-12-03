<!-- BEGIN SHARED INSTRUCTIONS -->

# Code generation rules

## Python guidelines

- All code MUST use type annotation.
- Use `| None` instead of `Optional`.
- Functions should that have many responsibilities, or longer than about 50
  lines, or nested deeply, should be split up into sub-functions.
- Code should use classes as much as possible. A class should have a single
  responsibility.
- Files that are large (over 500 lines) should be split into multiple files.
  Except for small classes, or private classes, each class should be in its own
  file.
- Classes that are almost entirely just data members should be dataclasses.
- Do NOT use dicts with string keys to store objects with various data points if
  they're used in more than one place. Instead, use dataclasses.
- All code in must have test coverage. Every Python file must have a matching
  test file (e.g. `my_module.py` must have a `test_my_module.py`).
- Test coverage must be thorough, every computed data point needs to be tested
  at least once, using values that are not default values.
- String literals must use single quotes, not double quotes. Double quotes are
  OK if the string contains apostrophes.
- Lines should not exceed 80 characters unless they contain strings that cannot
  be broken up, like URLs.
- Unused imports must be removed.
- All imports _MUST_ be on the top of the file, unless there is a reason to
  import later.
- Do _NOT_ use `Any` unless absolutely necessary.
  - If a function expects a specific class, use that class as the type
    annotation.
  - If 2 or 3 types are possible, use a Union with `|` or a `TypedDict`. If this
    particular combination of types is used multiple times in the code base,
    make it a named alias in a common file. Do not consider `None` for this
    consideration, do NOT add it to a named alias. Example: If 5 places in code
    expect an optional "node ID" that could be an `int` or `str`, define it as
    such:

    ```
    NodeId = int | str

    def foo(node: NodeId | None) -> NodeId:
    ```

  - Do not use `getattr` to verify that a type has a member. Assume that classes
    are complete. If a test fails, update the test to mock that particular
    object correctly.

- All functions must have docstrings, except in test files.
- The docstring for a function must have a one-line summary, then a blank line,
  then a more detailed description.
- The docstring for a function must have an Args section if there are any
  arguments, a Returns section if the function returns a value, and a Raises
  section if there are any exceptions that can be raised.
- After making code changes, apply Python formatting to the affected files, and
  run all the tests.
- Any identifier that describes milliseconds must have a `_ms` suffix.
- Functions that take multiple primitives of the same type must always be called
  with named arguments.
- Private functions may not be called from outside the class.
- `__main__.py` and `__init__.py` should be reserved for core elements that need
  to be exposed. Everything beyond that needs to be in separate files.
- Use guard clauses and early-outs to reduce nesting.
- Do not use `object` for structured data (like parsed JSON) as much as
  possible. Wherever possible, convert a parsed JSON into a `dataclass` or
  something similar as early as possible. Only use `object` immediately when
  serializing or deserializing.

## Code generation

- Data classes should use sqlalchemy and be as independent as possible of the
  actual SQL engine being used.
- Do not use absolute paths, even during tests. All path references must be
  relative.
- Any data point that can a finite set of values, for example team colors,
  teams, or player roles, should be described with an `enum.Enum` or a
  `dataclass` class with a list specific implementations. This is especially
  important for lists where each value has multiple pieces of data - for example
  a team color has its internal name, its display name, potentially a CSS name.
  There should not be hardcoded strings of specific values in the actual code
  outside the definition in the enum or class implementation.
- All Markdown must be properly formatted. Lines may not exceed 80 characters
  unless they cannot be broken down.
- Initializing dataclasses must be done with named parameters unless there is no
  ambiguity, like a single argument whose purpose is clear from the name.
- Multi-line strings (using `"""`) must always use double-quotes, not
  single-quotes, i.e. `"""` instead of `'''`.
- Do not use magic numbers or magic strings unless their meaning is obvious.
  Instead, define them as constants. If they are shared in multiple places,
  define the constant in a shared, common location.
- For every update to live_renderer, increase the version number (defined in
  src/live_renderer/version.hpp) to verify that a new executable was built.

## Documentation

- Every non-test file must have a description on the top of the file that
  explains the main purpose of the file and its areas of responsibility. This is
  normally not longer than a few paragraphs. Then, there should be a quick usage
  example of its public classes or functions unless they are very
  self-explanatory.
- Classes should have a brief pydoc description of their main purpose. This
  description should explain what the class is, what data it holds, and what
  responsibilities it has. It should not explain how the class is implemented,
  or implementation details. Information that is already explained in the
  file-level docstring should not be repeated - at best, it can be mentioned in
  a single sentence.
- Any public function should have a pydoc description of its purpose, any
  arguments it takes, what it returns, what exceptions it may raise, and a quick
  usage example. It should be short, and not repeat information already
  explained in the file-level docstring or class docstring.
- In a class, all public attributes must be listed.

## Database management

- Any change to a database schema must be handled by the code so that it
  automatically updates the schema on startup if necessary.

## Persistent decisions

If any command or any conversation introduced important design decisions that
will apply to further decisions and are not currently captured in any existing
document, add them to the `design/additional_context.md`, if it exists.

Also, if changes were made to any system that is documented in any design file
(any Markdown file in this project, especially within `design/`), update the
file to include new or updated fields, features, or functionality.

## Additional instructions

If there is an `private.AGENTS.md` file, read it entirely and follow all
instructions.

## Ambiguity

If a task is unclear and requires deeper research, stop and prompt the user for
clarification if this avoids a lot of expensive investigation.

## Post-operation instructions

After completing a task, assess if there were any unclear instructions in the
global prompts, such as `AGENTS.md`, that resulted in unnecesary additional
investigation to complete the task, and make suggestions to improve future
tasks.

This includes complications because the build environment was not set up
correctly and certain tools were missing or skills or MCP servers were not
installed.

<!-- END SHARED INSTRUCTIONS -->

## System design

Read all `.md` files in the `design` directory and apply them when making any
code changes. Be sure to maintain this order:

1. `lf-structure.md`
2. `games.md`
3. `gametype-sm5.md`
4. `tdf-files.md`
5. `replay.md`
6. `video.md`
7. Everything else

## Code structure

The repository has three main components under `src/`:

- **`src/lfdata/`**: Python library, HUD overlay generator, audio tools, and
  Tkinter UI.
  - **`model/`**: Model classes, enums, definitions.
    - **`model/constants/`**: Directory for files with enums, constants.
    - **`model/objects/`**: Directory for model objects - typically items that
      are created by importing data, and stored in databases.
    - **`model/gametypes/`**: Directory for files that are specific to certain
      game types, such as SM5. This should only be used for files that are very
      specific to a game type, like those with "sm5" in their name.
  - **`replay/`**: Recreating the game state for a game, using events to play
    back all actions of the game.
  - **`storage/`**: Code to interact with storage systems, like SQL databases.
  - **`video/`**: Code to generate videos.
  - **`importer/`**: Code to import game data, such as from TDF files.
- **`src/lflive/`**: Python live TDF feeder and TCP server (`lflive`,
  `tdf-feeder`).
- **`src/live_renderer/`**: C++20/SDL2/OpenGL/Dear ImGui live renderer and
  GoogleTest suite.

## Live Renderer (C++)

- **Build & Test (Windows)**:
  - Build both executable and tests with:
    `.\scripts\build_renderer.ps1 -Config Release -Target all`
    (use `-Target live_renderer` or `-Target live_renderer_tests` for single
    targets).
  - Run all C++ unit tests with `.\build\Release\live_renderer_tests.exe`
    (or filter with `--gtest_filter=...`).
  - Launch the renderer with `.\scripts\run_renderer.ps1` (supports
    `--lfstats-test-mode` and `--max-frames`).
- **CMake registration**:
  - Register any new `.cpp` source files in `CORE_SOURCES` and new test files
    in `live_renderer_tests` in `src/live_renderer/CMakeLists.txt`.
- **Versioning**:
  - Every update to `live_renderer` must increment `kLiveRendererVersion` in
    `src/live_renderer/version.hpp` AND update the matching version assertion
    in `MainControlWindowTest.AboutModalAndMetadata`
    (`src/live_renderer/tests/test_main_control_window.cpp`).
- **Testing & UI decoupling**:
  - Expose deterministic state-machine or programmatic dialog APIs on window
    classes so unit tests can exercise behavior headlessly without creating
    OS/OpenGL windows.

## Python formatting and tests

- Run Python tests with `pytest` (configured in `pyproject.toml` with
  `testpaths = ["tests"]` and `pythonpath = ["src"]`).
- Format and lint Python code with `ruff` (80-char line length, single quotes)
  or `black`.

## Main command line tool interface

The command line tool has these arguments:

- --input_tdf: Filename of a TDF file. The data of this file will be read.
- --print_replay: Prints all replay events to the output.
- --state_at: Prints the complete game state given at the specific number of
  milliseconds into the game.
- --video_player: The name of the player to focus the video generation on.
- --video_state_at: Prints all UI elements given at the specific number of
  milliseconds into the game.
- --image-outdir: Folder to place all output images in. Defaults to the current
  directory.
- --image-at: Renders an image to be used at the specific number of milliseconds
  into the game. The image will be saved as a PNG file.
- --video_start_ms: Milliseconds into the game into which to start generating
  video frames for. Defaults to 0.
- --video_end_ms: Milliseconds into the game until which to generate video
  frames for. If not specified, will generate frames until 10 seconds after the
  game is over.
- --video_out: Filename of the video to generate from the images that were
  rendered.

## User documentation

User-facing documentation is in within `docs/` and focused on its users: For
almost all files, it means that it describes the UI and the command line
arguments, not the technical implementation.

Technical details go into files in `design/`.

- `docs/lfdata/`: Information about the general-purpose library that helps
  processing TDF files and related artifacts.
  - `lfdata.md`: Information about the Python library that parses TDF files.
  - `audio_matcher.md`: Information about the tool that pinpoints the start time
    of a game in a recorded live video of a game.
- `docs/hud_overlay/`: Information about the HUD overlay system that is
  generated as an offline process.
  - `ui.md`: The UI tool to configure the overlay.
  - `video.md`: The tool to generate videos with the overlay.
  - `hud_merge.md`: The tool to combine overlay videos and a video file with a
    recorded game.
- `docs/live_renderer/`: Information about the system to generate imagery during
  a livestream as a game is in progress.
  - `tdf_feeder.md`: The TDF feeder tool.
  - `live_renderer.md`: The live renderer tool.

IMPORTANT: All code changes that are user-facing need to come with updates to
the relevant user documentation.
