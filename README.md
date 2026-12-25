# Fruitcase

<img src="docs/images/icon.png" alt="Fruitcase icon: a suitcase with a fruit on it" width="120">

[![CI](https://github.com/MauriceVanMental/Fruitcase/actions/workflows/ci.yml/badge.svg)](https://github.com/MauriceVanMental/Fruitcase/actions/workflows/ci.yml)
[![Release](https://img.shields.io/github/v/release/MauriceVanMental/Fruitcase?include_prereleases)](https://github.com/MauriceVanMental/Fruitcase/releases)
[![License: AGPL-3.0](https://img.shields.io/badge/license-AGPL--3.0-blue)](LICENSE)

Use the FL Studio plugins installed on your computer (Sytrus, Harmor, FLEX, the Fruity effects, …) in any
DAW, as VST3 or CLAP plugins.

![Harmor and Gross Beat running in Ableton Live 12 through Fruitcase](docs/images/ableton.png)

* **Fruitcase Instrument** hosts an FL generator.
* **Fruitcase Effect** hosts an FL effect.

Fruitcase uses your own FL Studio installation. It ships no Image-Line files and never
patches or fakes a plugin's licence checks.

## Requirements
* Windows 10 or 11, 64-bit
* FL Studio, installed on the same computer. Tested with FL Studio 2026; older versions (20 and up) may work
* A DAW that loads VST3 or CLAP plugins

## Install
1. Download `Fruitcase-Setup-<version>.exe` from [Releases](https://github.com/MauriceVanMental/Fruitcase/releases).
2. Close your DAW.
3. Run the installer. It isn't code-signed, so SmartScreen may warn you: click **More info**, then **Run anyway**.
4. Open your DAW, rescan plugins, and add **Fruitcase Instrument** or **Fruitcase Effect** to a track.

The plugins go to `C:\Program Files\Common Files\VST3` and `...\CLAP`. To remove them, uninstall
Fruitcase from Windows Settings → Apps.

## Updates
From v0.1.1 on, Fruitcase tells you when there's a new version: an **Update** button appears in its window. It downloads
the installer and checks that the file is intact; then save your project and start the installer from the same button.
Versions before v0.1.1 have to be updated by hand from [Releases](https://github.com/MauriceVanMental/Fruitcase/releases).

To look for updates, Fruitcase asks GitHub for its list of releases when you open its window, at most once a day.
It sends nothing about you or your projects, but GitHub sees your IP address, as with any website. You can switch this
off in the **...** menu.

## Usage
* Pick an FL plugin from the list at the top. Its own editor opens below.
* Browse FL's presets with the preset menu or the arrows. **Save** writes a preset to FL's user preset
  folder, so FL Studio sees it too.
* Move a knob in the FL plugin's window and it appears as an automatable parameter in your DAW (up to 128 per
  plugin, in the order you first touch them). In Ableton, switch on **Configure** in the device panel first, then move
  the knob, to add it to the panel.
* Fruitcase Instrument: the **...** menu sets the pitch bend range (2 semitones unless you change it).
* Fruitcase Effect has a sidechain input: pick the source in your DAW first, then set the FL plugin's own sidechain field
  to 1. Pressure also needs its Detector menu set to "Sidechain".
* Fruitcase Effect has three extra stereo outputs. Output 1, 2 or 3 in the FL plugin is "Output 2", "Output 3" or
  "Output 4" in the DAW.
* Everything is saved with your DAW project. If the FL plugin is missing when a project opens, Fruitcase
  shows a message and keeps the settings unchanged.

## Status (2026-12-25)
Beta: the current version is v0.1.5. Tested in Ableton Live 12. DAW knobs and automation move FL parameters correctly, and undo (Ctrl+Z) of FL
knob moves works. Sustain pedal support is new and not tested in a DAW yet. 138 of FL Studio 2026's 141 plugins load.

v0.1.0 played FL instruments five octaves too high, so please update. If you moved your notes down to make up for it,
move them back up afterwards. See the [changelog](CHANGELOG.md) for what changed.

Known limitations:
* An FL plugin that crashes can take the DAW down with it. Save often.
* Wasp and Wasp XT can't work: they have no 64-bit version.
* The demo versions of some FL plugins (Sakura, Sawer, PoiZone, GMS, Morphine, Toxic Biohazard) don't take back a saved
  sound: when you reopen the project, they start with their default sound. That's a limit of the plugin's demo.
* The mod wheel and other MIDI controllers only reach FL plugins that read MIDI themselves (Fruity LSD, Pitcher).
  For the others, map the controller to a Fruitcase parameter in your DAW, like "Link to controller" in FL.
* ZGameEditor Visualizer's picture can go black after playing for a while.
* Undo (Ctrl+Z) in Ableton: several moves of the same FL knob in a row are undone together as one step.
* macOS isn't supported yet.

See the [roadmap](docs/ROADMAP.md) for what's next, and [Issues](https://github.com/MauriceVanMental/Fruitcase/issues)
to report a problem.

## Building
See [CONTRIBUTING.md](CONTRIBUTING.md). In short, with Visual Studio 2022 Build Tools, CMake and Ninja installed:

```
tools\build.cmd
```

## Documentation
* [Architecture](docs/ARCHITECTURE.md): layers, parameters, saved state format
* [FL plugin interface](docs/SDK.md): how FL plugins are hosted, and the undocumented behaviour they need
* [Roadmap](docs/ROADMAP.md)
* [Changelog](CHANGELOG.md)

## Credits
Thank you to everyone who contributes to Fruitcase:
* [davidcito303](https://github.com/davidcito303): the piano inside FL plugins' windows, Transistor Bass, fewer gaps in the
  sound while editing a plugin, and 128 automation slots

Want to help? See [CONTRIBUTING.md](CONTRIBUTING.md).

## Support
Fruitcase is free and will stay free. If you'd like to say thanks, you can [leave a tip on Ko-fi](https://ko-fi.com/somewhatpaid).
It's completely optional and doesn't unlock anything. Bug reports and testing help just as much.

## License
[AGPL-3.0](LICENSE).

Fruitcase is not affiliated with or endorsed by Image-Line. FL Studio is a trademark of Image-Line.
