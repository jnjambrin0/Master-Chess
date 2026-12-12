# Third-Party Notices

This file records dependencies relevant to the current source tree and v0.3
macOS distribution. The release compliance package also copies the upstream
copyright/SPDX files available from vcpkg under `Legal/licenses/vcpkg/`.

## Project Code And Assets

- Scope: project-owned C++ engine, Qt GUI code, Python trainer code,
  documentation, and self-authored SVG chess piece assets.
- License: MIT. See `LICENSE`.
- Notes: no third-party chess piece set, board theme, sound, or application icon
  asset is currently bundled. The SVG pieces under `gui/resources/pieces/` are
  project-authored and are distributed under the project MIT license. The
  application icon (`gui/resources/app/icon-1024.png` and the assets derived from
  it) is artwork made for this project and is distributed under the project MIT
  license.
  The v0.3 optical alignment/stroke refinements and English/Spanish TS catalogs
  are also project-authored. No external translations or piece assets were added.

## Qt 6

- Scope: GUI dynamic libraries and macOS plugins used by `localchessengine_gui`.
- Modules used directly: Qt Core, Gui, Widgets, Svg. SvgWidgets is not linked.
- vcpkg ports: `qtbase` provides Core/Gui/Widgets and the macOS platform/style
  plugins; `qtsvg` provides Svg. Qt Test and qttools Linguist are build/test dependencies.
- Validated local version: Qt 6.10.3 from the project-local vcpkg tree.
- Linkage: dynamic through the GUI target only.
- License options: Qt commercial license, GPL, or LGPLv3 as offered by The Qt
  Company and the Qt Project. The v0.3 GUI uses the LGPLv3 dynamic-linking path.
- Distribution notes: ship the LGPLv3/GPLv3 texts, Qt notices, relink
  instructions, and a corresponding Qt source archive or written offer. The
  engine library and `localchessengine` UCI executable must not link Qt.

## Bundled Qt Runtime Dependencies

These libraries may appear in `LocalChessEngine.app/Contents/Frameworks` because
Qt depends on them through the vcpkg build:

| Library in bundle | Upstream package | Validated version | License |
| --- | --- | --- | --- |
| `libdouble-conversion*.dylib` | double-conversion | 3.4.0 | BSD-style |
| `libpcre2-16*.dylib` | PCRE2 | 10.47 | BSD-3-Clause |
| `libb2*.dylib` | libb2 | 0.98.1 | CC0-1.0 |
| `libmd4c*.dylib` | md4c | 0.5.3 | MIT |
| `libz*.dylib` if present | zlib | 1.3.2 | Zlib |
| `libpng*.dylib` | libpng | 1.6.58 | Libpng-2.0 |

## Build And Test Dependencies

| Dependency | Scope | Declared in | License |
| --- | --- | --- | --- |
| doctest | C++ unit tests | `vcpkg.json` | MIT |
| pybind11 | Python trainer binpack loader build dependency | `trainer/pyproject.toml` | BSD-3-Clause |

## Python Trainer Dependencies

| Dependency | Scope | Declared in | License |
| --- | --- | --- | --- |
| PyTorch | local NNUE trainer and validation tooling | `trainer/pyproject.toml` | BSD-style |
| NumPy | local NNUE trainer and validation tooling | `trainer/pyproject.toml` | BSD-3-Clause |
| Hugging Face Datasets | optional FEN-pool extraction only | `trainer/pyproject.toml` optional extra `fen-pool` | Apache-2.0 |

The optional `Lichess/chess-position-evaluations` path is used only as a FEN
pool when the user explicitly runs the export command. LocalChessEngine does
not treat Stockfish/Lichess evaluation labels as primary training labels.

## System Libraries

macOS system frameworks and `/usr/lib` libraries are provided by Apple as part
of the operating system and are not redistributed by this project. They may
appear in `otool -L` output for the app or engine.
