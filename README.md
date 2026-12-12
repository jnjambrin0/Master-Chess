<p align="center">
  <img src="docs/assets/readme/icon-512.png" width="104" alt="">
</p>

<h1 align="center">LocalChessEngine</h1>

<p align="center">
  Play, study and analyze chess offline on Apple Silicon.<br>
  A C++23 UCI engine, a Qt desktop app and an experimental NNUE trainer.
</p>

<p align="center">
  <a href="https://masterchess-web.vercel.app">Website</a> ·
  <a href="https://github.com/jnjambrin0/Master-Chess/releases/download/v0.3.0/LocalChessEngine-0.3.0.dmg">Download for macOS</a> ·
  <a href="#quick-start">Build from source</a> ·
  <a href="docs/runbook-gui.md">GUI guide</a> ·
  <a href="#validation">Tests</a> ·
  <a href="CONTRIBUTING.md">Contribute</a> ·
  <a href="LICENSE">MIT license</a>
</p>

<p align="center">
  <a href="docs/assets/readme/gui-main.png"><img src="docs/assets/readme/gui-main.png" width="49%" alt="A five-minute game in Spanish with the white knight on f3 selected and legal destinations marked"></a>
  <a href="docs/assets/readme/gui-analysis.png"><img src="docs/assets/readme/gui-analysis.png" width="49%" alt="The same opening in dark mode with evaluation, principal variation and search statistics in English"></a>
</p>

**[LocalChessEngine v0.3.0](https://github.com/jnjambrin0/Master-Chess/releases/tag/v0.3.0)** · Apple Silicon · macOS 27.2 or later

Open the signed and notarized [disk image](https://github.com/jnjambrin0/Master-Chess/releases/download/v0.3.0/LocalChessEngine-0.3.0.dmg),
drag **LocalChessEngine** to **Applications**, then eject the disk. The app includes the engine
and Qt runtime. You can [verify the download](https://github.com/jnjambrin0/Master-Chess/releases/download/v0.3.0/SHA256SUMS.txt)
with `shasum -a 256 LocalChessEngine-0.3.0.dmg`.

## Quick start

Use macOS on Apple Silicon with Git, Xcode or Command Line Tools with C++23 support,
CMake 3.28 or newer, and Ninja. The desktop app and engine build independently of the Python
trainer. The first configure can take a while because vcpkg builds Qt if no cached package is
available.

### 1. Get the source and pinned dependencies

Run these commands once in a new checkout. The baseline comes from [vcpkg.json](vcpkg.json).

```sh
git clone https://github.com/jnjambrin0/Master-Chess.git
cd Master-Chess
export VCPKG_ROOT="$PWD/.deps/vcpkg"
git clone --filter=blob:none --no-checkout https://github.com/microsoft/vcpkg.git "$VCPKG_ROOT"
git -C "$VCPKG_ROOT" checkout --detach "$(plutil -extract builtin-baseline raw -o - vcpkg.json)"
"$VCPKG_ROOT/bootstrap-vcpkg.sh" -disableMetrics
```

### 2. Build and launch

Run from the repository root. The presets use a space-free toolchain path and install
dependencies in `/tmp/localchessengine-vcpkg-installed`. If another checkout already owns
the symlink, check its destination before proceeding. Recreate it after macOS clears `/tmp`.

```sh
export VCPKG_ROOT="$PWD/.deps/vcpkg"
export VCPKG_MAX_CONCURRENCY=2 CMAKE_BUILD_PARALLEL_LEVEL=2
if [ ! -e /tmp/localchessengine-vcpkg-root ]; then
  ln -s "$VCPKG_ROOT" /tmp/localchessengine-vcpkg-root
fi
cmake --preset release -DCMAKE_AUTOGEN_PARALLEL=2
cmake --build --preset release --target localchessengine localchessengine_gui
./build/release/gui/localchessengine_gui.app/Contents/MacOS/localchessengine_gui
```

The app opens an untimed board for two local players. Choose **New Game** to play the
engine, pick a color and select a clock. Choose **Analyze** to start continuous analysis
for this game. The engine runs locally. No account or network connection is needed to play.

To use the engine on its own, run `./build/release/engine/localchessengine` and enter
`uci`, `isready` and `quit`, one command per line.

## Desktop controls

| Action | How |
| --- | --- |
| Move a piece | Click twice or drag. With the keyboard, use arrows and Space or Return. Escape cancels. |
| Flip the board | ⌘⇧R |
| Review moves | Choose a move in the SAN list or use ⌘← and ⌘→. Use ⌘↑ and ⌘↓ to jump to the beginning and end. |
| Resume play | Choose **Return to game**. Reviewing history pauses the clock and protects the result. |
| Show or hide the inspector | ⌘⌥I. It collapses automatically in narrow windows. |
| Analyze or pause | ⌘⌥A. The score bar and graph use White's perspective. The engine's playing turn takes priority. |
| Open or save a PGN | ⌘O or ⌘S. Use **File → Load FEN** to start from a position. |

The app reads one PGN main line. If it encounters annotations or variations that it cannot
export, it asks you to save a copy to preserve the original. The [GUI guide](docs/runbook-gui.md)
covers clocks, keyboard access, English and Spanish settings, analysis and troubleshooting.

## Architecture

```mermaid
flowchart LR
    GUI["Qt Widgets app"] <-->|"UCI over QProcess"| Engine["C++23 engine"]
    Engine -->|"Position generation and labeling"| Data["Local binpack data"]
    Data --> Trainer["Python / PyTorch trainer"]
    Trainer --> Export["Quantized .nnue"]
    Export -.-> Engine
```

- **[Engine](engine/)** — Standard chess with bitboards, magic sliding attacks, legal move
  generation, Zobrist hashing and make/unmake. Search uses iterative deepening, alpha-beta,
  quiescence, principal variation search, a transposition table, move ordering and Lazy SMP.
  Handcrafted evaluation (HCE) is the default and fallback.
- **[Desktop](gui/)** — Qt 6.10.3 Widgets and Svg. The board shares the engine's legal-move
  rules and renders project-authored SVG pieces. Search runs in a separate process. The
  engine executable has no Qt or PyTorch dependency.
- **[Trainer](trainer/README.md)** — Optional Python 3.11+ package with PyTorch CPU/MPS,
  a pybind11 loader, checkpoints and quantized export. NNUE remains experimental and off
  by default. Both the `small` and `v1` networks passed runtime equivalence checks. Neither
  demonstrated a strength improvement over HCE in the recorded matches.
- **[Tools](tools/)** — Perft, bench, parser fuzzing, match runners,
  [OpenBench templates](tools/openbench/README.md) and macOS packaging.

<details>
<summary>Recorded NNUE matches against handcrafted evaluation</summary>

| Network | Wins–losses–draws | Estimated difference |
| --- | --- | --- |
| `small` · (768 → 512) × 2 → 1 · CReLU | 25–24–31 | +4.3 ± 60.1 Elo |
| `v1` · (768 → 1024) × 2 → 1 · SCReLU | 22–23–35 | −4.3 ± 57.5 Elo |

Both runs used 80 games. The `small` sequential test for a 50 Elo gain was inconclusive.
The optional external FEN workflow supplies positions for local labeling by LocalChessEngine.

</details>

## Validation

After configuring Release, build the test executables and run the three CTest groups in
sequence. Widget tests need an interactive macOS desktop.

```sh
cmake --build --preset release --parallel 2 --target localchessengine \
  localchessengine_tests localchessengine_gui_tests localchessengine_gui_widget_tests \
  localchessengine_perft
ctest --test-dir build/release --parallel 1 --output-on-failure
./build/release/localchessengine_perft perft 4
./build/release/engine/localchessengine bench
```

The starting position has **197,281** legal move sequences at depth 4. The reference bench
visits **18,417** nodes. Nodes per second depend on the machine and current load.

Local checks for the v0.3 interface on Apple Silicon passed all three Release groups, including
175 doctest cases, the UCI controller suite and 40 Qt Test entries. All six depth-4 perft
positions matched their references. Visual checks covered both languages, light and dark
appearance, and window sizes from 640 × 480 to 1440 × 900. Manual verification of the macOS
file picker and audible VoiceOver navigation remains open.

## Contributing and licensing

See [how to contribute](CONTRIBUTING.md) for focused tests, issue reports and artwork
requirements. The [privacy guide](docs/compliance/privacy.md) describes local storage and
optional external workflows.

Project code, documentation, original artwork and translations use the [MIT license](LICENSE).
The GUI links Qt dynamically under [LGPLv3](COPYING.LGPL-3.0.txt). See the [GPLv3 text](COPYING.GPL-3.0.txt),
[NOTICE](NOTICE), [third-party notices](THIRD_PARTY_NOTICES.md),
[Qt relinking instructions](docs/compliance/qt-relink.md) and
[macOS release checklist](docs/compliance/release-checklist.md) for redistribution details.
