// crashcheck: crashes a real FL effect on purpose, inside the actual Fruitcase plugin, and checks that saving and
// reloading keep its settings. Usage: crashcheck [PluginId] [--picture out.png]
// SPDX-License-Identifier: AGPL-3.0-or-later
#include "plugin/PluginEditor.h"
#include "plugin/PluginProcessor.h"
#include "state/Flbr.h"

#include <windows.h>

#include <cstdio>

using namespace fruitcase;

static int failures = 0;
static void check (bool ok, const char* what)
{
    std::printf ("%s  %s\n", ok ? "ok  " : "FAIL", what);
    failures += ok ? 0 : 1;
}

// Names the place of a fault outside the crash guard; that one would take a DAW down.
static LONG WINAPI report (EXCEPTION_POINTERS* e)
{
    CONTEXT c = *e->ContextRecord;
    std::printf ("UNGUARDED FAULT 0x%08lx\n", e->ExceptionRecord->ExceptionCode);
    for (int f = 0; f < 16 && c.Rip != 0; ++f)
    {
        HMODULE m = nullptr;
        char n[MAX_PATH] {};
        GetModuleHandleExW (GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR) c.Rip, &m);
        if (m != nullptr) GetModuleFileNameA (m, n, MAX_PATH);
        std::printf ("    #%d %s+0x%llx\n", f, n, (unsigned long long) (c.Rip - (DWORD64) m));
        DWORD64 base = 0;
        void* data = nullptr;
        DWORD64 frame = 0;
        if (auto* fe = RtlLookupFunctionEntry (c.Rip, &base, nullptr)) RtlVirtualUnwind (UNW_FLAG_NHANDLER, base, c.Rip, fe, &c, &data, &frame, nullptr);
        else { c.Rip = *(DWORD64*) c.Rsp; c.Rsp += 8; }
    }
    std::fflush (stdout);
    return EXCEPTION_EXECUTE_HANDLER;
}

static void pump (int ms) // timers and messages run, as in a DAW
{
    const auto end = GetTickCount64() + (ULONGLONG) ms;
    while (GetTickCount64() < end)
    {
        MSG m;
        while (PeekMessageW (&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage (&m); DispatchMessageW (&m); }
        Sleep (5);
    }
}

static state::PluginState saved (FruitcaseProcessor& p, juce::MemoryBlock& blob)
{
    p.getStateInformation (blob);
    return state::read (static_cast<const std::uint8_t*> (blob.getData()), blob.getSize()).value_or (state::PluginState {});
}

static bool pick (FruitcaseProcessor& p, const juce::String& id)
{
    for (const auto& e : p.getAvailablePlugins())
        if (juce::String (e.id) == id) return p.loadPlugin (e);
    return false;
}

int main (int argc, char** argv)
{
    SetUnhandledExceptionFilter (report);
    juce::String id = "Gross Beat", picture;
    bool crash = true, quitAtOnce = false; // --quit: ends like a DAW that is closed with the plugins loaded
    for (int i = 1; i < argc; ++i)
        if (juce::String (argv[i]) == "--picture" && i + 1 < argc) picture = argv[++i];
        else if (juce::String (argv[i]) == "--no-crash") crash = false; // only opens and closes the plugin
        else if (juce::String (argv[i]) == "--quit") quitAtOnce = true;
        else id = argv[i];

    juce::ScopedJuceInitialiser_GUI gui;
    FruitcaseProcessor p;
    p.prepareToPlay (44100.0, 512);
    if (! pick (p, id)) { std::printf ("could not load %s: %s\n", id.toRawUTF8(), p.getStatusText().toRawUTF8()); return 2; }
    std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
    editor->setTopLeftPosition (-4000, -4000);
    editor->addToDesktop (0);
    editor->setVisible (true);
    pump (1000);
    if (p.getPresets().size() > 1) p.loadPreset (1);
    pump (200);
    p.getHosted()->setParamNormalized (0, 0.5f); // an edit after the preset, never saved by the DAW
    pump (2000);
    const float knob = p.getHosted()->paramNormalized (0);
    const auto preset = p.getPresetName();

    if (! crash) return 0;
    p.getHosted()->simulateCrash();
    pump (200);
    check (p.hasCrashed(), "the crash is noticed");
    std::printf ("      message: %s\n", p.getStatusText().toRawUTF8());
    if (picture.isNotEmpty())
    {
        juce::FileOutputStream out { juce::File (picture) };
        juce::PNGImageFormat().writeImageToStream (editor->createComponentSnapshot (editor->getLocalBounds()), out);
    }

    juce::MemoryBlock blob;
    const auto afterCrash = saved (p, blob);
    check (! afterCrash.data.empty(), "saving after the crash writes the settings");
    check (juce::String (afterCrash.presetName) == preset, "and the preset name");
    if (p.getPresets().size() > 1) check (! p.loadPreset (0) && p.getPresetName() == preset, "a crashed plugin takes no preset");

    FruitcaseProcessor reopened; // the project opened again
    reopened.prepareToPlay (44100.0, 512);
    reopened.setStateInformation (blob.getData(), (int) blob.getSize());
    pump (200);
    check (reopened.getHosted() != nullptr && ! reopened.hasCrashed(), "the project opens again");
    check (reopened.getHosted() != nullptr && std::abs (reopened.getHosted()->paramNormalized (0) - knob) < 0.001f, "with the last edit");

    check (p.reloadCrashed() && ! p.hasCrashed(), "Reload starts the plugin again");
    pump (500);
    check (! p.hasCrashed() && std::abs (p.getHosted()->paramNormalized (0) - knob) < 0.001f, "with the last edit");
    check (p.getPresetName() == preset, "and the preset name");
    juce::MemoryBlock again;
    const auto afterReload = saved (p, again);
    check (afterReload.paramMap == afterCrash.paramMap, "automation stays on the same knobs");
    check (afterReload.data.size() == afterCrash.data.size(), "and the settings have the same size as before");

    editor.reset();
    pump (100);
    if (! quitAtOnce)
    {
        p.unloadPlugin();
        reopened.unloadPlugin();
    }
    if (! quitAtOnce) pump (500); // whatever is left of the crashed plugin still gets messages here
    std::printf ("result: %s\n", failures == 0 ? "ok" : "FAILED");
    return failures == 0 ? 0 : 1;
}
