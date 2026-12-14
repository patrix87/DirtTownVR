# AGENTS.md

How to work on this repository, for AI coding agents and for people. `docs/architecture.md` explains how the mod works;
this file sets the rules for changing it. The rules apply to every change, whatever the surrounding code looks like:
existing code that breaks them is debt to pay down, not a pattern to follow.

## The project

Dirt Town VR is a VR mod for the game Dirt Town. The game links SDL3 statically with SDL's dynamic API, so the
`SDL3_DYNAMIC_API` environment variable can point it at our `vrprobe.dll`, which loads the real SDL (`SDL3_real.dll`,
built here with a small patch) and replaces some of its functions. The game files are never modified. The mod renders
both eyes, rebuilds the game camera from the headset, and adds a VR menu, controllers, a music player, SimHub motion
output and force feedback. A launcher installs the mod and starts the game.

Read before changing anything:

- `docs/architecture.md`: the pieces, one game frame from start to end, threads, the source map, settings.
- `CHANGELOG.md`: the history, oldest first. Code comments tagged with a version (`v0.9.84: ...`) are explained there.
- `README.md`: the user guide (installing, the launcher, the VR menu, keys).

## Set up once

```text
python -m pip install -r tools/requirements-lint.txt   # pinned clang-format, clang-tidy and pymarkdown
git config core.hooksPath tools/hooks                  # pre-commit hook: formatting and repository checks
```

Editors format on save: VS Code through `.vscode/settings.json` (it also shows clang-tidy findings), every editor
through `.editorconfig` and `.clang-format`. Claude Code formats every C++ file it edits through the hook in
`.claude/settings.json`.

## Build and test

Windows only: Visual Studio 2022 or newer (MSVC), CMake 3.20 or newer.

```text
cmake -S . -B build -A x64 -DDTVR_WARNINGS_AS_ERRORS=ON
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

The first configure downloads SDL 3.4.0, the OpenXR SDK and OpenVR, and patches SDL in `build/_deps`. Outputs:
`build/Release/mod/` (`vrprobe.dll`, `SDL3_real.dll`) and the two launchers in `build/Release/`. The project's own code
builds at `/W4` with warnings as errors. The one linker warning, `LNK4199` for `xaudio2_9.dll`, is expected.

## Lint and validate

```text
python tools/lint.py                    # everything; must pass before every commit
python tools/lint.py --fix              # formats every C++ file first
python tools/lint.py --update-baseline  # after paying down debt (see below)
```

- **Formatting** (`.clang-format`): every C++ file, whole files. Format-on-save and the hooks keep it so.
- **Markdown** (`.pymarkdown.json`): every `.md` file; prose wrapped at 120 columns, blank lines around headings,
  lists and code blocks, a language on every code block.
- **Repository checks** (`tools/check_repo.py`): every `src/mod` section file included once by
  `vrprobe.cpp`; every module source listed in `CMakeLists.txt`; each file in `src` starts with `// <name> - <what it
  is>.`; every source file described in `docs/architecture.md`; every path the documents name exists; UTF-8, LF line
  endings (`.gitattributes` keeps every checkout LF), no tabs or trailing spaces.
- **clang-tidy** (`.clang-tidy`): bug-finding checks plus the Core Guidelines and readability rules below, on every
  source file and both launcher editions, including the compiler's unused and unreachable code warnings. The first run
  configures a Ninja build in `build-lint/` for the compile commands.

### Lint debt

`tools/lint_baseline.txt` records, per file and check, the findings the code had when the checks were turned on. A count
going up fails the lint: new and changed code must be clean. A count going down fails it too until you run
`--update-baseline`, so the debt only shrinks. Never add to it by hand, never raise a count, and never turn a check off
to get a change through.

When you change a file, pay down its debt as part of the work: fix the findings in the functions you touch, split the
functions over the size limit, name the magic numbers. Leave every file better than you found it.

A false positive is silenced on its own line, with the reason: `// NOLINTNEXTLINE(check-name): why the finding is wrong
here`. Never a bare `NOLINT`, never a whole check.

CI (`.github/workflows/build.yml`) builds with warnings as errors, runs the unit tests and `tools/lint.py` on every push
and pull request. Nothing is done until CI passes. A failing lint repeats its first problems as annotations on the run
page and the pull request; the full list is in the log of the lint step.

## Testing limits: say what was not tested

CI cannot run the game or a headset. Most of the mod (camera, cab lock, rendering, menu, controllers) can only be
checked by playing in VR. When a change touches that code:

- say plainly that it was not tested in a headset, and list what a person should test (which vehicles, which settings,
  OpenXR and/or OpenVR, flat mode);
- never claim behaviour is unchanged on the strength of a successful build.

Evidence from a test run, all written to the game folder: `vrprobe.log`, `vrprobe_couple_trace.csv`, `vrprobe_perf.csv`,
and a one-frame trace with F9 (`vrprobe_frame_N.txt`).

## Source layout

| Folder | What | How it compiles |
| --- | --- | --- |
| `src/mod` | the mod (`vrprobe.dll`) | one translation unit: `vrprobe.cpp` includes the `.inl` section files in order |
| `src/xr` | headset backend, OpenXR and OpenVR (`vrxr.h`) | separate `.cpp` files; shared internals in `xr_internal.h` |
| `src/music` | music player and radio (`music.h`) | separate `.cpp` files; shared internals in `music_internal.h` |
| `src/gamecam` | the camera the game renders with (`gamecam.h`) | separate `.cpp` files; shared internals in `gamecam_internal.h` |
| `src/gamedata` | changes to the game's data as it loads (`gamedata.h`) | separate `.cpp` files |
| `src/launcher` | the launcher, built twice (VR and flat with `DT_FLAT`) | separate `.cpp` files; shared internals in `launcher_internal.h` |
| `src/common` | code shared by the mod and the launcher | headers |
| `tests` | unit tests | `dtvr_tests`, every `tests/*.cpp` |
| `tools` | lint, repository checks, hooks | Python |

### The mod is one translation unit (for now)

`src/mod/vrprobe.cpp` includes the section files (`.inl`) in a fixed order. They share file-level `g_*` variables, and a
section can only use what earlier sections declare:

- A section file does not compile on its own; build the project to check it.
- A new section file must be added to the include list in `vrprobe.cpp` after everything it uses.
- Most mod state is guarded by `Lock` (an `SRWLOCK`, `core/log.inl`). Code on other threads (SimHub, force feedback,
  overlay drawing, music) takes it, or uses the copies those threads are given.

The target is the structure of `src/xr`, `src/music` and `src/gamecam`: separately compiled modules that own their
state behind a small header. Move a feature there when you rework it; do not add new globals or new section files when a
module will do.

### The separately compiled modules

In `src/xr`, `src/music`, `src/gamecam` and `src/launcher`, each `.cpp` covers one concern. Anything used by more than
one file is declared in the module's `*_internal.h`; everything else is `static` in its file (or in an unnamed
namespace). Only the public header (`vrxr.h`, `music.h`, `gamecam.h`) is used from outside. New files are listed in
`CMakeLists.txt`.

## Documentation

Documentation is part of the change, in the same commit:

- `docs/architecture.md`: a new, moved, renamed or deleted source file updates the source map (the repository checks
  fail otherwise); a change to how a part works updates its description.
- `README.md`: every setting, key and launcher option a player can see.
- Code comments say why, not what. A comment that no longer matches the code is a bug: fix or delete it.
- This file, when a rule or a tool changes.

Drift is corrected when it is found, not left for later: if you read a document or comment that is wrong, fix it, even
when it is not part of your task, and say so.

## Dead code

Code that is no longer used or reachable is deleted, not commented out or kept "just in case" (git keeps the history):
unused functions, variables, members, macros, includes and settings; branches that can no longer be taken; workarounds
for problems that are gone; diagnostics nobody reads. When a feature or setting is removed, remove all of it: code,
`vrprobe.ini` keys (with a `settings_rev` migration if needed), menu rows, launcher options, documentation. The compiler
and clang-tidy report unused and unreachable code; never silence those reports.

## Rules for changes

- **Behaviour stays the same unless the change is meant to alter it.** Players tune their setups through many settings;
  a silent change in feel (head coupling, cab lock, smoothing) is a bug even if nothing crashes.
- **Separate commits for separate kinds of change.** Refactors (moves, renames, splits) apart from behaviour changes.
- **Small functions, files with one concern.** Functions stay under 80 lines and a cognitive complexity of 25
  (enforced); split them into named steps. Files have no size limit, but a file of several hundred lines usually mixes
  concerns: check that, and split it by concern when it does.
- **Per-frame code stays cheap.** The camera patch, draw hooks and stereo replay run for every draw or camera block of
  every frame, for both eyes, at 90 Hz or more: no allocations, file I/O or unbounded logging there.
- **Logging is rate-limited** (a counter or a frame interval), so `vrprobe.log` never fills with one message.
- **Hooks**: `H_SDL_*` functions replace entries of SDL's jump table; call the real function through `g_real`.
- **The SDL patch** lives in `CMakeLists.txt` (it exports the D3D12 device, queue and textures to the mod); it is
  applied to SDL's source at configure time.

### Settings

All settings are in the `[vr]` section of `vrprobe.ini` next to `vrprobe.dll`. To add one:

1. the variable in `core/settings_state.inl` (or, better, in the module that owns the feature);
2. read and write it in `core/settings_io.inl` (`saveSettings` runs when the menu changes or closes);
3. a menu row: `ui/panel_state.inl` (`TAB_ITEMS`), `ui/panel_items.inl` (name and value), `ui/panel_adjust.inl`
   (change);
4. the launcher, if it should be set there (`src/launcher`);
5. `README.md`.

To change a default for existing players, use the `settings_rev` one-time migrations in `core/settings_io.inl`.

## Coding practices

C++17, MSVC, Win32. The mod runs inside someone else's game, on its render thread, every frame: robustness and
predictability matter more than cleverness.

### Design

- **One responsibility per file and per function.** A function does one step and is named for it (`detectVehicle`,
  `cabLevelView`); a file covers one feature or concern.
- **Narrow interfaces.** A feature is a module with a small header (like `vrxr.h` and `music.h`) that keeps its state
  private and exposes functions, not variables. No new mutable globals: pass parameters, return results, or keep the
  state in a struct the module owns.
- **Pure logic apart from side effects.** Maths, parsing and decisions go in functions without I/O, logging, SDL, D3D or
  OpenXR calls, with unit tests; the calling code does the side effects.
- **No duplication.** Use the shared helpers (`src/common`, `mathutil.h`, `projection.h`, `camera_block.h`) before
  writing another; move a helper there when a second place needs it.

### Correctness

- **Units and frames are stated.** Every vector or matrix that crosses a function boundary says its space (game world,
  game camera, OpenXR LOCAL, cab part frame), its direction (world <- camera or camera <- world), its storage order, and
  its units (metres, radians or degrees, per frame or per second).
- **Named constants.** Thresholds, gains and sizes are `constexpr` constants named with their unit and a comment on
  where the value came from (`constexpr float kCabAgreeRad = 0.0035f;  // 0.2 deg: ...`).
- **No assumed frame rate.** Headsets run at 72 to 144 Hz and the game steps at 60 Hz: convert rates with the measured
  frame time. A hard-coded `90.0f` rate conversion is a bug.
- **Types say what they mean.** `const` wherever possible; named casts (`static_cast`), never C-style casts; explicit
  comparisons instead of implicit bool conversions; every variable initialised; one declaration per line; fixed-size
  arrays passed by reference (a 3x3 matrix parameter is a reference to `const float[9]`, not a `const float *`);
  `std::size_t` for sizes and offsets.
- **Checked input.** Numbers from files, the network or the user go through `src/common/parse.h` (or equivalent checks),
  never `atoi` / `atof` / `sscanf`.
- **RAII.** No raw `new` / `delete` outside COM reference counting; COM objects, Win32 handles and SDL objects are
  released on every path.
- **Never take the game down.** Check the result of every SDL, D3D12, OpenXR, OpenVR, Win32 and Media Foundation call.
  On failure, log once and turn the feature off. No exceptions, no asserts that can fire in a release build.
- **Threads.** A comment says which thread a function runs on. Never block the game thread. Shared data is accessed
  under `Lock` or through `std::atomic`; `volatile` is not a synchronisation tool.

### Tests

New pure logic comes with unit tests in `tests/`; a bug fixed in pure logic gets a test that would have caught it. Tests
do not need the game, a headset or the network.

## Code style

- Formatting is `.clang-format`, applied automatically; do not format by hand.
- Names: `g_` prefix for file-level state (to be phased out), `k` prefix for constants, `camelCase` functions and
  variables, `PascalCase` types. Names say what a thing is: single letters only for loop counters and the coordinates of
  maths formulas (`i`, `j`, `k`, `n`, `x`, `y`, `z`, `w`).
- Comments explain why, in plain English, with the measurements behind a choice. A behaviour change gets a comment that
  starts with the version it appeared in (`// v0.9.87: ...`).
- Version numbers (`VR_VERSION` in `src/mod/core/jump_table.inl`, `LAUNCHER_VERSION` in
  `src/launcher/launcher_internal.h`) and `CHANGELOG.md` entries are part of releases: do not bump or add them unless
  asked. Describe user-visible changes in the pull request instead.

## Git

- One concern per branch and pull request; small commits with messages that say what changed and why.
- Do not push, open pull requests, or merge unless a person asks you to.
