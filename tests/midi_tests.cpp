// SPDX-License-Identifier: AGPL-3.0-or-later
// MIDI that arrives while the hosted plugin is busy.
#include "plugin/MissedMidi.h"

#include <cstdio>
#include <string>

using juce::MidiBuffer;
using juce::MidiMessage;

static int failures = 0;

static MidiMessage on (int note) { return MidiMessage::noteOn (1, note, (juce::uint8) 100); }
static MidiMessage off (int note) { return MidiMessage::noteOff (1, note); }

static std::string text (const MidiBuffer& b)
{
    std::string s;
    for (const auto m : b)
    {
        const auto msg = m.getMessage();
        const std::string what = msg.isNoteOn() ? "on" + std::to_string (msg.getNoteNumber())
                               : msg.isNoteOff() ? "off" + std::to_string (msg.getNoteNumber())
                               : msg.isAllNotesOff() ? "alloff" : "other";
        s += (s.empty() ? "" : " ") + what + "@" + std::to_string (m.samplePosition);
    }
    return s;
}

static void check (const char* name, const std::string& got, const std::string& want)
{
    if (got == want) return;
    std::printf ("FAIL %s: got '%s', want '%s'\n", name, got.c_str(), want.c_str());
    ++failures;
}

int main()
{
    constexpr int kBlock = 512, kShort = 4410;
    const auto play = [] (std::initializer_list<MidiBuffer> missed, const MidiBuffer& now)
    {
        fruitcase::MissedMidi m;
        m.prepare();
        for (const auto& b : missed) m.keep (b, kBlock);
        const auto first = text (m.take (now, kBlock, kShort));
        check ("nothing is played twice", text (m.take ({}, kBlock, kShort)), "");
        return first;
    };
    const auto buf = [] (std::initializer_list<std::pair<MidiMessage, int>> ev)
    {
        MidiBuffer b;
        for (const auto& [m, at] : ev) b.addEvent (m, at);
        return b;
    };

    check ("no gap", play ({}, buf ({ { on (60), 7 } })), "on60@7");
    check ("missed note-on", play ({ buf ({ { on (60), 100 } }) }, buf ({ { on (62), 5 } })), "on60@0 on62@5");
    check ("missed note-off", play ({ buf ({ { off (60), 100 } }) }, {}), "off60@0");
    check ("short note keeps its length", play ({ buf ({ { on (60), 100 }, { off (60), 300 } }) }, {}), "on60@0 off60@200");
    check ("length across two missed blocks", play ({ buf ({ { on (60), 500 } }), buf ({ { off (60), 20 } }) }, {}), "on60@0 off60@32");
    check ("long note is cut to the block", play ({ buf ({ { on (60), 0 } }), buf ({ { off (60), 400 } }) }, {}), "on60@0 off60@511");
    check ("struck again in this block", play ({ buf ({ { on (60), 0 }, { off (60), 300 } }) }, buf ({ { on (60), 10 } })), "on60@0 off60@10 on60@10");
    check ("struck again in the gap", play ({ buf ({ { on (60), 0 }, { off (60), 90 }, { on (60), 100 } }) }, {}), "on60@0 off60@0 on60@0");

    {
        fruitcase::MissedMidi m; // a long gap: finished notes are left out, held ones start now
        m.prepare();
        m.keep (buf ({ { on (60), 0 }, { off (60), 50 }, { on (64), 60 } }), kBlock);
        for (int i = 0; i < 100; ++i) m.keep ({}, kBlock);
        check ("long gap", text (m.take ({}, kBlock, kShort)), "off60@0 on64@0");
    }
    {
        fruitcase::MissedMidi m; // too many events: everything ends, nothing hangs
        m.prepare();
        MidiBuffer cc;
        for (int i = 0; i < fruitcase::MissedMidi::kMaxEvents; ++i) cc.addEvent (MidiMessage::controllerEvent (1, 1, i % 128), 0);
        m.keep (cc, kBlock);
        m.keep (buf ({ { on (60), 0 } }), kBlock);
        const auto s = text (m.take ({}, kBlock, kShort));
        check ("overflow", s.substr (0, 8) + s.substr (s.size() - 6), "alloff@0on60@0");
    }

    std::printf (failures == 0 ? "midi tests passed\n" : "%d midi test(s) failed\n", failures);
    return failures == 0 ? 0 : 1;
}
