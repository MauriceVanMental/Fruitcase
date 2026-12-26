// flprobe: exercise the FL host without a DAW.
// Usage: flprobe [PluginId] [--new] [--state x.flbr] [--save-state out.flbr] [--save-preset out.fst] [--wav out.wav] [--params N] [--editor] [--show-popups]
// Plugin message boxes are logged as "[msgbox] caption: text" and answered without being shown, unless
// --show-popups. FLPROBE_FILES=1 also logs the files, registry values and DLLs the plugin touches.
// SPDX-License-Identifier: AGPL-3.0-or-later
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include "FileTrace.h"
#include "flhost/FlInstall.h"
#include "flhost/HostedPlugin.h"
#include "state/Flbr.h"
#include "state/Fst.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <thread>
#include <utility>
#include <vector>

using namespace fruitcase;

static void pump()
{
    MSG msg;
    while (PeekMessageW (&msg, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage (&msg); DispatchMessageW (&msg); }
}

static void writeWav (const std::string& path, const std::vector<float>& l, const std::vector<float>& r, int sr)
{
    std::ofstream f (path, std::ios::binary);
    auto u32 = [&] (std::uint32_t v) { f.write ((const char*) &v, 4); };
    auto u16 = [&] (std::uint16_t v) { f.write ((const char*) &v, 2); };
    const std::uint32_t n = (std::uint32_t) l.size(), bytes = n * 8;
    f.write ("RIFF", 4); u32 (36 + bytes); f.write ("WAVEfmt ", 8); u32 (16);
    u16 (3); u16 (2); u32 ((std::uint32_t) sr); u32 ((std::uint32_t) sr * 8); u16 (8); u16 (32);
    f.write ("data", 4); u32 (bytes);
    for (std::uint32_t i = 0; i < n; ++i) { f.write ((const char*) &l[i], 4); f.write ((const char*) &r[i], 4); }
}

// Popup watcher, a fallback to the message box detours in FileTrace.h: a background thread prints the
// caption and text of every dialog window this process shows ("[popup] caption: text") and closes it.
static BOOL CALLBACK collectText (HWND h, LPARAM p)
{
    wchar_t cls[64] {}, txt[1024] {};
    GetClassNameW (h, cls, 64);
    if (wcscmp (cls, L"Static") == 0 || wcscmp (cls, L"Edit") == 0 || wcscmp (cls, L"DirectUIHWND") == 0)
        if (GetWindowTextW (h, txt, 1024) > 0) { auto* s = (std::wstring*) p; *s += L" "; *s += txt; }
    return TRUE;
}

static BOOL CALLBACK checkPopup (HWND h, LPARAM)
{
    DWORD pid = 0;
    GetWindowThreadProcessId (h, &pid);
    if (pid != GetCurrentProcessId() || ! IsWindowVisible (h)) return TRUE;
    wchar_t cls[64] {}, cap[256] {};
    GetClassNameW (h, cls, 64);
    if (wcscmp (cls, L"#32770") != 0 && wcscmp (cls, L"TMessageForm") != 0) return TRUE;
    GetWindowTextW (h, cap, 256);
    std::wstring text;
    EnumChildWindows (h, collectText, (LPARAM) &text);
    std::printf ("  [popup] %ls (%ls):%ls\n", cap, cls, text.c_str());
    PostMessageW (h, WM_COMMAND, IDCANCEL, 0); // cautious answer; WM_CLOSE as a fallback
    PostMessageW (h, WM_CLOSE, 0, 0);
    return TRUE;
}

static DWORD WINAPI popupWatcher (LPVOID)
{
    for (;;) { EnumWindows (checkPopup, 0); Sleep (300); }
}

static LONG crashReportImpl (EXCEPTION_POINTERS* e);

static LONG WINAPI crashReport (EXCEPTION_POINTERS* e)
{
    // A fault while reporting (e.g. reading a bad Delphi message pointer) must not recurse.
    static thread_local bool busy = false;
    if (busy) return EXCEPTION_CONTINUE_SEARCH;
    busy = true;
    const LONG r = crashReportImpl (e);
    busy = false;
    return r;
}

static LONG crashReportImpl (EXCEPTION_POINTERS* e)
{
    const auto code = e->ExceptionRecord->ExceptionCode;
    if (code == 0x406D1388u || code == 0xE06D7363u || code == 0x40010006u || code == 0x4001000Au) return EXCEPTION_CONTINUE_SEARCH; // thread names, C++, debug strings
    void* addr = e->ExceptionRecord->ExceptionAddress;
    HMODULE mod = nullptr;
    GetModuleHandleExW (GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                        (LPCWSTR) addr, &mod);
    wchar_t name[MAX_PATH] {};
    if (mod) GetModuleFileNameW (mod, name, MAX_PATH);
    std::printf ("CRASH code=0x%08lx at %ls+0x%llx", code, name, (unsigned long long) ((char*) addr - (char*) mod));
    if (code == EXCEPTION_ACCESS_VIOLATION)
        std::printf (" (%s 0x%llx)", e->ExceptionRecord->ExceptionInformation[0] ? "write" : "read",
                     (unsigned long long) e->ExceptionRecord->ExceptionInformation[1]);
    if (code == 0x0EEDFADEu && e->ExceptionRecord->NumberParameters >= 2)
    {
        // Delphi exception: Info[1] = Exception object; x64 layout: [vmt][FMessage: UnicodeString]
        auto* obj = (const void* const*) e->ExceptionRecord->ExceptionInformation[1];
        __try
        {
            if (auto* msg = (const wchar_t*) obj[1]) std::printf (" delphi: \"%ls\"", msg);
        }
        __except (EXCEPTION_EXECUTE_HANDLER) {}
    }
    std::printf ("\n");
    if (code == EXCEPTION_ACCESS_VIOLATION || code == 0x0EEDFADEu)
    {
        // Short stack walk to find the caller.
        CONTEXT ctx = *e->ContextRecord;
        for (int f = 0; f < 14 && ctx.Rip != 0; ++f)
        {
            HMODULE m = nullptr;
            wchar_t n[MAX_PATH] {};
            GetModuleHandleExW (GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR) ctx.Rip, &m);
            if (m) GetModuleFileNameW (m, n, MAX_PATH);
            const wchar_t* base = wcsrchr (n, L'\\');
            std::printf ("    #%d %ls+0x%llx\n", f, base ? base + 1 : n, (unsigned long long) (ctx.Rip - (DWORD64) m));
            DWORD64 imageBase = 0;
            auto* fe = RtlLookupFunctionEntry (ctx.Rip, &imageBase, nullptr);
            if (fe == nullptr) { ctx.Rip = *(DWORD64*) ctx.Rsp; ctx.Rsp += 8; continue; }
            void* handlerData = nullptr;
            DWORD64 establisher = 0;
            RtlVirtualUnwind (UNW_FLAG_NHANDLER, imageBase, ctx.Rip, fe, &ctx, &handlerData, &establisher, nullptr);
        }
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

int main (int argc, char** argv)
{
    AddVectoredExceptionHandler (1, crashReport);
    std::setvbuf (stdout, nullptr, _IONBF, 0);
    std::string id = "Sytrus", statePath, wavPath, presetPath, saveStatePath, savePresetPath;
    int presetSteps = 0, cycles = 0;
    std::vector<double> rates; // --rates: re-prepare at each, as a validator does (pluginval: 22050,...,1234567.8)
    int showParams = 12;
    int testNote = 60;
    bool timing = false, setParams = false;
    std::string loadFile;
    bool aux = false; // --aux: a sidechain signal that goes on and off, and the extra outputs
    bool saveWhileAutomating = false;
    int automateSeconds = 0;
    bool onScreen = false;
    std::vector<std::pair<int, float>> paramValues; // --param <index>=<0..1>
    bool withEditor = false, showPopups = false, newInstance = false, holdNote = false;
    for (int i = 1; i < argc; ++i)
    {
        std::string a = argv[i];
        if (a == "--editor") withEditor = true;
        else if (a == "--show-popups") showPopups = true; // let plugin message boxes appear (they block)
        else if (a == "--state" && i + 1 < argc) statePath = argv[++i];
        else if (a == "--save-state" && i + 1 < argc) saveStatePath = argv[++i]; // FLBR v3, as Fruitcase saves it
        else if (a == "--save-preset" && i + 1 < argc) savePresetPath = argv[++i]; // .fst, as the Save button writes it
        else if (a == "--wav" && i + 1 < argc) wavPath = argv[++i];
        else if (a == "--preset" && i + 1 < argc) presetPath = argv[++i];
        else if (a == "--load-file" && i + 1 < argc) loadFile = argv[++i]; // a preset in the plugin's own format
        else if (a == "--new") newInstance = true; // like picking the plugin in Fruitcase: FL's default preset
        else if (a == "--presets" && i + 1 < argc) presetSteps = std::atoi (argv[++i]);
        else if (a == "--params" && i + 1 < argc) showParams = std::atoi (argv[++i]);
        else if (a == "--note" && i + 1 < argc) testNote = std::atoi (argv[++i]); // MIDI note to play (default 60)
        else if (a == "--set-params") setParams = true; // each at 0, 0.5 and 1, as DAW automation does
        else if (a == "--aux") aux = true;
        else if (a == "--automate" && i + 1 < argc) automateSeconds = std::atoi (argv[++i]); // all parameters, from an audio thread
        else if (a == "--and-save") saveWhileAutomating = true; // with --automate: save the state again and again
        else if (a == "--on-screen") onScreen = true; // the editor's window is really painted
        else if (a == "--param" && i + 1 < argc)
        {
            const std::string p = argv[++i];
            if (const auto eq = p.find ('='); eq != std::string::npos)
                paramValues.emplace_back (std::atoi (p.c_str()), (float) std::atof (p.c_str() + eq + 1));
        }
        else if (a == "--timing") timing = true; // delay from note-on to sound, at several places in a block
        else if (a == "--hold") holdNote = true; // a note still sounds when the plugin is destroyed
        else if (a == "--cycle" && i + 1 < argc) cycles = std::atoi (argv[++i]); // instances created+destroyed first
        else if (a == "--rates" && i + 1 < argc)
            for (std::string r = argv[++i]; ! r.empty();)
            {
                const auto c = r.find (',');
                rates.push_back (std::atof (r.substr (0, c).c_str()));
                r = c == std::string::npos ? std::string() : r.substr (c + 1);
            }
        else id = a;
    }

    if (! showPopups)
    {
        filetrace::suppressPopups();
        CloseHandle (CreateThread (nullptr, 0, popupWatcher, nullptr, 0, nullptr)); // fallback for other dialogs
    }

    auto fl = flhost::findFlInstall();
    if (! fl) { std::printf ("FL Studio install not found\n"); return 2; }
    const auto plugins = flhost::scanPlugins (*fl);
    std::printf ("FL install: %s (%zu plugins)\n", fl->string().c_str(), plugins.size());

    auto entry = flhost::resolvePlugin (plugins, id, {});
    if (! entry) { std::printf ("plugin '%s' not found\n", id.c_str()); return 2; }

    if (! entry->unsupportedReason.empty()) std::printf ("note: hidden in the plugin picker: %s\n", entry->unsupportedReason.c_str());

    flhost::HostCallbacks cb;
    cb.log = [] (const std::string& s) { std::printf ("  [log] %s\n", s.c_str()); };
    cb.messageBox = [] (const std::string& t, const std::string& m, int) {
        std::printf ("  [msgbox] %s: %s\n", t.c_str(), m.c_str());
        return IDOK;
    };

    std::string err;
    const bool fileTrace = std::getenv ("FLPROBE_FILES") != nullptr; // log file, registry and DLL access
    const bool patch = fileTrace || ! showPopups;
    filetrace::logFiles = fileTrace;
    auto patchImports = [&] { if (patch) filetrace::patchAll(); };
    if (patch)
    {
        // The plugin DLL isn't loaded yet: load it once (without running it) so its imports can be patched.
        LoadLibraryExW (entry->dll.wstring().c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
        patchImports();
    }
    for (int k = 0; k < cycles; ++k)
    {
        // Create, run and destroy whole instances first, as pluginval's "Open plugin (cold/warm)" tests do.
        auto tmp = flhost::HostedPlugin::load (entry->dll, *fl, cb, &err);
        patchImports();
        if (! tmp) { std::printf ("cycle %d: load failed: %s\n", k, err.c_str()); return 1; }
        tmp->prepare (44100, 512);
        std::vector<float> l (512), r (512);
        float* out[] = { l.data(), r.data() };
        const float* in[] = { l.data(), r.data() };
        for (int b = 0; b < 8; ++b) tmp->process (tmp->info().isGenerator ? nullptr : in, out, 2, 512);
        pump();
        tmp.reset();
        pump();
        std::printf ("cycle %d: created and destroyed\n", k);
    }
    auto plug = flhost::HostedPlugin::load (entry->dll, *fl, cb, &err);
    patchImports();
    if (! plug) { std::printf ("load failed: %s\n", err.c_str()); return 1; }

    const auto& info = plug->info();
    std::printf ("loaded: %s (%s) generator=%d demo=%d flags=0x%x params=%d\n", info.longName.c_str(),
                 info.shortName.c_str(), info.isGenerator, info.isDemo, info.flags, plug->numParams());

    const int sr = 44100, block = 512;
    plug->prepare (sr, block);
    if (newInstance)
    {
        if (auto def = flhost::newInstancePreset (*fl, *entry))
        {
            std::ifstream f (*def, std::ios::binary);
            state::Bytes file { std::istreambuf_iterator<char> (f), {} };
            auto p = state::readFst (file, &err);
            if (p) plug->restoreState (p->pluginData);
            std::printf ("new instance: default preset %s %s\n", def->string().c_str(),
                         p ? "applied" : ("unreadable: " + err).c_str());
        }
        else std::printf ("new instance: no default preset, starts empty\n");
    }
    pump();

    HWND editorParent = nullptr;
    if (withEditor)
    {
        // Open the editor in an off-screen window, as a DAW would, and let it settle for a second.
        editorParent = CreateWindowExW (WS_EX_TOOLWINDOW, L"STATIC", L"flprobe editor", WS_POPUP | WS_VISIBLE,
                                        onScreen ? 40 : -4000, onScreen ? 40 : -4000, 1200, 900, nullptr, nullptr, GetModuleHandleW (nullptr), nullptr);
        std::printf ("editor: %s\n", plug->openEditor (editorParent) ? "open" : "not opened");
        for (int i = 0; i < 33; ++i) { plug->idle(); pump(); Sleep (30); patchImports(); }
    }

    for (int i = 0; i < std::min (showParams, plug->numParams()); ++i)
        std::printf ("  param %3d %-28s = %-12s raw=%d norm=%.4f%s\n", i, plug->paramName (i).c_str(),
                     plug->paramText (i).c_str(), (int) plug->paramRawValue (i), plug->paramNormalized (i),
                     plug->paramIsFloat (i) ? "  (float)" : "");

    for (double rate : rates)
    {
        // Re-prepare at another rate and render a few blocks, as pluginval's "Audio processing" test does.
        plug->prepare (rate, block);
        std::vector<float> l (block), r (block);
        float* out[] = { l.data(), r.data() };
        const float* in[] = { l.data(), r.data() };
        if (info.isGenerator) plug->noteOn (testNote, 0.8f, 0);
        for (int b = 0; b < 8; ++b) plug->process (info.isGenerator ? nullptr : in, out, 2, block);
        if (info.isGenerator) plug->noteOff (testNote, 0);
        plug->idle(); pump();
        std::printf ("rate %.4f: ok%s\n", rate, plug->isCrashed() ? "  CRASHED" : "");
    }
    if (! rates.empty()) plug->prepare (sr, block);

    if (! statePath.empty())
    {
        std::ifstream f (statePath, std::ios::binary);
        state::Bytes blob { std::istreambuf_iterator<char> (f), {} };
        auto s = state::read (blob, &err);
        if (! s) { std::printf ("state read failed: %s\n", err.c_str()); return 1; }
        plug->restoreState (s->data);
        std::printf ("restored %zu-byte %s state (FLBR v%u)\n", s->data.size(), s->pluginId.c_str(), s->sourceVersion);
    }

    if (setParams)
    {
        // A value set from the DAW must read back about the same (stepped parameters round it).
        // Set from another thread, as a DAW's audio thread does, with the window's knobs following later.
        const auto set = [&] (int i, float v) { std::thread ([&] { plug->setParamNormalized (i, v); }).join(); };
        int ok = 0, off = 0, unreadable = 0, knobChangedValue = 0;
        for (int i = 0; i < plug->numParams(); ++i)
        {
            const float before = plug->paramNormalized (i);
            if (before < 0.0f) { ++unreadable; continue; }
            float got[3];
            const float want[3] = { 0.0f, 0.5f, 1.0f };
            for (int k = 0; k < 3; ++k)
            {
                set (i, want[k]);
                got[k] = plug->paramNormalized (i);
                if (k == 1) { plug->idle(); knobChangedValue += std::abs (plug->paramNormalized (i) - got[k]) > 0.001f ? 1 : 0; }
            }
            set (i, before);
            const bool good = got[0] < 0.01f && got[2] > 0.99f && got[1] <= got[2] && std::abs (plug->paramNormalized (i) - before) < 0.02f;
            good ? ++ok : ++off;
        }
        // The value alone must do everything: during an export the knobs may not follow for a long time.
        std::vector<float> before;
        for (int i = 0; i < plug->numParams(); ++i) before.push_back (plug->paramNormalized (i));
        for (int i = 0; i < (int) before.size(); ++i) if (before[(size_t) i] >= 0.0f) set (i, before[(size_t) i] < 0.5f ? 0.7f : 0.3f);
        const auto valuesOnly = plug->saveState();
        std::vector<float> values;
        for (int i = 0; i < plug->numParams(); ++i) values.push_back (plug->paramNormalized (i));
        plug->idle();
        const auto withKnobs = plug->saveState();
        for (size_t i = 0; i < std::min (valuesOnly.size(), withKnobs.size()); i += 4)
            if (std::memcmp (&valuesOnly[i], &withKnobs[i], std::min<size_t> (4, std::min (valuesOnly.size(), withKnobs.size()) - i)) != 0)
            {
                std::int32_t a = 0, b = 0;
                std::memcpy (&a, &valuesOnly[i], 4);
                std::memcpy (&b, &withKnobs[i], 4);
                std::printf ("  state byte %zu: %d -> %d\n", i, a, b);
            }
        for (int i = 0; i < (int) values.size(); ++i)
            if (values[(size_t) i] != plug->paramNormalized (i))
                std::printf ("  parameter %d %s: %.5f -> %.5f\n", i, plug->paramName (i).c_str(), values[(size_t) i], plug->paramNormalized (i));
        std::printf ("knobs moved: state %s\n", plug->saveState() == valuesOnly ? "unchanged" : plug->saveState() == plug->saveState() ? "DIFFERS" : "never the same twice");
        for (int i = 0; i < (int) before.size(); ++i) if (before[(size_t) i] >= 0.0f) set (i, before[(size_t) i]);
        plug->idle();
        std::printf ("set-params: %d ok, %d off, %d unreadable, %d changed when their knob moved\n", ok, off, unreadable, knobChangedValue);
    }

    if (! loadFile.empty()) { plug->loadFile (loadFile); pump(); plug->idle(); pump(); }

    if (! presetPath.empty())
    {
        std::ifstream f (presetPath, std::ios::binary);
        state::Bytes file { std::istreambuf_iterator<char> (f), {} };
        auto p = state::readFst (file, &err);
        if (! p) { std::printf ("preset read failed: %s\n", err.c_str()); return 1; }
        plug->restoreState (p->pluginData);
        std::printf ("loaded preset for %s (%zu bytes)\n", p->pluginName.c_str(), p->pluginData.size());
        // With the editor open some plugins (FLEX) finish loading through window messages: give the
        // message loop 1.5 s, as a DAW's UI thread would.
        if (editorParent != nullptr)
            for (int i = 0; i < 50; ++i) { plug->idle(); pump(); Sleep (30); }
        for (int i = 0; i < std::min (showParams, plug->numParams()); ++i)
            std::printf ("  param %3d %-28s = %s\n", i, plug->paramName (i).c_str(), plug->paramText (i).c_str());
    }

    for (auto [index, v] : paramValues)
    {
        plug->setParamNormalized (index, v);
        std::printf ("set param %d %s = %s\n", index, plug->paramName (index).c_str(), plug->paramText (index).c_str());
    }

    if (timing && info.isGenerator)
    {
        // As the DAW plugin does it: render up to the note, trigger it, render the rest of the block.
        std::vector<float> l (block), r (block);
        const auto render = [&] (int from, int len) {
            float* out[] = { l.data() + from, r.data() + from };
            if (len > 0) plug->process (nullptr, out, 2, len);
        };
        // A song playing without a break, with a note in the middle of every 8th block: the plugin must not be told
        // that the position jumped (once is right: at the start).
        flhost::Transport song;
        song.playing = true;
        song.ppqPosition = 16.0;
        const int jumpsBefore = plug->songJumpsSent();
        for (int b = 0; b < 160; ++b)
        {
            plug->setTransport (song);
            if (b % 8 == 0)
            {
                render (0, block / 2);
                plug->noteOn (testNote, 0.8f, 0);
                render (block / 2, block - block / 2);
            }
            else render (0, block);
            if (b % 8 == 4) plug->noteOff (testNote, 0);
            song.ppqPosition += block * song.tempo / (60.0 * sr);
        }
        std::printf ("song position jumps in a steady song with 20 notes: %d (1 expected)\n", plug->songJumpsSent() - jumpsBefore);
        std::printf ("reported latency: %d samples\n", plug->latencySamples());
        for (int at : { 0, 1, 37, 100, 255, 256, 400, 511 })
        {
            plug->allNotesOff();
            float floor = 0.0f;
            for (int b = 0; b < 2 * sr / block; ++b) // let the previous note die away
            {
                render (0, block);
                floor = 0.0f;
                for (int i = 0; i < block; ++i) floor = std::max ({ floor, std::abs (l[i]), std::abs (r[i]) });
            }
            int first = -1, loud = -1;
            float pk = 0.0f;
            std::vector<float> tail;
            render (0, at);
            plug->noteOn (testNote, 0.8f, 0);
            render (at, block - at);
            tail.insert (tail.end(), l.begin() + at, l.end());
            for (int b = 0; b < sr / 2 / block; ++b) { render (0, block); tail.insert (tail.end(), l.begin(), l.end()); }
            plug->noteOff (testNote, 0);
            for (float x : tail) pk = std::max (pk, std::abs (x));
            for (int i = 0; i < (int) tail.size(); ++i)
            {
                if (first < 0 && std::abs (tail[(size_t) i]) > floor * 2 + 1e-6f) first = i;
                if (loud < 0 && std::abs (tail[(size_t) i]) > pk * 0.1f) loud = i;
            }
            std::printf ("  note at %3d: first sound after %d samples, 10%% of peak after %d (%.2f ms), peak %.4f, floor %.6f\n",
                         at, first, loud, loud * 1000.0 / sr, pk, floor);
        }
    }

    if (presetSteps > 0)
    {
        // Step through presets like the ">" button, rendering a note after each one.
        const auto presets = flhost::listPresets (*fl, *entry);
        std::printf ("%zu presets\n", presets.size());
        std::vector<float> l (block), r (block);
        float* out[] = { l.data(), r.data() };
        for (int k = 0; k < std::min<int> (presetSteps, (int) presets.size()); ++k)
        {
            if (presets[(size_t) k].native) plug->loadFile (presets[(size_t) k].file.string());
            else
            {
                std::ifstream f (presets[(size_t) k].file, std::ios::binary);
                state::Bytes file { std::istreambuf_iterator<char> (f), {} };
                auto p = state::readFst (file, &err);
                if (! p) { std::printf ("  %s: %s\n", presets[(size_t) k].name.c_str(), err.c_str()); continue; }
                plug->restoreState (p->pluginData);
            }
            pump(); plug->idle(); pump();
            float pk = 0.0f;
            if (info.isGenerator) plug->noteOn (testNote, 0.8f, 0);
            for (int b = 0; b < 40; ++b)
            {
                plug->process (nullptr, out, 2, block);
                for (int i = 0; i < block; ++i) pk = std::max ({ pk, std::abs (l[i]), std::abs (r[i]) });
            }
            if (info.isGenerator) plug->noteOff (testNote, 0);
            std::printf ("  preset %2d %-30s peak %.4f%s\n", k, presets[(size_t) k].name.c_str(), pk, plug->isCrashed() ? "  CRASHED" : "");
        }
    }

    if (automateSeconds > 0)
    {
        // As in a DAW: one thread renders and applies automation while the GUI thread runs the editor and reads values.
        std::atomic<bool> stop { false };
        std::atomic<int> blocks { 0 }, paused { 0 };
        int saves = 0;
        double slowest = 0.0;
        std::thread audio ([&] {
            std::vector<float> l (block, 0.1f), r (block, 0.1f), ol (block), or_ (block);
            const float* in[] = { l.data(), r.data() };
            float* out[] = { ol.data(), or_.data() };
            flhost::Transport t;
            t.playing = true;
            for (int b = 0; ! stop && ! plug->isCrashed(); ++b)
            {
                t.ppqPosition = std::fmod (b * (double) block / sr * t.tempo / 60.0, 16.0); // a four-bar loop
                plug->setTransport (t);
                for (int i = 0; i < plug->numParams(); ++i)
                    if ((b + i) % 3 == 0) plug->setParamNormalized (i, (float) (0.5 + 0.5 * std::sin (b * 0.05 + i)));
                if (! plug->waitUntilReady (block)) ++paused; // Fruitcase would skip this block
                plug->process (info.isGenerator ? nullptr : in, out, 2, block);
                blocks = b;
                Sleep (1);
            }
        });
        const auto end = GetTickCount64() + (ULONGLONG) automateSeconds * 1000;
        while (GetTickCount64() < end && ! plug->isCrashed())
        {
            plug->idle();
            for (int i = 0; i < plug->numParams(); ++i) plug->paramNormalized (i);
            if (editorParent != nullptr) RedrawWindow (editorParent, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
            pump();
            if (saveWhileAutomating && ++saves % 20 == 0) // far more often than Fruitcase does while the user edits
            {
                LARGE_INTEGER f, a, z;
                QueryPerformanceFrequency (&f);
                QueryPerformanceCounter (&a);
                plug->saveState();
                QueryPerformanceCounter (&z);
                slowest = std::max (slowest, (double) (z.QuadPart - a.QuadPart) * 1000.0 / (double) f.QuadPart);
            }
            Sleep (5);
        }
        stop = true;
        audio.join();
        std::printf ("automate: %d blocks, %d paused, %d saves, slowest %.1f ms%s\n", blocks.load(), paused.load(), saves / 20, slowest, plug->isCrashed() ? "  CRASHED" : ", ok");
    }

    // Render: input (for effects) is a 220 Hz sine; generators get a C5 note at 0.25 s for 1 s, then release.
    if (aux) plug->sidechainConnected(); // after the state, as when a DAW connects it late
    std::vector<float> L, R, inL (block), inR (block), outL (block), outR (block);
    double phase = 0.0;
    float peak = 0.0f;
    // --aux: 1 kHz on the sidechain, on and off every 0.25 s.
    std::vector<float> sideL (block), sideR (block);
    std::array<std::array<std::vector<float>, 2>, flhost::AuxAudio::kOutputs> auxBuf;
    for (auto& b : auxBuf) for (auto& c : b) c.resize (block);
    std::array<float, flhost::AuxAudio::kOutputs> auxPeak {};
    double energy[2] {}; int counted[2] {}; // main output while the sidechain is off / on
    flhost::Transport t;
    t.playing = true;
    const char* delayEnv = std::getenv ("FLPROBE_NOTE_DELAY_MS"); // diagnostics: wait for background loading
    const int noteAt = delayEnv ? sr * std::atoi (delayEnv) / 1000 : sr / 4;
    if (delayEnv) Sleep ((DWORD) std::atoi (delayEnv));
    for (int pos = 0; pos < noteAt + sr * 2; pos += block)
    {
        if (info.isGenerator && pos >= noteAt && pos - block < noteAt) plug->noteOn (testNote, 0.8f, 0);
        if (info.isGenerator && pos >= noteAt + sr && pos - block < noteAt + sr) plug->noteOff (testNote, 0);
        for (int i = 0; i < block; ++i) { inL[i] = inR[i] = 0.3f * (float) std::sin (phase); phase += 2 * 3.14159265 * 220 / sr; }
        t.ppqPosition = pos * 2.0 / sr; // 120 BPM
        plug->setTransport (t);
        const float* in[] = { inL.data(), inR.data() };
        float* out[] = { outL.data(), outR.data() };
        flhost::AuxAudio a;
        const bool sideOn = (pos / (sr / 4)) % 2 == 1;
        for (int i = 0; i < block; ++i)
            sideL[i] = sideR[i] = sideOn ? 0.9f * (float) std::sin ((pos + i) * 2 * 3.14159265 * 1000 / sr) : 0.0f;
        a.in[0][0] = sideL.data(); a.in[0][1] = sideR.data();
        for (size_t k = 0; k < auxBuf.size(); ++k)
            for (size_t c = 0; c < 2; ++c) a.out[k][c] = auxBuf[k][c].data();
        plug->process (in, out, 2, block, aux ? &a : nullptr);
        for (int i = 0; i < block; ++i) peak = std::max ({ peak, std::abs (outL[i]), std::abs (outR[i]) });
        for (int i = 0; i < block; ++i) energy[sideOn] += outL[i] * outL[i];
        counted[sideOn] += block;
        for (size_t k = 0; aux && k < auxBuf.size(); ++k)
            for (float x : auxBuf[k][0]) auxPeak[k] = std::max (auxPeak[k], std::abs (x));
        L.insert (L.end(), outL.begin(), outL.end());
        R.insert (R.end(), outR.begin(), outR.end());
        if ((pos / block) % 8 == 0) { plug->idle(); pump(); }
    }
    std::printf ("rendered 2 s, peak %.4f%s\n", peak, plug->isCrashed() ? "  CRASHED (plugin disabled)" : "");
    if (aux)
    {
        std::printf ("aux: main RMS %.4f with the sidechain off, %.4f on; extra outputs' peaks:",
                     std::sqrt (energy[0] / std::max (1, counted[0])), std::sqrt (energy[1] / std::max (1, counted[1])));
        for (float p : auxPeak) std::printf (" %.4f", p);
        std::printf ("\n");
    }
    if (! wavPath.empty()) { writeWav (wavPath, L, R, sr); std::printf ("wrote %s\n", wavPath.c_str()); }

    if (editorParent != nullptr) { plug->closeEditor(); DestroyWindow (editorParent); }

    const auto saved = plug->saveState();
    std::printf ("saveState: %zu bytes\n", saved.size());
    if (! saveStatePath.empty())
    {
        state::PluginState ps; // as Fruitcase saves it (FLBR v3)
        ps.pluginId = entry->id;
        ps.relPath = entry->relPath;
        ps.absPath = entry->dll.string();
        ps.platform = state::currentPlatform();
        ps.data = saved;
        const auto blob = state::write (ps);
        std::ofstream (saveStatePath, std::ios::binary).write ((const char*) blob.data(), (std::streamsize) blob.size());
        std::printf ("wrote FLBR state %s (%zu bytes)\n", saveStatePath.c_str(), blob.size());
    }
    if (! savePresetPath.empty())
    {
        state::FstPreset p; // as Fruitcase's "Save" button writes it
        p.pluginName = flhost::presetPluginName (*entry, info.longName);
        p.flVersion = flhost::flVersionString (*fl);
        p.pluginInfo = state::fstPluginInfo (info.isGenerator);
        p.pluginData = saved;
        const auto file = state::writeFst (p);
        std::ofstream (savePresetPath, std::ios::binary).write ((const char*) file.data(), (std::streamsize) file.size());
        std::printf ("wrote preset %s (%zu bytes, FL %s)\n", savePresetPath.c_str(), file.size(), p.flVersion.c_str());
    }
    plug->restoreState (saved);
    const auto again = plug->saveState();
    std::printf ("state round trip: %s\n", again == saved ? "identical" : "differs (may be normal)");
    if (plug->isCrashed()) { std::printf ("result: plugin crashed\n"); return 3; }
    if (holdNote && info.isGenerator)
    {
        // Destroy with a voice still sounding, as a validator or a DAW closing mid-note may.
        std::vector<float> l (block), r (block);
        float* out[] = { l.data(), r.data() };
        plug->noteOn (testNote, 0.8f, 0);
        for (int b = 0; b < 8; ++b) plug->process (nullptr, out, 2, block);
        std::printf ("note held\n");
    }
    std::printf ("destroying\n");
    plug.reset(); // popups shown while the plugin shuts down appear between these two lines
    pump();
    std::printf ("destroyed\n");
    std::printf ("result: ok\n");
    return 0;
}
