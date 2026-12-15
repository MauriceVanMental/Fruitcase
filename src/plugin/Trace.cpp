// SPDX-License-Identifier: AGPL-3.0-or-later
#include "Trace.h"

#if FRUITCASE_TRACE
#include <juce_events/juce_events.h>
#include <cstdio>
#include <map>
#include <mutex>

namespace fruitcase::trace
{
namespace
{
// One file per DAW process, opened on the first event. Every line is flushed at once so a crash loses nothing.
// Writes happen under a mutex, also on the audio thread: acceptable in a developer-only build.
struct Log
{
    std::mutex lock;
    std::FILE* file = nullptr;
    bool triedOpen = false;
    std::map<const void*, int> instances; // instance pointer -> #1, #2, ... in order of appearance
    const double start = juce::Time::getMillisecondCounterHiRes();

    std::FILE* get()
    {
        if (triedOpen) return file;
        triedOpen = true;
        const auto dir = juce::File::getSpecialLocation (juce::File::windowsLocalAppData).getChildFile ("Fruitcase/trace");
        dir.createDirectory();
        // One file per DAW process: the time it started plus a random tag (two processes may start together).
        const auto name = "trace-" + juce::Time::getCurrentTime().formatted ("%Y%m%d-%H%M%S") + "-"
                        + juce::String::toHexString (juce::Random::getSystemRandom().nextInt (0xffff)) + ".log";
        const auto f = dir.getChildFile (name);
       #if JUCE_WINDOWS
        file = _wfopen (f.getFullPathName().toWideCharPointer(), L"ab");
       #else
        file = std::fopen (f.getFullPathName().toRawUTF8(), "ab");
       #endif
        if (file != nullptr)
            std::fprintf (file, "# Fruitcase trace %s, host %s\n# ms thread instance event slot value extra\n",
                          juce::Time::getCurrentTime().toString (true, true, true, true).toRawUTF8(),
                          juce::File::getSpecialLocation (juce::File::hostApplicationPath).getFileName().toRawUTF8());
        return file;
    }

    int instanceNumber (const void* p)
    {
        if (p == nullptr) return 0;
        auto [it, inserted] = instances.emplace (p, (int) instances.size() + 1);
        return it->second;
    }

    void prefix (std::FILE* f, const void* instance)
    {
        const bool msg = juce::MessageManager::existsAndIsCurrentThread();
        std::fprintf (f, "%10.3f %s #%d ", juce::Time::getMillisecondCounterHiRes() - start,
                      msg ? "M" : "A", instanceNumber (instance));
    }
};

Log& log()
{
    static Log* l = new Log(); // never destroyed: events may arrive during DLL unload
    return *l;
}
} // namespace

void event (const void* instance, const char* what, int index, double value, int extra)
{
    auto& l = log();
    const std::scoped_lock sl (l.lock);
    if (auto* f = l.get())
    {
        l.prefix (f, instance);
        std::fprintf (f, "%s %d %.6f %d\n", what, index, value, extra);
        std::fflush (f);
    }
}

void text (const void* instance, const char* what, const juce::String& t)
{
    auto& l = log();
    const std::scoped_lock sl (l.lock);
    if (auto* f = l.get())
    {
        l.prefix (f, instance);
        std::fprintf (f, "%s %s\n", what, t.toRawUTF8());
        std::fflush (f);
    }
}
} // namespace fruitcase::trace

// Called by the trace hooks patched into JUCE's VST3 wrapper (cmake/patches/juce-vst3-trace.patch).
namespace juce
{
void fruitcaseTrace (const void* instance, const char* what, int index, double value, int extra)
{
    fruitcase::trace::event (instance, what, index, value, extra);
}

// Undo experiment switch: the number in %LOCALAPPDATA%\Fruitcase\trace\variant.txt (0 if missing), read at
// every gesture so it can be changed while the DAW runs. Bits: 1 group edit, 2 setDirty, 4 values restart, 8 no start delay for new slots.
int fruitcaseUndoVariant()
{
    const auto f = juce::File::getSpecialLocation (juce::File::windowsLocalAppData).getChildFile ("Fruitcase/trace/variant.txt");
    const int v = f.existsAsFile() ? f.loadFileAsString().trim().getIntValue() : 0;
    fruitcase::trace::event (nullptr, "undoVariant", -1, 0.0, v);
    return v;
}
} // namespace juce
#endif
