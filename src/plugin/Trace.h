// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
// Developer-only trace log (cmake -DFRUITCASE_TRACE=ON, i.e. tools\build.cmd trace). Records what the DAW does with
// each Fruitcase instance (parameter sets, edits, gestures, restarts, state calls) to
// %LOCALAPPDATA%\Fruitcase\trace\trace-<date>-<pid>.log. In normal builds every call compiles to nothing.

#include <juce_core/juce_core.h>

namespace fruitcase::trace
{
#if FRUITCASE_TRACE
constexpr bool enabled = true;
void event (const void* instance, const char* what, int index = -1, double value = 0.0, int extra = 0);
void text (const void* instance, const char* what, const juce::String& text);
#else
constexpr bool enabled = false;
inline void event (const void*, const char*, int = -1, double = 0.0, int = 0) {}
inline void text (const void*, const char*, const juce::String&) {}
#endif
} // namespace fruitcase::trace
