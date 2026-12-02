# Alpha XClip

**Mastering clipper and multiband saturator** — VST3 & AU for macOS and Windows.

Alpha XClip makes tracks, buses and masters louder while keeping transients punchy. Choose from eight clipping
characters, from transparent to dirty, then split the signal into four bands or into Mid/Side. Oversampling goes
up to 32x, and the loudness meter follows EBU R128.

![Alpha XClip](docs/screenshot.png)

---

## Download

Get the latest version from the [**Releases page**](https://github.com/djfabiobachata/Alpha-XClip/releases/latest).

| File | Platform |
|---|---|
| `Alpha-XClip-vX.Y.Z-macOS.pkg` | macOS installer — VST3 + AU, Apple Silicon + Intel, macOS 10.13+ |
| `Alpha-XClip-vX.Y.Z-macOS.zip` | macOS, manual install |
| `Alpha-XClip-vX.Y.Z-Windows-Setup.exe` | Windows installer — VST3, 64-bit, Windows 10/11 |
| `Alpha-XClip-vX.Y.Z-Windows.zip` | Windows, manual install |

## Installation

### macOS
1. Open the `.pkg` installer. The first time, macOS may say it cannot verify the developer, because the installer
   is not notarized by Apple. In that case **right-click the .pkg → Open → Open**, or go to
   *System Settings → Privacy & Security* and click **Open Anyway**.
2. The plug-ins are installed to `/Library/Audio/Plug-Ins/VST3` and `/Library/Audio/Plug-Ins/Components`.
3. Restart your host and rescan plug-ins.

If you installed from the `.zip` instead, remove the quarantine flag once in Terminal:

```bash
sudo xattr -dr com.apple.quarantine "/Library/Audio/Plug-Ins/VST3/Alpha XClip.vst3"
sudo xattr -dr com.apple.quarantine "/Library/Audio/Plug-Ins/Components/Alpha XClip.component"
```

### Windows
Run `Alpha-XClip-vX.Y.Z-Windows-Setup.exe`, or copy the `Alpha XClip.vst3` folder to
`C:\Program Files\Common Files\VST3\`. If SmartScreen appears, click **More info → Run anyway**.

## Host compatibility

| Host | Format |
|---|---|
| FL Studio 20.8+ / 21 / 24 / 25 | VST3 (Windows & macOS) |
| Ableton Live, Cubase, Nuendo, Studio One, Reaper, Bitwig, Reason | VST3 |
| Logic Pro, GarageBand | AU |
| Adobe Premiere Pro, Adobe Audition | VST3 (Windows), VST3/AU (macOS) |
| DaVinci Resolve / Fairlight | VST3 (Windows), VST3/AU (macOS) |
| Final Cut Pro | AU |
| Vegas Pro | VST3 |

It supports mono, stereo and multichannel layouts of up to 8 channels, such as 5.1 or 7.1 in video editors. The
plug-in reports its latency to the host, so it stays in sync with picture and with other tracks.

**FL Studio:** *Options → Manage plugins → Find installed plugins*, then load **Alpha XClip** from the
*Effects* list into a mixer slot.

## Controls

### Drive
| Control | What it does |
|---|---|
| **Input** | Gain into the clipper (−24 to +36 dB). Turn it up to clip harder. |
| **Threshold** | Level where clipping starts (0 to −36 dBFS). |
| **Auto Gain** | Adds back the gain removed by the Threshold, so you can compare at a matched level. |
| **Softness** | Shape of the knee, from hard to very soft. In *Amp* mode it sets the drive. |

### Clip modes
| Mode | Character |
|---|---|
| **Smooth** | Clean, transparent soft clipping with a variable knee. |
| **Crisp** | Almost hard clipping. Very loud and punchy, best for drums and masters. |
| **Tube** | Asymmetric clipping with warm even harmonics. |
| **Tape** | Rounded saturation that compresses gently. |
| **Germanium** | Soft, early asymmetric diode clipping. Gritty but smooth. |
| **Silicon** | Firmer diode clipping that adds edge and presence. |
| **Broken** | A blown-speaker effect: asymmetric with fold-back. |
| **Amp** | Two-stage asymmetric drive, like a guitar amplifier. |

### Multiband
Turn on **Active** to split the signal into four phase-coherent bands (Low, Low-Mid, High-Mid, High). You can move
the three **X-Over** frequencies. Each band has its own clip mode, or **Off** to leave the band unclipped, and its
own **Drive**. **Final Clip** runs the summed bands through the main mode once more to catch peaks.

### Stereo
**Stereo** processes left and right. **Mid / Side** clips the mid and side signals separately. **Side Drive** pushes
more or less of the side signal into the clipper.

### Output
| Control | What it does |
|---|---|
| **Ceiling** | The absolute maximum output level (safety clip after everything else). |
| **Output** | Output gain. |
| **Mix** | Dry/wet blend for parallel clipping. |
| **Delta** | Plays only what the clipper removes, so you can hear exactly what you are cutting. |
| **Realtime OS** | Oversampling during playback (1x to 32x). 4x is a good default. |
| **Render OS** | Oversampling during export or bounce. *Same* uses the realtime setting. |
| **Filter** | *Linear Phase* is the cleanest. *Low Latency* is for tracking and live use. |

Latency always stays the same, whatever the realtime and render oversampling settings are. Your host's delay
compensation therefore stays correct when you export.

### Meters
- **Gain reduction** — analog-style needle showing how many dB are being clipped.
- **Loudness** — momentary, short-term and integrated LUFS (EBU R128 / ITU-R BS.1770). Click **Reset** to restart the integrated measurement.
- **In / Out** — peak meters with peak hold.
- **Clip scope** — scrolling waveform. The fuchsia area is the output. The white edge above it is what was clipped
  away. The dashed lines show the threshold.

### Presets, A/B and window size
- Click the preset name to open factory presets, your own presets, **Save preset…** and **Window size** (75 % – 200 %).
- The `<` and `>` arrows step through all presets.
- **A / B** stores two complete settings so you can compare them. **Copy** copies the current slot to the other one.
- User presets are saved as `.xclip` files in `Documents/Alpha XClip/Presets`.

Tips: double-click a knob to reset it. Hold **Ctrl** (Windows) or **Cmd** (macOS) while dragging for fine adjustment.

## Performance

The plug-in was built to stay smooth in large sessions and in video editors:

- **Audio:** no memory allocation and no locks on the audio thread. Processing runs in fixed-size internal chunks, so
  any host buffer size works, including FL Studio's variable block sizes. The default setting (4x oversampling)
  uses about 2 % of one CPU core at 48 kHz stereo.
- **Graphics:** static parts of the interface are drawn once and cached. The scope writes only new pixel columns
  into a ring buffer, without redrawing the whole display. Meters repaint only when their value actually changes.
  A single display-synced refresh, capped at 60 fps, drives all displays. On a typical frame the interface takes
  well under 1 ms.

Measured by the automated test suite (`Tests/TestMain.cpp`, 48 kHz stereo, % of one core):

| Setting | CPU |
|---|---|
| 1x | 0.2 % |
| 4x (default) | 1.9 % |
| 8x | 3.0 % |
| 32x | 9.0 % |
| 4x multiband | 3.0 % |
| 32x multiband | 21 % |
| GUI live-display repaint | ~0.6 ms per frame |

## Building from source

Requirements: CMake 3.22+, a C++17 compiler (Xcode 14+ / Visual Studio 2022), Git. JUCE is downloaded automatically.

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --target AlphaXClip_VST3      # add AlphaXClip_AU on macOS
```

Plug-ins are written to `build/AlphaXClip_artefacts/Release/`.

To build and run the tests and benchmarks:

```bash
cmake -B build -DALPHA_XCLIP_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --target AlphaXClipTests
./build/AlphaXClipTests_artefacts/Release/AlphaXClipTests
```

## Releases

Releases are fully automatic (GitHub Actions, `.github/workflows/build.yml`). Each push to `main` does the following:

1. Builds the macOS universal VST3 + AU and the Windows VST3.
2. Runs the test suite, `auval` and `pluginval` (strictness 7).
3. If the version in `VERSION` has no release yet, creates the `vX.Y.Z` tag and publishes a GitHub Release. It
   attaches the installers and zips, with notes taken from `CHANGELOG.md`.

To publish a new version: update `VERSION`, add a section to `CHANGELOG.md` and push.

## Credits

- Built with [JUCE](https://juce.com).
- Fonts: Anton, Anonymous Pro and Fira Sans, under the SIL Open Font License (see `Resources/Fonts`).
- VST is a registered trademark of Steinberg Media Technologies GmbH. Audio Units is a trademark of Apple Inc.

© Alpha. All rights reserved.
