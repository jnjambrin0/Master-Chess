# Contributing to LocalChessEngine

Start with the [build instructions](README.md#quick-start). The desktop target is macOS on
Apple Silicon. Python and PyTorch are optional unless you are working on the [trainer](trainer/README.md).

## Report a problem

[Open an issue](https://github.com/jnjambrin0/Master-Chess/issues) with a short reproduction,
the expected and observed behavior, macOS version, hardware and the commit you tested.
For board or engine bugs, include the smallest FEN or PGN that reproduces the problem and
the move or UCI commands you used. For layout problems, include the window size, language,
appearance and a screenshot of just the app. Remove personal data from games, paths and logs.

## Prepare a change

- Keep the change focused. Include a regression test when fixing a bug and update the
  relevant instructions when controls or build steps change.
- Use C++23 and the repository's [format](.clang-format) and [lint](.clang-tidy) settings.
  Keep Qt out of the engine. Play and analysis go through the UCI process.
- For UI changes, check light and dark appearance, both languages, keyboard focus and
  the compact window. See the [GUI guide](docs/runbook-gui.md#reproduce-a-game-screenshot).
- For engine changes, check legal moves and perft first. Describe any strength claim with
  the match settings, opening suite, sample size and result. Bench measures a different property.
- Include the origin, license and checksum of new assets or data. Keep local settings,
  build outputs, training data, networks and credentials out of commits.

## Test the affected area

The [validation instructions](README.md#validation) build the test targets. To run one group
from that build, choose the matching command below.

```sh
ctest --test-dir build/release -R 'localchessengine[.]smoke$' --output-on-failure
ctest --test-dir build/release -R 'localchessengine[.]gui_engine_controller$' --output-on-failure
ctest --test-dir build/release -R 'localchessengine[.]gui_widgets$' --output-on-failure
```

For changes to the macOS packaging scripts, run `python3 tools/package_macos_release_test.py`
with Python 3.11 or newer. These tests use temporary files and simulated packaging commands.

Before opening a pull request, run `git diff --check` and review the files you staged.
Describe what changed, how to try it, which tests passed and what you could not verify.
Include before and after screenshots for visible changes.
