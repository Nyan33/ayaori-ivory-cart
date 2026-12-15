# Ivory Cart

A SoundFont 2 instrument for [Ayaori](https://github.com/Nyan33/ayaori).
Click the cartridge to choose a bank and audition its programs. The four physical
controls set volume, pan, cutoff and resonance. The blue Expansion Pak opens
the tuning, envelope and voice controls.

![Ivory Cart with the cartridge inserted and the Spun Glass program selected](docs/screenshots/ivory-cart.png)

*The running companion window in the standalone Qt test host on Linux, rendered
from the bundled 3D scene. The test host generated the two demonstration programs.
This is not a screenshot of Ayaori Studio.*

[Windows x64 ZIP · v1.0.0](https://github.com/Nyan33/ayaori-ivory-cart/releases/download/v1.0.0/IvoryCart-1.0.0-windows-x86_64.zip)
· [SHA-256](https://github.com/Nyan33/ayaori-ivory-cart/releases/download/v1.0.0/IvoryCart-1.0.0-windows-x86_64.zip.sha256)
· [Release notes](https://github.com/Nyan33/ayaori-ivory-cart/releases/tag/v1.0.0)
· [Installation](INSTALL.md)

**Check your host first.** This is an optional AyPlug 2 instrument, not a VST,
a preinstalled sound library or an executable. It needs MIDI and `AY_MEDIA_V2`.
Studio builds that [reject media instruments](https://github.com/Nyan33/ayaori/blob/0ca157ee205f407e7f23bb5d0ba503bb8f6b84e4/desktop/ay_runtime.cpp#L135)
cannot load it. The editor uses Qt 6 Widgets and the optional
[media bridge](sdk/ay_editor_media_v1.h) for cartridge operations. The
[Ayaori SDK](https://github.com/Nyan33/ayaori-plugin-sdk) reference host can
render the instrument offline without a GUI. No SoundFont is supplied.

## Play

| Cartridge | Expansion Pak |
|:--|:--|
| ![Open cartridge showing program search and audition](docs/screenshots/cartridge.png) | ![Expansion Pak showing Tune, Attack, Release and Voices](docs/screenshots/expansion-pak.png) |
| Click the cartridge, choose **Open SF2…**, then filter by name or bank:program. Click ▶ or right-click to preview without changing your sound. Select a row to insert it. | Click the blue pack or the gear. Use **Tune** for ±12 semitones, **Attack** for an extra 0–500 ms, **Release** for 10–400% of the bank's release, and **Voices** for 8, 16, 32 or 64 sample voices. |

- Drag a dial vertically or use the wheel. Hold Shift for finer control.
  Double-click a dial to reset it. Hold the display or Space to audition A4.
- Tab moves between controls. Arrow keys edit a dial and Home resets it.
  Enter opens the focused control. In the program list, Space previews and
  Enter selects. Escape dismisses the active sheet or cancels an edit.
- The host binds an uncompressed, non-ROM SF2 (up to 256 MiB). The instrument
  stays silent without it. A saved patch remembers the bank's SHA-256, not
  its path or audio. A missing bank needs the same file to relink.
- The parser supports the SF2 2.0–2.04 PCM base layer, key/velocity zones,
  sample loops, envelopes, exclusive classes and up to eight matching layers
  per key/velocity in bank order. Sample voices share the selected voice limit.
  This is not a complete implementation of every SF2 modulator or effect.

## Build and run the test host

Use CMake 3.20+, a 64-bit C++20 toolchain, and Qt 6.5+ Widgets and Test.
Use the same Qt runtime and compiler ABI as your host. For local audio audition,
install Qt Multimedia and configure with `-DIVORY_LAB_AUDIO=ON`; without it the
test host renders preview audio offline. Python 3.9+ enables package tests.
Download **Source code** next to the binary on the [release page](https://github.com/Nyan33/ayaori-ivory-cart/releases), or check out that exact tag. The installed bundle's SOURCE.txt also links to the exact source commit. Build from the extracted source tree; no source is required to run the binary.

Windows x64, Visual Studio 2022 (put the matching Qt bin folder on PATH):

```powershell
cmake -S . -B build -A x64 -DCMAKE_PREFIX_PATH="$env:QTDIR"
cmake --build build --config Release --parallel 2
ctest --test-dir build -C Release --output-on-failure
.\build\Release\test_editor.exe .\build\Release\IvoryCart.ayplug --interactive
```

Local Linux x86-64 build:

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 2
ctest --test-dir build --output-on-failure
./build/test_editor ./build/IvoryCart.ayplug --interactive
```

Pass `--bank /path/to/your.sf2` alongside `--interactive` to open a local
bank. The test host demonstrates the plug-in, not project editing or recording.
Use `-DIVORY_EDITOR=OFF` for processor-only tests without Qt; that build
cannot be used for a release.

## Integration and distribution

- Module: `org.ayaori.ivory-cart`, ABI 2, MIDI in, two audio outputs, sample
  rates 8–192 kHz. Parameter IDs and ranges: [contract](dsp/contract.hpp).
  Automate 9401–9407 in the audio block. Voice limit (9408) and the packed
  program number (9409, `bank * 128 + program`) are discrete control edits.
- Parse and bind media on a preparation thread. Load the saved IVC2 state
  and bind its matching bank before playback. For a deliberate bank change,
  build a fresh instance, bind the new file and restore compatible controls.
  Keep older playback objects alive until the audio thread releases them.
- Load an approved editor and its checked runtime resource separately from the
  processor. A host with the media bridge uses `ayaori_editor_media_v1`.
  Hosts using only the base editor factory handle bank selection themselves.
- The release workflow tests the extracted bundles on native Windows and Linux
  x64 runners. A new matching version tag publishes both binary ZIPs and their
  SHA-256 files after verification. The ZIP contains the intact **IvoryCart.ayplug/**
  directory with notices, not an embedded source tree.
- To package locally, use a checkout of the exact source tag or extract that
  release's **Source code**. The archive records its exact source commit, so
  neither building nor packaging it requires a Git checkout. Run
  `python tools/package.py build/Release/IvoryCart.ayplug windows-x86_64 dist`
  on Windows or `python3 tools/package.py build/IvoryCart.ayplug linux-x86_64 dist`
  on Linux, using a fresh output directory. Previously published 1.0.0 ZIPs
  retain their original contents.

## Licenses

Original plug-in code, editor media extension and tools: [AGPL-3.0-only](LICENSE). Imported
[Ayaori sources](third_party/ayaori/ORIGIN.md), imported SDK declarations and
[build helpers](sdk/vendor/ORIGIN.md): [GPL-3.0-only](LICENSES/GPL-3.0-only.txt).
The [runtime GLB](resources/ivory/NOTICE) and [screenshots](docs/screenshots/NOTICE)
are CC BY-SA 4.0. See [NOTICE](NOTICE). Bring your own licensed SoundFonts.
