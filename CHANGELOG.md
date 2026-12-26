# Changelog

All notable changes to Fruitcase. The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and versions follow [Semantic Versioning](https://semver.org/).

## [Unreleased]
### Added
- When an FL plugin crashes, Fruitcase's window says so and has a Reload button, which starts the plugin again with its settings
  from just before the crash. The window stayed black before, and the plugin couldn't be loaded again.

### Fixed
- A crashed FL plugin keeps its settings: saving the project after the crash stored the plugin without them, so it came back with
  its default settings. Projects already saved that way can't be repaired, but the preset's name is still shown.
- Automation could crash an FL plugin while its window was open (seen with Fruity Parametric EQ 2 and Edison).
- Removing a crashed FL plugin could crash the DAW.

## [0.1.5] - 2026-12-25
### Fixed
- The installer notices when a DAW still has Fruitcase loaded and offers to close it. It stopped with "DeleteFile failed; code 5"
  instead; if you see that in an older installer, close your DAW and click "Try again".

## [0.1.4] - 2026-12-25
### Added
- Fruitcase Instrument has a pitch bend range, from 1 to 48 semitones: "..." menu, "Pitch bend range". It's saved with the
  project. The default is 2, as before.
- The top bar shows the name and value of the knob you're moving in the FL plugin's window.
- Fruitcase Effect has a sidechain input. Pick the source in your DAW first, then set the FL plugin's own sidechain field to 1
  (Fruity Limiter, Vocodex, Transmitter, Transporter, Frequency Shifter's ring mod, …). Pressure also
  needs its Detector menu set to "Sidechain".
- Fruitcase Effect has three more stereo outputs, for FL plugins that send to other mixer tracks (Frequency Splitter, Fruity
  Send, Fruity Stereo Shaper, Transmitter). Output 1, 2 or 3 in the plugin is "Output 2", "Output 3" or "Output 4" in the DAW.

### Fixed
- EQUO and Multiband Delay react to their controls: moving the bands or Morph after loading changed neither EQUO's sound nor the
  moving lines in both plugins' windows. Projects in which you adjusted EQUO can sound slightly different now, as they would in FL.
- FLEX no longer keeps the computer keyboard to itself after you click a preset or the library, so you can go on playing
  notes with it in the DAW. Typing in FLEX's search field works as before.
- A rare crash when an FL plugin was removed and another one added right after.
- Dragging a sample out of Edison into the DAW works. The DAW got the name of a file that didn't exist ("cannot be read").
  The files are kept in `%APPDATA%\Fruitcase\Recordings`; don't delete them while a project uses them.
- FLEX presets from the newer packs (Core 808s, Core Synths) have sound. They were silent, and so was every preset picked
  after one of them.
- FLEX shows the sound packs you downloaded in FL Studio. It uses FL Studio's own FLEX folder now, so packs and favourites are
  the same in both; packs downloaded with FLEX in Fruitcase are moved there. Bought packs aren't tested yet.

## [0.1.3] - 2026-12-24
Clicking the piano, the Transistor Bass work, the 128 slots and the fix for short gaps were contributed by
[davidcito303](https://github.com/davidcito303). Thank you!

### Added
- Clicking the piano inside an FL plugin's window (FL Keys, Harmor, Sawer, Sytrus, …) plays the note.
- An icon for the installer and the plugins.

### Changed
- Transistor Bass gets its own handling of pitch, tempo, song time and panning, and a soft saturation of its output.
- 128 automation slots instead of 64, so Ableton no longer fills its device panel with empty ones. To add a knob to the
  panel, switch on "Configure" there and move the knob in the plugin. Existing projects
  keep their assigned knobs. If you open a project saved with this version in 0.1.2 or older, the knobs aren't
  assigned there.

### Fixed
- ZGameEditor Visualizer shows its visuals; the picture stayed black, with a "Could not load effect" message for each effect.
- FLEX plays again with FL Studio 26.2.3, where it no longer found its sound packs.
- Short gaps in the sound while a plugin is being edited: Fruitcase now waits up to 2 ms for the plugin.

## [0.1.2] - 2026-12-23
### Fixed
- Notes played at the moment the DAW saved the project or a preset was loading could get lost or hang. They are now
  played as soon as the plugin is ready.
- Arpeggiators, sequencers and tempo-synced effects could restart or drift: almost every note made Fruitcase tell the
  plugin that the song position had jumped.
- Sawer, Sakura, Minisynth, GMS and Morphine play.
- GMS, Minisynth, Morphine and Toxic Biohazard show their presets, both in Fruitcase's preset menu and in the menu
  inside the plugin's window.
- DAW automation of GMS, Morphine, Minisynth and Toxic Biohazard jumped to the maximum instead of following the curve.

### Changed
- Wasp and Wasp XT are no longer in the plugin list: they have no 64-bit version, and FL Studio 2026 only ships a
  placeholder for them. Projects that contain one still open.

### Known limitations
- The demo versions of Sakura, Sawer, PoiZone, GMS, Morphine and Toxic Biohazard don't take back a saved sound: when you
  reopen the project, they start with their default sound. That's a limit of the plugin's demo.

## [0.1.1] - 2026-12-23
### Fixed
- FL instruments played every note five octaves too high. Middle C is now middle C. If you moved your notes down to
  make up for it, move them back up after updating.
- Notes for plugins that use FL's older note format (SimSynth, Fruity DrumSynth Live).
- FPC finds its factory samples.
- Held notes could keep sounding after the DAW stopped (Kepler).

### Added
- Update button: Fruitcase looks for a new version on GitHub at most once a day when its window is opened, and can
  download and start the installer. The new "..." menu checks at once or switches the daily check off.
- FL Keys, FPC and Fruity DrumSynth Live play and are in the plugin list. A new one starts with its default preset.

### Known limitations
- Sawer, Sakura, Minisynth, Wasp and Wasp XT may stay silent; GMS and Morphine may need a preset loaded first.

## [0.1.0] - 2026-12-15
### Added
- Fruitcase Instrument and Fruitcase Effect as VST3 and CLAP plugins for Windows (64-bit).
- Hosts the FL Studio plugins from your own FL Studio installation: 138 of FL Studio 2026's 141 load. Older FL
  versions (20 and up) may work but haven't been tested.
- FL plugin editor inside the DAW, FL preset browser, saving presets to FL's user preset folder.
- FL parameters exposed as DAW-automatable parameters: 64 slots, each taken by an FL knob the first time it's
  moved. Knob moves in the FL editor can be undone in the DAW.
- Settings and the preset name saved with the DAW project. A project whose FL plugin is missing keeps
  its settings unchanged.
- Sustain pedal for FL generators. MIDI controllers (mod wheel, aftertouch, ...) reach the FL plugins that read
  MIDI themselves (Fruity LSD, Pitcher, ...); for the others, map the controller to a Fruitcase parameter in the DAW.
- Windows installer (unsigned).

### Known limitations
- A crashing FL plugin can crash the DAW.
- FL Keys, FPC and Fruity DrumSynth Live don't play yet and are hidden.
- In Ableton, several moves of the same knob in a row are undone together as one step.
- Only knob-style FL parameters can be undone in the DAW. Edits that aren't parameters (envelope and
  curve drawing, sample loads) are part of the plugin's saved state but not of the DAW's undo history.

[Unreleased]: https://github.com/MauriceVanMental/Fruitcase/compare/v0.1.5...HEAD
[0.1.5]: https://github.com/MauriceVanMental/Fruitcase/compare/v0.1.4...v0.1.5
[0.1.4]: https://github.com/MauriceVanMental/Fruitcase/compare/v0.1.3...v0.1.4
[0.1.3]: https://github.com/MauriceVanMental/Fruitcase/compare/v0.1.2...v0.1.3
[0.1.2]: https://github.com/MauriceVanMental/Fruitcase/compare/v0.1.1...v0.1.2
[0.1.1]: https://github.com/MauriceVanMental/Fruitcase/compare/v0.1.0...v0.1.1
[0.1.0]: https://github.com/MauriceVanMental/Fruitcase/releases/tag/v0.1.0
