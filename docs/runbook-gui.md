# LocalChessEngine desktop guide

[Build the app](../README.md#quick-start) · [Start a game](#new-game-clocks-and-fen) ·
[Analyze a position](#engine-process-workflow) · [Work with PGN](#pgn-workflow) ·
[Troubleshooting](#troubleshooting)

## Scope

The GUI is a Qt 6.10.3 Widgets/Svg macOS app bundle named `localchessengine_gui`. It controls the
engine by launching the standalone UCI executable with `QProcess`; the command-line engine remains
a separate non-Qt target.

Current supported GUI workflows:

- Local legal board interaction with click-click and drag gestures.
- Human-vs-human play.
- Human vs engine with white/black/random color through UCI; the engine plays immediately for human black.
- A board-adjacent vertical evaluation bar showing the current engine score with white/black
  advantage proportions.
- A native toolbar and hideable, non-floating inspector. Players and clocks frame the board. Play contains the SAN history.
- An Analysis tab with the detailed engine metrics, PV, evaluation graph, and compact
  engine log used for diagnostics.
- Start, stop, and restart the engine process.
- Start continuous analysis explicitly. It follows the position until paused or the document changes.
- Load, navigate, save, and Save As one PGN mainline game.
- Persist preferences for engine path, UCI options, NNUE experimental options, engine move time,
  language, motion, new-game choices, window geometry and inspector state.
- New Game presets: no clock, 5+0, 10+0, 15+10 or custom minutes/increment. Clocks use monotonic time.
- FEN loading is validated before replacement and starts untimed human/human play; PGN retains SetUp/FEN.
- Resignation confirmation and Save/Discard/Cancel protection for modified games.
- Arrow-key board navigation, Space/Return activation, Escape cancellation and an accessible 8×8 table.

Out of scope for this runbook:

- Signed or notarized distribution.
- Binary distribution and its separate source and relinking package.
- Commercial packaging decisions.
- Full PGN database browsing, preserved comments, or preserved variations.

## Environment

First follow the [setup instructions](../README.md#quick-start) to bootstrap vcpkg and create the
toolchain symlink. Run the following commands from the repository root.

```sh
export VCPKG_ROOT="$PWD/.deps/vcpkg"
export PATH="$VCPKG_ROOT:/opt/homebrew/opt/llvm@21/bin:$PATH"
export VCPKG_MAX_CONCURRENCY=2 CMAKE_BUILD_PARALLEL_LEVEL=2
```

The presets use project-local vcpkg manifest mode and the overlay triplet
`arm64-osx-lce-dynamic`. vcpkg installs Qt during configure when the dependency tree is missing or
stale.

The current Xcode 27 validation environment uses LLVM 21 for clang-format/clang-tidy. CMake
supplies the Apple SDK sysroot and libc++ include path explicitly; do not run standalone tidy
without those flags. The compiler remains AppleClang. The source build was checked with
AppleClang 21.0.0.21000401, CMake 4.5.1 and Ninja 1.13.2.
Select the LLVM 21 tools explicitly when creating a fresh lint cache; PATH alone may not override
CMake's search hints if another Homebrew LLVM version is installed:

```sh
cmake --preset lint \
  -DLOCALCHESSENGINE_CLANG_FORMAT=/opt/homebrew/opt/llvm@21/bin/clang-format \
  -DLOCALCHESSENGINE_CLANG_TIDY=/opt/homebrew/opt/llvm@21/bin/clang-tidy
```

## Build And Run

Build the debug GUI and engine:

```sh
cmake --preset debug
cmake --build --preset debug --target localchessengine localchessengine_gui
```

Run the debug app bundle:

```sh
./build/debug/gui/localchessengine_gui.app/Contents/MacOS/localchessengine_gui
```

Build and run release:

```sh
cmake --preset release
cmake --build --preset release --target localchessengine localchessengine_gui
./build/release/gui/localchessengine_gui.app/Contents/MacOS/localchessengine_gui
```

The app looks for the engine beside the GUI executable, then in the build tree. If detection fails, set the
path in Preferences (⌘,).

Useful expected engine paths:

```text
build/debug/engine/localchessengine
build/release/engine/localchessengine
```

## Smoke Flags

The GUI executable supports non-interactive smoke tests and screenshots. Isolate settings to
keep the selected appearance and language local to this process.

```sh
./build/release/gui/localchessengine_gui.app/Contents/MacOS/localchessengine_gui \
  --smoke-settings-dir "$PWD/build/gui/review/manual-settings" \
  --smoke-size 640x480 --smoke-color-scheme light --smoke-language Spanish
```

Supported sizes include 640x480, 1040x720 and 1440x900; language values are English/Spanish/System.
Below 820 points the inspector collapses. Reopen it with ⌘⌥I, then use Escape inside it to
return focus to the board. Above 900 points it restores the user's wide-window preference.
With an isolated settings directory, validation uses one engine thread and a 4 MiB hash.
Use separate directories for independent runs. The production defaults stay unchanged.
Internal QWidget snapshots can render native macOS text/controls incorrectly on macOS 27;
use actual window captures for visual acceptance, and the Qt harness for geometry/interaction.
`--smoke-matrix` adds validation-only Command+Option+1/2/3 size shortcuts and
Command+Option+P/A for Play/Analysis. These are not installed in normal application sessions.

```sh
./build/debug/gui/localchessengine_gui.app/Contents/MacOS/localchessengine_gui \
  --smoke-settings-dir "$PWD/build/gui/isolated-smoke" \
  --smoke-exit

./build/debug/gui/localchessengine_gui.app/Contents/MacOS/localchessengine_gui \
  --smoke-settings-dir "$PWD/build/gui/isolated-smoke" \
  --smoke-exit \
  --window-snapshot build/gui/gui-window.png

./build/debug/gui/localchessengine_gui.app/Contents/MacOS/localchessengine_gui \
  --smoke-settings-dir "$PWD/build/gui/isolated-smoke" \
  --smoke-exit \
  --board-snapshot build/gui/gui-board.png

./build/debug/gui/localchessengine_gui.app/Contents/MacOS/localchessengine_gui \
  --smoke-settings-dir "$PWD/build/gui/isolated-smoke" \
  --smoke-analyze \
  --smoke-exit \
  --window-snapshot build/gui/gui-analysis-window.png
```

`--smoke-analyze` requests initial analysis and captures after 1.2 seconds. Startup can take
longer in Debug. The visual test waits for an actual score before capturing the analysis panel.
Use these options only with a dedicated settings directory.

### Reproduce a game screenshot

Build the release GUI, engine and widget tests. The following run uses a temporary settings
directory, a fixed monotonic clock and a legal 14-ply opening. The optional details pass includes
brief engine analysis. Omit `LCE_GUI_DETAILS` for a board-only pass without an engine.

```sh
LCE_GUI_CAPTURE_DIR="$PWD/build/gui/review" LCE_GUI_LANGUAGE=es \
  LCE_GUI_APPEARANCE=dark LCE_GUI_DETAILS=1 \
  ./build/release/tests/localchessengine_gui_widget_tests main_window_visual_states
```

This saves the widgets' content at the current device scale. The matrix uses
`es` or `en`, `light` or `dark`. For native screenshots also set
`LCE_GUI_NATIVE_CAPTURE=1` to hold each state for 350 ms and use a window-only macOS
capture of the test process. Compare the resulting title bar, toolbar, tabs and controls.

## Preferences

Press ⌘, to open Preferences on macOS. Settings are persisted with Qt
`QSettings` under organization/application `LocalChessEngine`/`LocalChessEngine`.

General contains language and motion. Engine contains the executable, search options and time
per move without a clock. NNUE remains experimental. Failed writes are reported after settings sync.

| Setting | Range | Default | Notes |
| --- | --- | --- | --- |
| Engine path | Executable file | Autodetected | Must point to `localchessengine` or another UCI-compatible executable. |
| Hash | `1..65536` MB | `16` | Sent as UCI `setoption name Hash value ...`. |
| Threads | `1..512` | `10` | Sent as UCI `setoption name Threads value ...`. |
| MultiPV | `1..256` | `1` | The engine may still emit only PV 1 until full MultiPV search exists. |
| Move Overhead | `0..5000` ms | `10` | Sent as UCI `setoption name Move Overhead value ...`. |
| Use NNUE | Boolean | `false` | Experimental/default-off. |
| EvalFile | Existing file if NNUE is enabled | Empty | Required only when `Use NNUE` is enabled. |
| NNUE Backend | `Scalar`, `Neon`, `Auto` | `Scalar` | Experimental; HCE remains default when NNUE is off. |
| Engine move time | `50..600000` ms | `500` | Used for play-vs-engine through `go movetime`. |
| Language | System, English, Spanish | System | Changes the GUI immediately; raw UCI remains untranslated. |
| Motion | System, Off | System | System uses the Qt style's animation duration; Off skips move animation. |

Preferences are applied to the engine after the UCI handshake. If the engine executable path changes
while a process is running, restart the engine from the GUI so the new executable is used.

To investigate a settings problem, launch a separate session using a fresh
`--smoke-settings-dir`. This keeps saved window geometry, inspector state, engine options
and new-game choices intact. See [Smoke flags](#smoke-flags).

## New Game, Clocks And FEN

Choose New Game from the toolbar or File menu. Its remembered configuration includes mode,
human color and time control. The first dialog defaults to human vs engine, White, 10+0.
Launching the application itself opens an untimed human/human board without starting an engine;
this keeps exploration and document opening free of background search until an explicit action.

- The color selector appears against the engine. Custom exposes minutes and increment.
  White/Black/Random applies to human vs engine. Human Black flips the board and the engine
  makes the first move. Human/human keeps both sides locally playable.
- Timed games send `go wtime ... btime ... winc ... binc ...`; untimed games use the configured
  `go movetime`. Passive analysis never applies its stopped `bestmove` to the board.
- The monotonic clock is authoritative; a timer only updates its display. Engine startup/failure
  pauses charging time. History navigation pauses the clock and preserves the session configuration.
- Flag fall stops searching and records timeout. Game > Resign asks for confirmation. A result
  is drawn when the potential winner has provably insufficient mating material. Material checks
  do not attempt an exhaustive fortress/locked-position proof.
- File > Load FEN validates while editing and disables Load until the position is valid. Invalid input leaves the
  document unchanged. Valid input starts untimed human/human play and preserves PGN SetUp/FEN.

Players, clocks and the evaluation fill direction follow board orientation.
The SAN table always reads White then Black. Flip Board does not change which side the human controls.

## Engine Process Workflow

Use the Engine menu:

- `Start Engine`: launches the configured UCI process, sends `uci`, waits for `uciok`, sends
  `isready`, waits for `readyok`, then applies UCI options.
- `Analyze` / `Pause Analysis` toggles continuous analysis. Analyze starts the engine if
  needed, sends the current FEN, then runs `go infinite`.
- `Stop Search`: sends `stop` as an operational control for the current UCI search.
- `Stop Engine`: sends `quit` and tears down the process if needed.
- `Restart Engine`: stops the current process and starts a fresh one.
- Engine play is configured in New Game, not a sidebar mode selector. Engine-move search takes
  priority over passive analysis. A stopped analysis result is discarded before starting a move.

Startup, New Game, Load FEN and Open PGN all start with analysis paused. A legal move in a local
two-player game leaves the engine idle until Analyze (⌘⌥A). An engine opponent still plays its own
turn. Switching positions clears pending samples and lines. Pausing retains a valid score only while
the position is unchanged. An empty evaluation means the engine has yet to report a score. A score of zero means equality.

## Inspector

The Play tab shows the turn, result and SAN history. Click a move or focus a move cell and press
Return or Space. ⌘←/→ steps one ply and ⌘↑/↓ jumps to the first/last position. Review pauses the
clock and blocks moves and resignation. Return to game restores the final position and turn.
Use ⌘⇧R to flip. A promotion presents four illustrated choices. Escape cancels the attempt.

The analysis bar follows orientation. The graph shows recent engine samples for one position from
White's perspective, with a zero line and a symmetric range in pawns. A new search resets the graph.
The first line determines the score. Up to 16 legal moves per received line appear in SAN. MultiPV
requires an engine that actually emits additional lines. Expand Engine log to see protocol events.
The Analysis inspector scrolls when the window is short. Player names and imported text use plain text.

If the engine crashes or exits unexpectedly, the GUI should remain responsive, show an engine error
or failed state, and allow restart.

## PGN Workflow

Use the File and Game menus:

- `File > Open PGN...`: loads one PGN game and validates mainline SAN moves through the engine
  legal-move code.
- `File > Save PGN`: writes the current game to the current path.
- `File > Save PGN As...`: writes to a chosen path, adding `.pgn` when no suffix is supplied.
- `Game > First/Previous/Next/Last Move`: navigates the loaded or current mainline.
- New, Open, FEN and Close protect modified documents with Save/Discard/Cancel. A cancelled or
  failed save does not replace the document. The title includes its filename and modified marker.

The import limit is 2 MiB. One background worker validates a candidate session or exports a
snapshot using `QSaveFile::commit()`. The UI transfers the result only if the document revision
still matches. If a move arrives during a save, the newer position remains modified. Wait for
completion before closing. A successful save can continue a pending New, Open, FEN or Close.

Comments, NAGs, punctuation annotations and variations are omitted on export. In this case Save
opens a copy dialog and blocks the original path. Keep the original file for annotated study.
Malformed, illegal and multi-game imports leave the active game in place.
Timed games retain TimeControl; timeout/resignation retain Result/Termination. Imported games
are reviewed without starting their historical clock. SetUp/FEN is retained for non-standard starts.

## Local Bundle Checks

The current build creates a runnable local `.app` bundle and copies the Qt macOS platform/style
plugins into the bundle. It is not a final signed/notarized distribution artifact.

Check that the engine CLI remains Qt-free:

```sh
otool -L build/release/engine/localchessengine
```

Expected: system C++/System libraries only, no Qt libraries.

Check the GUI dynamic Qt linkage:

```sh
otool -L build/release/gui/localchessengine_gui.app/Contents/MacOS/localchessengine_gui
find build/release/gui/localchessengine_gui.app/Contents/PlugIns -maxdepth 3 -type f -print
```

Expected: the GUI executable links Qt Core/Gui/Widgets/Svg dynamically, and the bundle
contains at least the `platforms/libqcocoa*.dylib` plugin. The final redistribution flow is covered
by `docs/compliance/release-checklist.md` and the `tools/package_macos_release.py` script.

The unsigned package verifier runs bench and GUI smoke both in staging and in the mounted DMG.
It parses only stdout from `hdiutil attach -plist`; warnings on stderr are retained as diagnostics.
Invalid metadata or a missing mount point is a required failure, not a skipped smoke. GUI smokes
use temporary isolated settings and the verifier detaches the volume even if a mounted check throws.
Inspect the package report for mounted bench, mounted GUI and detach records, not only overall pass.
The legacy report filename `task-047-package-report.json` is retained for compatibility.

Check the bundle ships the app icon:

```sh
plutil -p build/debug/gui/localchessengine_gui.app/Contents/Info.plist | grep CFBundleIconFile
ls build/debug/gui/localchessengine_gui.app/Contents/Resources/AppIcon.icns
```

The canonical icon is the raster master `gui/resources/app/icon-1024.png` (1024 × 1024 RGBA on the
macOS icon grid: an 824 px rounded tile with a 100 px transparent margin). Qt loads it at runtime
for the window and About icons, and `tools/generate_app_icon.sh` derives `AppIcon.icns`,
`gui/resources/app/icon-512.png` and the README copy from it (stock macOS tooling: `sips`,
`iconutil`). Replace only the master, then rerun the script. Do not edit `AppIcon.icns` or the
generated `icon-512.png` by hand.

## Troubleshooting

### Qt or vcpkg configure fails

Confirm the project-local vcpkg symlink exists and points at the local checkout:

```sh
test -x "$PWD/.deps/vcpkg/vcpkg"
test -f /tmp/localchessengine-vcpkg-root/scripts/buildsystems/vcpkg.cmake
```

If the symlink is missing, repeat the symlink step in the [quick start](../README.md#quick-start). Then reconfigure.

```sh
export VCPKG_ROOT="$PWD/.deps/vcpkg"
export VCPKG_MAX_CONCURRENCY=2 CMAKE_BUILD_PARALLEL_LEVEL=2
cmake --preset debug
```

If vcpkg or triplet settings changed, remove the affected build directory and reconfigure.

### App fails with missing `libqcocoa`

The macOS platform plugin is required. Rebuild the GUI target and verify the plugin exists:

```sh
cmake --build --preset debug --target localchessengine_gui
find build/debug/gui/localchessengine_gui.app/Contents/PlugIns/platforms -type f -print
```

If the plugin is absent, re-run CMake configure so vcpkg Qt paths and `VCPKG_INSTALLED_DIR` are
fresh.

### Engine path is invalid

The Preferences dialog requires an existing executable file. Build the engine and set the path to:

```text
build/debug/engine/localchessengine
```

If the file exists but is not executable:

```sh
chmod +x build/debug/engine/localchessengine
```

### Engine starts but does not become ready

Run the engine directly:

```sh
./build/debug/engine/localchessengine
```

Then type:

```text
uci
isready
quit
```

Expected output includes `uciok` and `readyok`. If direct UCI fails, debug the engine before
debugging the GUI.

### Engine crashes or stops during GUI use

Use `Engine > Restart Engine`. The GUI should recover without changing the current game state. If
the issue repeats, run the debug GUI from a terminal to capture Qt warnings and engine events.

### PGN load fails

The current parser intentionally rejects oversized files, malformed tags, illegal SAN, unsupported
tokens, multi-game files, and inconsistent results. Reduce to one mainline game and retry. Invalid
PGN should leave the current board unchanged.

### PGN save fails

Confirm the target directory is writable. `QSaveFile` needs to create a temporary file in the target
directory before committing the save.

## Accessibility And Visual Acceptance

The board exposes an 8×8 table with 64 named actionable cells. Arrow keys follow orientation;
Space/Return select or move, and Escape cancels. Keyboard focus has a contrasting dotted outline.
Selection, check, legal destinations and last move have shapes as well as colors.
Coordinates are painted over highlights using contrast against the composited tile, so a
selected or last-move square cannot tint its label. Last-move corners avoid the rank-label corner.

On Qt 6.10.3 Cocoa, the SAN view uses an actionable chronological accessible list while remaining
a visual native table. This avoids a native table-cache lifetime fault on model updates. Board
notifications avoid Cocoa's unsafe synthetic-row rebuild path. Test cold startup, a legal move,
flip and history navigation with macOS accessibility active. A native AX dump alone does not prove
VoiceOver speech. Test audible announcements and activation separately with VoiceOver.

Review Play/Analysis × light/dark × English/Spanish at 640×480, 1040×720 and 1440×900. Use process
appearance overrides, not system preference changes. Check piece rasterization at 1×, 2× and
fractional DPR separately. Native window captures are the visual acceptance evidence.

## GUI validation checklist

Build the [test targets](../README.md#validation) first. Use an isolated settings directory for
a smoke test and run the relevant CTest groups in sequence.

```sh
ctest --test-dir build/release --parallel 1 -R 'gui_' --output-on-failure
gui=./build/release/gui/localchessengine_gui.app/Contents/MacOS/localchessengine_gui
"$gui" --smoke-settings-dir "$PWD/build/gui/isolated-smoke" --smoke-exit
"$gui" --smoke-settings-dir "$PWD/build/gui/isolated-smoke" --smoke-analyze --smoke-exit
```

See the [macOS release checklist](compliance/release-checklist.md) for separate packaging checks.

Manual QA focus:

- Start the GUI from the bundle; confirm board, players, clocks, evaluation and inspector in the
  complete visual matrix. Test automatic collapse and manual hide/restore without clipping.
- Close at compact size and reopen at standard size: a previously automatic collapse must restore
  the inspector, while a manually hidden inspector must remain hidden.
- Open Preferences, confirm validation rejects a bad engine path and accepts the built engine.
- Start, stop, and restart the engine.
- Configure both modes and all colors/presets in New Game. Confirm the engine plays immediately
  for human Black, clock increment/timeout, startup/crash pause, restart and resignation.
- Confirm a local move leaves analysis idle. Choose Analyze and verify the bar, depth and PV,
  pause and resume from toolbar/Engine. Inspect Analysis and ensure analysis-to-move transition
  never applies a residual bestmove.
- Open a valid PGN, navigate moves, Save As, reopen the exported PGN, and confirm the mainline.
- Try an invalid PGN and confirm the current game is unchanged.
- Try valid/invalid FEN; confirm transactional replacement and SetUp/FEN round-trip.
- Verify Save/Discard/Cancel before New/Open/FEN/Close, including cancelled Save As and write failure.
- Change language without restart, disable motion/NNUE and test keyboard/focus. Record VoiceOver
  results separately from the Qt accessibility tests.
- Mount the unsigned local DMG and run packaged bench/smoke. Do not sign, notarize or publish it.
- Open About and Third-Party Notices in both languages; confirm v0.3.0, four Qt runtime modules,
  own SVG/translation MIT notices and the bundled Legal directory. These dialogs are translated;
  raw UCI and license texts remain unchanged.

## Official References

- [Apple toolbars](https://developer.apple.com/design/human-interface-guidelines/toolbars) and [settings](https://developer.apple.com/design/human-interface-guidelines/settings)
- [Qt 6.10 color roles](https://doc.qt.io/qt-6.10/qpalette.html) and [high DPI](https://doc.qt.io/qt-6.10/highdpi.html)
- [Qt 6.10 model notifications](https://doc.qt.io/qt-6.10/qabstractitemmodel.html) and [thread pools](https://doc.qt.io/qt-6.10/qthreadpool.html)
- [Qt 6.10 process lifecycle](https://doc.qt.io/qt-6.10/qprocess.html) and [safe file replacement](https://doc.qt.io/qt-6.10/qsavefile.html)

- Qt macOS deployment: https://doc.qt.io/qt-6/macos-deployment.html
- Qt runtime deployment: https://doc.qt.io/qt-6/qt-deploy-runtime-dependencies.html
- Qt QProcess: https://doc.qt.io/qt-6/qprocess.html
- Qt QSettings: https://doc.qt.io/qt-6/qsettings.html
- Qt QSaveFile: https://doc.qt.io/qt-6/qsavefile.html
- Qt licensing: https://doc.qt.io/qt-6/licensing.html
- Qt widget accessibility: https://doc.qt.io/qt-6/accessible-qwidget.html
- Qt style reference: https://doc.qt.io/qt-6/style-reference.html
- Qt High DPI: https://doc.qt.io/qt-6/highdpi.html
- Qt Test: https://doc.qt.io/qt-6/qtest.html
- Qt localization: https://doc.qt.io/qt-6/localization.html
- vcpkg CMake integration: https://learn.microsoft.com/en-us/vcpkg/users/buildsystems/cmake-integration
- Apple bundle structure: https://developer.apple.com/library/archive/documentation/CoreFoundation/Conceptual/CFBundles/BundleTypes/BundleTypes.html
- Apple notarization overview: https://developer.apple.com/documentation/security/notarizing-macos-software-before-distribution
