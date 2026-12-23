# Changelog

## 0.1.0 (milestone 1 of 1, built 2026-12-22, tested in Logic 2026-12-23)

- **Tested in Logic on both Macs** (M4 Mac mini, macOS Tahoe, Logic Pro 11.2.2; Intel Mac, macOS 12.7.8, Logic Pro 10.7.8): every
  step of the test list works as described. No fix was needed. The list is in the README.

- First build. AU MIDI effect (type `aumi`) and VST3, no audio buses, no latency. Codes `Quax` / `Pdot`.
- **The loop**: four stages, one moving at each step (Module) or all at once (Classic), with a Linear and a Nonlinear way back from
  stage 4 to stage 1. Counted in whole numbers, so Apple Silicon and Intel give exactly the same notes.
- **The sources**: LFO, the keys you play, both added, or a fixed random row, with Level and Offset.
- **Four voices** in one of 28 scales, or its triad or seventh; each with its own switch, octave, velocity and channel.
- **The same place plays the same notes**: everything is worked out from the last restart, with the settings of now.
- **CC**: the four stages as 14-bit CC on channel 9, off at first, and the Quids Axonanon Mapper for Scripter.
- **Into Vates IV**: tested in a chain with its real engine.
- **Presets**: Init and twelve.
- **The panel** as approved in the draft (2026-12-22), in the look of Anamnesis 0.3.1.
- The complete control list (43 controls) is stored in `check/golden/layout-0.1.0.txt`.
