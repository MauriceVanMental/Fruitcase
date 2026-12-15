# Diagnostics

- `probe_all.ps1 [-Names a,b] [-Timeout 40]`: runs `build\flprobe.exe` on every installed FL plugin (or
  the named ones), one summary line each; full output per plugin in `%TEMP%\fruitcase-probe\`.
  `powershell -File tools\diag\probe_all.ps1`. Use this, not Git Bash's `timeout`, which can't kill Windows processes.
- `pluginval.ps1 -Which inst|fx [-Format vst3|clap] [-Fl <PluginId>] [-Validator <validator.exe>]`: runs pluginval
  at strictness 10 on the VST3 in `build\` (or clap-validator on the CLAP, from `C:\Tools\clap-validator`), with a
  hard timeout; full output in `%TEMP%\fruitcase-pluginval\`. `-Fl` sets the
  test-only environment variable `FRUITCASE_TEST_PLUGIN`, which makes each new Fruitcase instance load that FL
  plugin (pluginval starts from fresh instances). With an FL plugin loaded, clap-validator's three
  `state-reproducibility` tests fail only because FL parameters are stepped (values come back rounded); with none
  loaded they fail because an empty state can't be loaded through the CLAP wrapper. Everything else passes. Fruitcase ignores the variable when it is unset.
- `thread_snapshot.py <pid> [module...]`: read-only snapshot of a hung process (e.g. a frozen DAW). For each
  thread it prints the RIP and the stack addresses that point into Fruitcase/FL modules.
- `symbolize.py <file.map> <hex offset>...`: resolves module offsets via the MSVC map file.
- `compare_text.py <dllA> <dllB>`: checks that two builds have identical code, so a map applies to the installed DLL.

Run Python with `python -I`.

## Trace log (developer builds only)

`tools\build.cmd Release trace` builds plugins that log what the DAW does with every Fruitcase instance to
`%LOCALAPPDATA%\Fruitcase\trace\trace-<date>-<time>-<tag>.log` (one file per DAW process). A plain
`tools\build.cmd` switches it off again, so `tools\package.cmd` never ships it; trace builds say "TRACE BUILD" in
the status line. Hooks: `src/plugin/Trace.*`, and in JUCE's VST3 wrapper via `cmake/patches/juce-vst3-trace.patch`
(compiled to nothing unless `FRUITCASE_TRACE` is on). CLAP gets only the Fruitcase-side events.

Line format: `ms thread(M=message, A=other) #instance event slot value extra`. Slot = Fruitcase parameter index.

| Event | Meaning (extra) |
|---|---|
| `host.setParamNormalized` | DAW sets a value on the VST3 controller (1 = transport playing: JUCE then doesn't pass it to the processor; the audio queue does) |
| `host.processParamChange` | value from the DAW's audio-thread parameter queue (point count) |
| `host.setState` / `host.getState` / `host.setComponentState` | project load/save (getState: bytes) |
| `host.setProcessing` | audio on/off (1/0) |
| `ctl.performEdit`, `ctl.beginEdit`, `ctl.endEdit` | Fruitcase reports a change/gesture to the DAW (these make undo entries) |
| `ctl.*(skipped)`, `ctl.paramChanged(suppressed)` | JUCE didn't report it (1 = inside a DAW-set callback, 2 = in setState) |
| `ctl.audioProcessorChanged`, `ctl.restartComponent` | restartComponent flags (1 reload, 2 io, 4 values, 8 latency, 16 titles, ...) |
| `cmp.outputParamChange` | value sent to the DAW from the audio thread |
| `fl.setParam` / `fl.knobMoved` | value sent to the FL plugin / FL editor knob moved, sent to the DAW |
| `loadPlugin`, `loadPreset`, `refreshSlots`, `slot`, `proc.setState`, `proc.getState` | Fruitcase events; `slot` lists index, value and name |

Since the 64-slot layout, `slot`/`assignSlot` lines read `<slot> = FL <param> <value> '<name>'`; `fl.*` and `ctl.*`
indexes are slots. Undo experiments (trace builds only): the number in `%LOCALAPPDATA%\Fruitcase\trace\variant.txt`
is read at every gesture (`undoVariant` line). Bits: 1 = startGroupEdit/finishGroupEdit around the gesture,
2 = setDirty after endEdit, 4 = restartComponent(kParamValuesChanged) after endEdit. Empty and newly assigned slots
sit at the marker value 0.123457 (`SlotParameter::kUntouched`); a DAW value of the marker sends the knob's start value to
the plugin. A mouse drag ends on
button up (`drag.mouseUp`). `host.getParamNormalized` is logged when the value the DAW reads changes.
