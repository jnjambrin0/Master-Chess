# Release Compliance Checklist

This checklist is the release packaging gate for macOS v0.2 and later.

## Local v0.3 review build

Publishing the source tree is separate from distributing an app or DMG. For a local
package, first build [Release](../../README.md#quick-start) and make sure the vcpkg
downloads include the corresponding dependency sources. Use Python 3.11 or newer,
`zstd` and the macOS packaging tools. The unsigned mode skips Developer ID discovery
and submission to Apple.

```sh
python3 tools/package_macos_release.py --unsigned --skip-build \
  --out-dir build/release-package/review --compliance-dir build/compliance/review
```

The packaging script runs the compliance check. Signing and Gatekeeper are optional
diagnostics for this local build. The mounted DMG, packaged bench and GUI smoke tests
are required. The app dynamically links Qt Core, Gui, Widgets and Svg. Qt Test and
qttools/Linguist are build-time dependencies. The legal archive includes their upstream
source inputs and libpng provenance. The English and Spanish catalogs and piece SVGs
are original MIT-licensed work. Record the source revision, package hashes and
verification results together for each build.

Inspect required report records for staged and mounted bench (18417), staged and mounted GUI
smokes, mount metadata and detach. A zero exit from hdiutil without parsed mount metadata is a
failure. The parser separates plist stdout from stderr warnings; mounted checks always detach
on exceptions and GUI smokes use isolated temporary QSettings. Run the packaging policy tests:

```sh
python3 tools/package_macos_release_test.py
```

## Legal Inputs

- `LICENSE` exists and records the project MIT license.
- `COPYING.LGPL-3.0.txt` and `COPYING.GPL-3.0.txt` exist.
- `NOTICE` and `THIRD_PARTY_NOTICES.md` are current.
- `docs/compliance/privacy.md` documents local-first behavior.
- `docs/compliance/qt-relink.md` documents replacement/relink steps.
- The release compliance package includes vcpkg copyright/SPDX files and source
  archives for Qt and redistributed dependency sources.

## Supply Chain

- `vcpkg.json` declares C++ dependencies.
- `trainer/pyproject.toml` declares Python runtime and optional dependencies.
- `python3 tools/build_compliance_package.py --check` passes.
- Every bundled non-system dylib in `Contents/Frameworks` or `Contents/PlugIns`
  is listed in `THIRD_PARTY_NOTICES.md`.
- `otool -L` shows the CLI engine links only macOS system libraries.
- `otool -L` shows the GUI links Qt dynamically from `@executable_path`.

## Signing And Notarization

Use a Developer ID Application identity and a local notarytool keychain profile.
Do not store Apple passwords, app-specific passwords, API keys, or notary logs
with secrets in the repository.

```sh
security find-identity -v -p codesigning
xcrun notarytool store-credentials localchessengine-notary \
  --apple-id "<apple-id>" \
  --team-id "<TEAMID>"
python3 tools/package_macos_release.py \
  --identity "Developer ID Application: <Name> (<TEAMID>)" \
  --notary-profile localchessengine-notary
```

The packaging script signs nested code explicitly before signing the app bundle.
Use `--deep` only for verification, not as a substitute for explicit nested
signing.

## Verification

- `codesign --verify --deep --strict --verbose=2 LocalChessEngine.app` passes.
- `spctl --assess --type execute --verbose LocalChessEngine.app` passes after
  notarization.
- `xcrun stapler validate <dmg>` passes.
- The DMG mounts.
- `LocalChessEngine.app/Contents/MacOS/localchessengine bench` passes from the
  packaged app.
- `LocalChessEngine.app/Contents/MacOS/localchessengine_gui --smoke-exit`
  passes from the packaged app.
- Record commands, hashes, outcomes and the notarization submission identifier
  in the release log. Exclude credentials and private paths.

## Rollback

If verification fails, hold the binary release. Preserve the diagnostics, resolve the
code or account issue and repeat the affected checks before distributing the DMG.

## References

- Qt LGPL obligations: https://www.qt.io/development/open-source-lgpl-obligations
- Qt licensing: https://doc.qt.io/qt-6/licensing.html
- Qt macOS deployment: https://doc.qt.io/qt-6/macos-deployment.html
- GNU LGPLv3: https://www.gnu.org/licenses/lgpl-3.0.en.html
- vcpkg SBOM/SPDX: https://learn.microsoft.com/en-us/vcpkg/reference/software-bill-of-materials
- Apple Developer ID certificates: https://developer.apple.com/help/account/certificates/create-developer-id-certificates/
- Apple notarization: https://developer.apple.com/documentation/security/notarizing-macos-software-before-distribution
- Apple code signing: https://support.apple.com/guide/security/app-code-signing-process-sec3ad8e6e53/web
