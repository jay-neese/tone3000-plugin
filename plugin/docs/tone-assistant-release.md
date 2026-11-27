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

The local packaged build is kept in `output/TONE-3000-tone-assist/`.
Launch `TONE3000.exe` there. This ignored folder is not included in Git.

Copy the entire VST3 bundle when installing. This fork retains the original
plug-in identity, so avoid scanning the original and custom VST3 together.
Use a separate custom plug-in folder when evaluating it in a DAW.

## Validation recorded on November 25, 2026

### Upstream audio parity

The fork retains the audio engine, ASIO/device integration, processor backend,
audio defaults, build configuration and pinned DSP dependencies from upstream
commit `659d168b804494efc7b6b3fbed7348783f8ef28f`. Verify this invariant with
`./script/check-audio-parity.ps1` (requires initialized submodules).
The assistant uses the same backend operations as the original controls.
Its separate HTTP transport uses one low-priority worker, created on the
first request; the original catalog transport retains its upstream defaults.

Source parity does not establish bit-identical output to an installed upstream
binary built with a different toolchain, or guarantee freedom from audio
dropouts. Comparisons require the same capture/preset, gains, audio device,
sample rate and buffer size. The assistant does not override driver settings.

### Completed checks

- Release Standalone, VST3 and UiTestbed builds succeeded on Windows.
- Upstream DSP suite: 269 tests passed after the audio-parity rebuild.
- Full native UI self-test run: 192 test cases, zero failures.
- After the assistant HTTP scheduling change, the full UI rerun reported one
  failure in a mouse-drag scroll assertion; the assistant cases passed. An
  isolated scroll-suite rerun passed that assertion but failed text selection
  in another gesture test. This desktop gesture-test instability remains
  unresolved; the latest UI run is not reported as fully passing.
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

## November 26, 2026: saved conversations

Added local conversation history with open/delete actions, a fresh-chat
action that preserves history, and collapsed **API settings** on startup.
Standalone, VST3 and UiTestbed Release builds succeeded; all 16 ToneChat
test cases passed, including history persistence across editor recreation,
continuation, deletion, malformed-file rejection, credential exclusion and
initial settings visibility. The upstream audio-parity check passed.
The unrelated desktop gesture tests were not rerun for this assistant-only
change; their previously documented limitation remains.

## Publishing

The November 26 usage-logging update also passed all 19 ToneChat tests,
including cached-input and cache-write cost accounting, missing usage,
late cancellation replies and exclusion of keys/conversation content.
Standalone and VST3 Release packages were rebuilt and hash-verified; the
upstream audio-parity check passed. Usage logs are local only, with no new UI.

Publish source through Git. `build/`, `libs/`, `output/`, local environment
files, credentials and test reports are excluded. Keep the upstream license
and third-party notices. Packaged executables belong in release assets,
not the source tree; no binary release is included by committing this fork.

The inherited multi-platform build workflow is manually dispatched and
uses upstream signing and packaging configuration. Publishing the source
does not establish a signed installer or a validated multi-platform release.
