# Image-Line FL plugin SDK

FL Studio's native plugins (e.g. `Sytrus_x64.dll`) export a single entry point, `CreatePlugInstance`,
from Image-Line's "Fruity plugin" interface. Fruitcase implements the **host** side of that interface.

## Where the headers come from
- Image-Line used to publish the SDK on its developer forum. An admin later posted that
  "The FL Studio plugin SDK is no longer available"
  (https://forum.image-line.com/viewtopic.php?p=74234).
- The headers `fp_plugclass.h` and `fp_def.h` (written by Image-Line, "(99-15) gol") are
  fetched at configure time from the Rust crate `fpsdk` 1.0.3 on crates.io, pinned by SHA-256 in
  `CMakeLists.txt`. They're **not committed** to this repo: the crate's MIT licence covers its own
  code, and the Image-Line headers carry no licence of their own.
- The headers include `__APPLE__` branches, so macOS FL plugins use the same interface.

## Image-Line's stated position on hosts
From the SDK 1.4.3 release post (Site Admin, 2007-05-11, https://forum.image-line.com/viewtopic.php?p=545):
> Note that this sdk is not meant to create FL plugin hosts. While it is possible to do so, we won't
> support it. SDK features may change at any time, thus breaking compatibility with 3rd party hosts.

So hosting is **unsupported, not forbidden**, and Fruitcase goes ahead on that basis. Practical
consequences:
- Expect FL plugins to call host functions or use behaviours that aren't in the public headers.
  Log unknown dispatcher calls instead of crashing, and answer them conservatively.
- Never fake licence or registration answers to the plugin (see ARCHITECTURE.md, requirement 3).
- Prior art for FL-format behaviour: Dplug's FLP notes, https://github.com/AuburnSounds/Dplug/wiki/FLP-Implementation-Notes

## What FL 2026 plugins need beyond the old SDK (found with `tools/flprobe`)
- **AppHandle must be an HWND** (Delphi's `Application.Handle`). Each instance gets a hidden window.
- **The instance tag** is a zeroed null object rather than a pointer to a C++ host object. This is a
  precaution: the Harmor crash first blamed on the tag was really the vtable overrun below.
- **Host vtable has 45 slots**: after `OutputVoice_ProcessEvent` (41) come `PromptEdit_Ex` (42),
  `SuspendOutput(Sender)` (43) and `ResumeOutput(Sender)` (44). Spare slots 45–60 return 0 and log.
- **`FHD_GetPathManager` (71)** returns a private `IPathManager`. It is *not* a COM interface: slot 0
  is not QueryInterface. All strings are ANSI, `out` buffers are 1024 bytes. Known slots (FL 2026):
  - **0** `GetPath(id, BYTE flag, char out[]) -> BOOL`: short form of slot 6 (Newtone, Newtime,
    FLEX, FL Studio Mobile). Without it Newtone/Newtime failed with "Unable to create directory []".
  - **2** `FindFiles(id, const char* sub, const char* exts, list, int flags, int, void*) -> BOOL`.
    `exts` like `.WTI`, several joined with `|`. `list` is a plugin object (`TSearchDirStringList`)
    whose vtable slot 0 is `Add(this, const char* name, void* data)`. Flags (inferred): `0x40` or `0x80`
    names relative to the folder (else full paths; ZGameEditor lists its effects with `0x8b`), `0x04` strip the extension, `0x08` include subfolders.
    Users: FL Keys (wavetable list), Fruity DrumSynth Live, ZGameEditor Visualizer.
  - **3** `EnumFiles(id, const char* sub, const char* mask, int attrMask, cb, int, int flags)`, mask
    like `*.ini`. `cb` vtable slot 0 is `OnFile(this, void*, const char* name, const char* folder,
    int attr, double TDateTime, void*)`. Dashboard reads its artwork this way (flags 9).
  - **6** `GetPath(id, const char* extra, int, int, char out[]) -> BOOL`.
  - Unknown slots answer 0 and log their first call.
- **Path ids**: `0x3fc` = `<FL>\Plugins\Fruity\Generators\` + extra, `0x3fb` = `...\Effects\` + extra
  (ZGameEditor, VFX Script). A folder that FL doesn't ship is one the plugin writes to: ZGameEditor asks for
  `ZGameEditor Visualizer\Cache\` (FL: `Documents\Image-Line\` + extra) and stops drawing if it can't write there.
  Answered with `%APPDATA%\Fruitcase\Plugin Data\` + extra. `0x40f` = Image-Line's settings folder (FL: `<user data>\FL Studio\Settings\`),
  answered with the **private** folder `%APPDATA%\Fruitcase\FL Settings\` so FL's own data is never written.
  `0x42b` = FL's user data folder (`Documents\Image-Line\FL Studio\`, asked with extra `Presets`),
  answered read-only when it exists. `0x3fd` = `<FL>\System\Internet\` (FLEX reads `Default news.rss`).
  `0x418` (FL Studio Mobile, flag 2) is unanswered. Other ids: `extra` is looked up under the FL roots,
  else "not found".
- **`0x415` = the "Packs" folder** (FLEX keeps its sound packs in `<Packs>\FLEX\Packs\*.flexpack|*.flex2pack`;
  its "Permission error ... FLEX -> Packs folder" text names it). FLEX asks the short form with flags 0, 1
  and 2 and lists the packs it finds under each answer. Answers: flag 0 (and 2) = FL's user data
  folder, where FL keeps downloaded and bought packs (registry `HKCU\Software\Image-Line\Shared\Paths`, value
  `Shared data`; normally `Documents\Image-Line\`). As in FL, FLEX writes `FLEX\Packs\recent.ini`, `favorite.ini` and
  `FLEX\cache.json` there. If that folder doesn't exist: the private folder `%APPDATA%\Fruitcase\FL User Data\`, which
  versions up to 0.1.3 always used; what FLEX saved in it is moved over once, without replacing anything.
  `FRUITCASE_TEST_FL_DATA=<folder>` replaces the user data folder in tests. Flag 1 = FL's factory packs `<FL>\Data\Patches\Packs\` (read-only). Before a
  pack is opened FLEX asks the long form with extra `FLEX\Packs\<name>.flexpack`: answered with the file
  in the user's folder, else in the private one, else in FL's, else "not found". When that lookup failed FLEX showed "This pack
  couldn't be opened ... download it again?" and "This pack requires a newer version of FLEX".
  **From FL 26.2.3 on** FLEX no longer adds `FLEX\Packs\` itself: it expects `<Packs>\FLEX\Packs\` as the answer to
  `0x415` (else it finds no packs and stays silent). That FLEX is recognized by its question for `0x421`, asked just before,
  which older ones never ask. `0x421` itself is optional (FLEX looks for a file per pack there) and has no answer.
- **`FHD_GetProgPath` (29) takes a folder kind in `index`**: 0 = FL's folder (`<FL>\`, with trailing `\`),
  1 = where the project's audio goes, 7 = the shared DLL folder `<FL>\Shared\`. Edison asks for 1 when a sample is dragged out
  of its window; answered with `%APPDATA%\Fruitcase\Recordings\`, a permanent folder because the DAW goes on using the file.
  Edison writes the file only when the drop is accepted (after `GiveFeedback` with an effect), under a new name each time.
  Ableton opens the file while it's still hovering and refuses a missing one, so Fruitcase redirects the plugin's import of
  `DoDragDrop` (`src/flhost/win/DragFiles.h`): Edison is told of a drop first, and the real drag starts with the file in place;
  recordings are named `<project> - <date>.wav`, with the project from `FHD_GetProjectInfo` (61) index 4 (read as ANSI, though the SDK says `PWideChar`). FLEX's sample engines (`Engine_x64.dll`, `EngineV2_x64.dll`)
  load `<index 7>oggio_x64.dll` and `EasyFLAC_x64.dll` from it when FLEX starts; answered with `<FL>\` they
  showed "Could not find oggio DLL/dylib at <FL>\oggio_x64.dll" (titles "FLEX Editor" and "FLEX2") and
  "Could not find EasyFLAC DLL ..." and played nothing. Other indices answer `<FL>\`.
- FLEX's first-chance Delphi exceptions "Cannot create file <FL>\Plugins\Fruity\Generators\FLEX\Images\
  *.download" come from it downloading browser artwork into its (read-only) plugin folder; FLEX catches them.
- A new FLEX instance is silent until a preset is picked in its browser. FL loads its default state,
  `<FL>\Data\System\FLEX.fst`, into every newly added FLEX, and so does Fruitcase when FLEX is picked
  (not when it's restored from a project): `flhost::newInstancePreset`, FLEX only (the other .fst files in
  `Data\System` are FL track templates). flprobe `--new` does the same; FLEX then plays (peak ~0.25).
- **`FPF_NoProcess`** plugins (controllers, VFX, Dashboard) must not get `Eff_Render`/`Gen_Render`:
  their render methods are abstract and raise Delphi's "Abstract Error". Effects pass audio through.
- **`TriggerVoice` may return `FVH_Null` (-1)** when the plugin refuses a note (FL Keys before its
  wavetables load, empty FPC pads). The handle must never be passed back (FL Keys crashed reading -1+0x54).
- **`FPF_WantNewTick` plugins need `NewTick` before each tick** (96 per quarter note), also while the song is stopped, on the
  audio thread, with rendering split there. EQUO and Multiband Delay apply their band edits and their morph in it: without the
  call EQUO keeps the sound it was loaded with. 27 plugins in FL 2026 set the flag, among them the controllers and Patcher.
- **A voice has two different pitches.** `InitLevels.Pitch` is the key: `note * 100`, from MIDI note 0. Drum plugins
  pick their pad from it (FPC computes `(Pitch + 50) / 100`). `FinalLevels.Pitch` is how the voice sounds, in cents
  from middle C: `(note - 60) * 100` plus pitch bend. Synths play this one; sending `note * 100` there plays
  everything five octaves too high (note 60 at 8372 Hz instead of 261.6 Hz).
- **Plugins without `FPF_NewVoiceParams` read `TVoiceParams_Old`** (integer pan and pitch): Fruity DrumSynth Live,
  SimSynth, Wasp, Wasp XT. DrumSynth Live also writes to the voice's pitches.
- **`Voice_ProcessEvent` is asked for note details.** FPC needs `FPV_GetVelocity` (a float's bits) for each note.
- **Sidechain and extra outputs of effects** (worked out with FL 2026's plugins):
  - `FHD_GetNumInOut` (50) counts the main connection too: the plugins' selectors go up to count - 1. With an answer of 0 they
    show -1.
  - Newer plugins ask for names with two undocumented ids, 110 (inputs) and 111 (outputs), for every index from -count to
    count. The struct is 0x220 bytes: `TNameColor`, then a 64-bit id at 0x208. The plugin ignores an entry whose id is 0
    and passes the id, not the index, to `GetInBuffer`/`GetOutBuffer`. Fruitcase uses the index as the id.
  - They look all this up only on `FPD_RoutingChanged`, not while starting. Send it after `SaveRestoreState` too: a restored
    choice stays pending until then, and it's lost if a connection the plugin already used disappears.
  - Don't report a sidechain that isn't connected. Presets that ask for one (Fruity Limiter's "Drum compression 2") use the
    main input when there is none, and hear nothing if it's there but silent.
- **`GetOutBuffer` must return a buffer to generators**: FPC adds all its pads to it and crashes on null.
  Fruitcase has one stereo output, so every index is the block being rendered.
- **Send `FPE_MaxPoly` (0 = no limit) to generators.** Minisynth, GMS, Morphine, Sawer and Sakura start with a limit of no
  voices at all: they accept notes and stay silent until it arrives.
- **The song position must advance inside a block.** The DAW gives it once per block, but a block is rendered in pieces,
  one per MIDI event. Otherwise the next block looks like a jump and every note sends `FPD_SongPosChanged`.
  `flprobe --timing` counts these, and measures the delay from note-on to sound (under 2 ms for Harmor, Transistor
  Bass and percussive Sytrus presets, at any place in the block).
- **Path id `0x3f3` is the "Plugin presets" folder**, with e.g. `Generators\Morphine` as `extra`. Short form flag 1 = FL's
  factory presets, 0 = the user's, 2 = unknown (no answer). `EnumFiles` passes the same choice as `1 << flag`.
  That argument is 32-bit: the upper half of its stack slot is junk, so read it as an `int`.
- **Some plugins use the old `REC_FromMIDI` scale, 0..65536** (GMS, Morphine, Minisynth, Toxic Biohazard); 2^30 overflows
  to a negative value there, which is how the host recognises them. `flprobe --set-params` checks every parameter.
- Diagnostics: `flprobe --note N` plays a chosen note; `FRUITCASE_TRACE=1` also logs the plugin's vtable offsets.
- **Release a voice before killing it.** Kepler keeps sounding forever when a held voice gets `Voice_Kill` without
  `Voice_Release` first (Ableton's stop sends "all notes off"). Sytrus, Harmor and 3x Osc go silent either way.
- **Kill every voice before `DestroyObject`.** Sytrus destroyed with a voice still alive shows a modal
  "Debug: If you see this, it's a bug, contact us. (ReleaseBLShapes)" box from its destructor (the per-instance
  band-limited shape list is not empty). pluginval hit it on every teardown after its MIDI tests. The host
  destructor calls `Voice_Kill` for all live voices first (`flprobe --hold` reproduces the old behaviour).
- **Parameter names carry hint-bar markup**: nearly every FL 2026 plugin prefixes names with `^b^a` (also
  `^a`, `^d^a`) and some add a hotkey hint between `^^` and `^` (`^b^a^^Space ^Play / pause`). Fruitcase
  strips it for the DAW (`flhost::displayParamName`); flprobe prints the raw names.
- **`REC_FromMIDI` full scale is 2^30, not 65536**: the header's `FromMIDI_Max = 65536` is wrong for plugins
  hosted by FL 20+ (Dplug's `client.d` says the same). With 65536 every value lands at the bottom of the range
  and `ProcessParam (i, x, REC_FromMIDI)` returns the same number for every x. With `1 << 30` the plugin
  translates linearly between the parameter's raw min and max, and `REC_FromMIDI` without `REC_UpdateValue`
  returns that translation without applying it (how Fruitcase reads values back). Many parameters are stepped,
  so a value set from the DAW comes back rounded to the nearest step. `flprobe --params N` prints raw and
  normalized values.
- **`FHD_LocateDataFile` (14)** is answered by searching the FL data folders (logged). Names
  starting with `%FLStudioFactoryData%\` are relative to FL's own folder (FPC's samples).
- **`FHD_CheckProdCode` (26)** is the licence query (e.g. product 37040 for Sytrus). It's answered 0
  and never faked, so plugins report their own demo status (`FPF_DemoVersion`).
- **`FPE_MIDI_Vol`** (channel volume, 0..127 plus the level as a float): FLEX's `.flex2pack` engine starts at zero volume and
  stays silent until it's sent; then the other packs are silent too. Fruitcase sends FLEX full volume (1.0), which leaves its
  older packs unchanged. Other plugins don't get it: FL Slayer plays twice as loud with it.
- Other ids seen and answered 0: 9, 23, 28, 33, 35 (`SetUID`), 38, 48, 50, 67, 73, 86
  (`GetTranslationMoFile`), 88, 92, 93. Names for 60–87 are in Dplug's `types.d`.
- Diagnostics: `FRUITCASE_TRACE=1` logs every host dispatcher call; flprobe prints stacks for Delphi
  exceptions and `FLPROBE_NOTE_DELAY_MS` delays its test note. flprobe never shows plugin popups: message
  boxes (also service-notification and hard-error boxes, which csrss would show) are logged as
  `[msgbox] caption: text` and answered No/Cancel where offered (`--show-popups` turns this off).
  With `FLPROBE_POPUP_STACK=1` each logged box is followed by its call stack (module+offset). `--rates a,b,..`
  re-prepares at each sample rate, `--cycle N` creates and destroys N instances first, `--hold` destroys the
  plugin with a note still sounding.
  `--editor` opens the editor off-screen for a second. `FLPROBE_FILES=1` logs the files, registry values and
  DLLs the plugin touches (`[file]`, `[reg]`). Plugin popups can come from a DLL's initialisation, so
  only detours installed before the plugin loads catch them all (`tools/flprobe/FileTrace.h`).

## Plugin status (FL 2026, flprobe)
- Hidden plugins are one list, `kHiddenPlugins` in `src/flhost/FlInstall.cpp` (sets `unsupportedReason` and
  `restorable` on the scan entry). `restorable` ones are left out of the picker only: a saved project that
  already uses one still loads it. flprobe prints a note for hidden plugins.
- **Unsupported, hidden, never loaded** (`restorable = false`): FL Studio Mobile, FL Studio
  Mobile Rack, FL Studio Mobile Rack FX. They host .NET (`FLMManagedBridge_x64.dll` from their
  `Installed\DLL`, which needs FL's `FLMManaged.dll`) and Direct3D, and ask for path id `0x418`. Unanswered,
  they throw a CLR exception (0xe0434352) while starting; answered with a data folder, they show a modal
  "Vertex shader file cannot be open" box. Before the path manager fixes they corrupted the heap.
- **FL Keys, FPC and Fruity DrumSynth Live** are empty and silent without a preset, so a newly picked one starts with
  its factory `Default.fst`. Keys without a pad are refused (`FVH_Null`).
- **Wasp and Wasp XT** have no 64-bit version. FL 2026 ships a placeholder DLL whose methods are all empty and whose
  editor says so. Hidden from the picker, `restorable`, so a project that has one still opens (the placeholder saves 0 bytes).
- **GMS, Minisynth, Morphine and Toxic Biohazard** have presets in their own formats (`.gmsynth`, `.flms`, `.mrp`,
  `.tbio`). Fruitcase lists them next to `.fst` files and loads them with `FPD_LoadFile` (`flprobe --load-file`).
- **Demo versions of Sakura, Sawer, PoiZone, GMS, Morphine and Toxic Biohazard ignore a state that was saved in demo
  mode**: whatever is restored, they come back with the same default sound (their DLLs hold the message "The preset was
  saved when the plug-in was in DEMO."). It's the plugin's own licence limit, so Fruitcase doesn't work around it.
  Factory `.fst` presets load normally. Kepler, Sytrus and Minisynth (not a demo) restore fine.
- **Kepler** has no preset menu of its own (the arrow button opens options); its presets are `.fst` files. Drumaxx starts with an empty kit and plays with a preset.
- **FLEX** loads, finds FL's factory packs and plays once a preset is chosen (see `0x415` and
  `FHD_GetProgPath` above). Packs downloaded in FL are listed too. Whether the user owns a pack is up to FLEX, which reads
  FL's sign-in from the registry (`Software\Image-Line\Registrations\Token`) itself; bought packs aren't tested yet.
  Older FLEX versions stay silent in flprobe when the editor was opened first (`--editor`); that of FL 26.2.3 plays.
- Controllers/visual (Envelope/Keyboard Controller, VFX *, Dashboard, ZGameEditor) load; they produce no
  audio by design.

## Preset files (.fst) and folders
- **Folders.** Factory presets: `<FL>\Data\Patches\Plugin presets\<Generators|Effects>\<plugin>\`. User presets:
  `<user data>\Presets\Plugin presets\<Generators|Effects>\<plugin>\`, with FL's default user data folder
  `Documents\Image-Line\FL Studio\`. `FLEngine_x64.dll` holds both `Presets\Plugin presets` and
  `Data\Patches\Plugin presets\` as path strings next to each other; the user folders are created on demand
  (a fresh install only has `Presets\Plugin database`). A user data folder moved in FL's settings isn't
  followed (no registry value for it under `HKCU\Software\Image-Line\Shared\Paths` on this machine).
  Fruitcase's "Save" starts in the user folder (`flhost::userPresetDir`) and the preset menu lists it.
- **Format** (survey of all FL 2026 factory presets): `FLhd` (u32 6: u16 0x30, u16 channel count, u16
  0x60), `FLdt` (u32 length), then FLP events (id < 64: 1 byte, < 128: 2, < 192: 4, else 7-bit varint length).
  1287 files use exactly events 199 (FL version, ANSI, e.g. `24.1.1.3888`, NUL-terminated), 201 (plugin name),
  212 (52 bytes) and 213 (plugin state); others add 28, 37, 155, 159, 203,
  … (channel/mixer settings). Event 212 is zeros except u32 2 at offset 8, flags at 16 (most often 0x151 in
  generator presets, 0x141 in effect presets; 0x11, 0x51 and 0 also occur) and a window rect in the last 16
  bytes (all zeros in 190 effect presets).
- **Plugin name (201)** is UTF-16LE with a 2-byte NUL in every preset FL 12 or newer wrote (3832 files, e.g.
  v24 `Sytrus\X Saif Sameer\Basses\Crimsonite XL.fst`: `c9 0e 53 00 79 00 … 73 00 00 00`), and in 236 older
  ones; the other 3125 (before FL 12) are ANSI. The version (199) stays ANSI in all. The spelling is FL's,
  not always the folder's: "Bassdrum", "Fruit kick", "Fruity delay 2", "Fruity granulizer" (the plugin's long
  name), "Fruity 7 Band EQ" (the DLL's name; long name "Fruity 7 Band Equalizer"); a few plugins have mixed
  spellings across factory files. `flhost::presetPluginName` picks the long name when it matches the id apart
  from case, else the DLL's name.
- `state::writeFst` writes the minimal layout with header `30 00 01 00 60 00`, the installed FL's file version
  (or `24.1.2.4394` if unknown), the name as UTF-16LE, 0x151/0x141 and a zero rect. Not yet checked: that
  FL itself opens such a file (flprobe and the factory-style parser accept it).

## Safeguards (so a plugin problem never takes the DAW down)
- **Audio thread never blocks.** `LockMix`/`SuspendOutput`/`LockPlugin` are a non-blocking gate:
  while held, the host outputs silence. FL plugins may suspend on one thread and resume on another
  (Harmor does during preset loads); a mutex there deadlocked Ableton on 2026-11-28.
- **Crash containment.** Every call into the plugin runs under an SEH guard. On a fault the
  plugin is marked crashed, never called again, outputs silence, and the UI offers to reload it. A crashed
  plugin is deliberately leaked (no DestroyObject/FreeLibrary), and its editor window is re-parented
  to a hidden host window. Its host object is leaked too (`retire()`): the plugin's timers go on and call it (Edison).
- **Settings survive a crash.** `idle()` keeps a copy of the plugin's state, taken half a second after the last edit
  (a click or key in the plugin's window, or a value set while the song is stopped). After a crash `saveState` returns
  that copy. A plugin that pauses the audio to save (Edison) is only asked while the song is stopped.
  `build\crashcheck.exe "<effect>"` tests this by crashing a real plugin on purpose.
- **Only the GUI thread moves knobs.** `ProcessParam` may be called from the audio thread, but with `REC_UpdateControl` it changes
  the window's controls while the GUI thread may be drawing them; that crashed Parametric EQ 2 and Edison under automation.
  The audio thread sends only `REC_UpdateValue`; `idle()` sends `REC_UpdateControl` afterwards.
- **Missing plugin or no FL Studio.** When a saved state names a plugin that isn't installed (or can't
  load, or the blob can't be parsed), nothing is hosted: the instrument is silent, the effect passes audio
  through, the editor says "FL plugin 'X' not found. Is FL Studio installed?", and the DAW gets the original
  blob back byte for byte on the next save (a v2 blob is not upgraded to v3 then).
- **Not covered in-process:** faults inside the plugin's own window procedures (dispatched by the
  DAW's message loop) and heap corruption. Running plugins in a separate host process would cover
  those; see ROADMAP.
