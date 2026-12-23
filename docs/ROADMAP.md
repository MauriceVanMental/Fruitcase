# Roadmap

What's planned for Fruitcase, roughly in order. See the [changelog](../CHANGELOG.md) for what has shipped.

## Next
* **Silent instruments**: Sawer, Sakura, Minisynth, Wasp, Wasp XT, GMS and Morphine load but may play nothing.
* **Crash protection**: run FL plugins in a separate process, so a crashing plugin can't take the DAW down.
  The track would go silent and offer a Reload button instead.
* **More DAWs tested**: Reaper, Bitwig, Cubase, Studio One and FL Studio itself (Ableton Live works today).
* **Converter for projects from the first Fruitcase build** (older FLBR v2 states; Fruitcase already reads them).

## Later
* macOS (FL plugin loading and editor embedding; needs a Mac to test on).
* AAX for Pro Tools (needs Avid signing).

## Done
* **v0.1.1** (2026-12-23): correct note pitch, FL Keys, FPC and Fruity DrumSynth Live play, update button.
* **v0.1.0**, the first public beta (2026-12-15).
* VST3 and CLAP plugins: Fruitcase Instrument and Fruitcase Effect.
* 138 of FL Studio 2026's 141 plugins load and save their state with the DAW project (some instruments stay silent, see above).
* FL presets: browse, and save into FL's own user preset folder.
* DAW parameters and automation for FL knobs, with undo.
* Sustain pedal, and MIDI controllers for FL plugins that read MIDI.
* Windows installer, and an update button in the plugin window.
* pluginval (strictness 10) and clap-validator checks; CI on every push.
