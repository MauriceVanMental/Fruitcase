# Contributing

Bug reports and pull requests are welcome. For anything bigger than a fix, open an issue first so we can
agree on the approach.

## Ground rules
* **No licence circumvention.** Fruitcase never patches, spoofs or bypasses Image-Line's registration or
  demo checks. Pull requests that do will be closed.
* **Saved projects must keep loading.** Changes to the saved state format (`src/state`) must read every
  older version, and plugin IDs never change.
* Windows is the main platform. macOS is compile-checked in CI only, until someone can test it.

## Credit and licence
* **You keep the copyright to your code.** By opening a pull request you agree to publish that code under
  Fruitcase's licence, [AGPL-3.0](LICENSE). There is nothing to sign, and no rights are handed over.
* **You stay the author.** Pull requests are merged with you as the commit author. If your code is ported or
  reworked by someone else, you are named as author or co-author of that commit.
* For GitHub to credit you, commit with an email address linked to your account. GitHub's private `noreply`
  address works.
* User-visible contributions are credited by name in the changelog and release notes. Say so if you'd rather
  not be named, or prefer another name.
* **Only submit code you may publish.** Name the source and licence of anything you didn't write. No Image-Line
  files, and no code copied or decompiled from their products.
* You only need to share what you want to contribute. Have a similar project of your own? Open an issue
  describing what it does better, then send the improvements as small, separate pull requests.

## Build
Requirements: Visual Studio 2022 Build Tools (C++ workload), CMake 3.22+, Ninja, Git. To test the result
you need FL Studio installed (tested with FL Studio 2026; 20 and up may work).

```
tools\build.cmd             configure, build Release into build\, run the tests
tools\install.cmd           as administrator, DAW closed: copy the VST3 and CLAP plugins into the system folders
tools\package.cmd           build, test and make dist\Fruitcase-Setup-<version>.exe (needs Inno Setup 6)
```

Build output is short; full logs are in `build\logs\` (add `-v` for full output). Dependencies (JUCE,
clap-juce-extensions, the FL SDK headers) are fetched at configure time. The version is set once, in
`project(Fruitcase VERSION ...)` in `CMakeLists.txt`.

## Layout
| Folder        | What it is                                                          |
|---------------|---------------------------------------------------------------------|
| `src/state`   | saved state and `.fst` preset formats, no dependencies              |
| `src/flhost`  | hosts FL plugins (Windows implementation in `win/`), no JUCE        |
| `src/update`  | update check and installer download (JUCE, no UI)                    |
| `src/plugin`  | the VST3/CLAP plugins: JUCE processor, editor, parameters           |
| `tests`       | state, host and update tests (run by ctest), legacy fixtures        |
| `tools`       | build scripts, `flprobe`, diagnostics (`tools/diag`)                |
| `installer`   | Inno Setup script for the Windows installer                         |

Read [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) first, and [docs/SDK.md](docs/SDK.md) before touching
`src/flhost`: FL 2026 plugins need host behaviour the public SDK doesn't document.

## Testing and debugging
* `build\flprobe.exe "<plugin>"` hosts one FL plugin without a DAW: it loads it, renders a note, round-trips
  its state and prints a stack trace if it crashes. Options are listed at the top of `tools/flprobe/main.cpp`.
* `tools\diag\probe_all.ps1` probes every installed FL plugin; `tools\diag\pluginval.ps1` runs pluginval or
  clap-validator. See [tools/diag/README.md](tools/diag/README.md).
* CI builds and runs the tests on every push and pull request. It has no FL Studio, so also test with real
  FL plugins and say which ones (and which DAW) in the pull request.
