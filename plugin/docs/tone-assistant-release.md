# Tone Assistant fork: build and validation

This fork preserves the upstream MIT license and attribution. It adds a
native OpenAI-powered assistant; it does not bundle an OpenAI API key,
TONE3000 account, downloaded tone library or prepaid API credits.

## Building on Windows

Follow the root README for compiler prerequisites, submodules and the
TONE3000 publishable OAuth client ID. Configure that ID before building.
The OpenAI key is entered at runtime, never at build time.

```powershell
git submodule update --init --recursive
cmake -S . -B build -DT3K_BUILD_UI_TESTBED=ON -DBUILD_AAX=OFF -DBUILD_CLAP=OFF -DBUILD_LV2=OFF
cmake --build build --config Release --target TONE3000_Standalone TONE3000_VST3 UiTestbed
```

For ASIO, also pass `-DASIO_SDK_PATH=<SDK directory>` when configuring;
see [ASIO setup](tone-assistant.md#windows-asio-builds). Without the SDK,
the Windows standalone builds without ASIO support.

Outputs:

- `build/plugin/TONE3000_artefacts/Release/Standalone/TONE3000.exe`
- `build/plugin/TONE3000_artefacts/Release/VST3/TONE3000.vst3`

Copy the entire VST3 bundle when installing. This fork retains the original
plug-in identity, so avoid scanning the original and custom VST3 together.
Use a separate custom plug-in folder when evaluating it in a DAW.

## Validation recorded on November 25, 2026

- Release Standalone, VST3 and UiTestbed builds succeeded on Windows.
- Full native UI self-test run: 192 test cases, zero failures.
- Saved-key restoration, verification and Luna default selection checked
  in the standalone and hosted editor.
- Custom VST3 scanned and opened on an audio track in Ableton Live 12 Lite.
- Standalone guitar playback and tone requests were tested by the user.

A live assistant request and guitar playback inside Ableton remain a manual
acceptance check. The host test verified loading and editor startup only.
macOS, Linux and iOS have not been validated for the assistant changes;
persistent key storage is currently Windows-only.

The test-runner setup crash was fixed by beginning a test before fixture
assertions. Self-test crashes now write a stack trace instead of opening
the Windows just-in-time debugger.

Run native UI tests from the repository root on an interactive desktop,
without interacting with other windows during gesture tests:

```powershell
& ./build/plugin/ui/testbed/UiTestbed_artefacts/Release/UiTestbed.exe --selftest --report build/ui-tests.txt
```

These tests use fixtures and do not access the saved OpenAI credential.

## Publishing

Publish source through Git. `build/`, `libs/`, `output/`, local environment
files, credentials and test reports are excluded. Keep the upstream license
and third-party notices. Packaged executables belong in release assets,
not the source tree; no binary release is included by committing this fork.

The inherited multi-platform build workflow is manually dispatched and
uses upstream signing and packaging configuration. Publishing the source
does not establish a signed installer or a validated multi-platform release.
