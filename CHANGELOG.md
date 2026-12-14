# Changelog

## 1.0.1

- **Fixed: the plug-in could stop working after a while.** After some minutes of use it could go silent (or stop processing) until it was removed from the track and inserted again. The cause was an invalid value (NaN / Inf, for example from the host or another plug-in) getting stuck inside the processing. Invalid input is now cleaned, and if anything goes wrong inside, the plug-in resets itself within one audio block and keeps working.

## 1.0.0

First release of **Alpha XClip**.

- 8 clipping modes: Smooth, Crisp, Tube, Tape, Germanium, Silicon, Broken, Amp
- Variable softness / character control
- Input, Threshold (with Auto Gain), Ceiling, Output, Mix and Delta listening
- 4-band phase-coherent multiband clipping with a mode and drive per band, plus optional final clip
- Stereo or Mid/Side processing with Side Drive
- Oversampling 1x to 32x, with a separate setting for offline rendering and constant latency
- Linear Phase or Low Latency oversampling filters
- EBU R128 loudness meter (momentary, short-term, integrated), gain-reduction meter, input/output peak meters
- Scrolling clip scope that shows exactly what is being clipped
- A/B comparison, 15 factory presets, user presets
- Resizable interface (75 % to 200 %)
- Mono, stereo and up to 8-channel layouts for video editors
- VST3 and AU for macOS (Apple Silicon + Intel), VST3 for Windows
