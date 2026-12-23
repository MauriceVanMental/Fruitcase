// SPDX-License-Identifier: AGPL-3.0-or-later
// Keeps the MIDI of blocks that couldn't be played because the hosted plugin was busy (state being saved, a preset
// being loaded), so no note is lost and no note-off goes missing. Audio thread only; never allocates after prepare().
#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

#include <algorithm>
#include <array>
#include <cstdint>

namespace fruitcase
{

class MissedMidi
{
public:
    static constexpr int kMaxEvents = 512;

    void prepare() { merged.ensureSize (32768); }
    void clear() { count = 0; elapsed = 0; overflowed = false; }

    // A block of numSamples that wasn't played.
    void keep (const juce::MidiBuffer& midi, int numSamples)
    {
        for (const auto m : midi)
        {
            if (m.numBytes < 1 || m.numBytes > 3) continue; // SysEx: FL plugins never get it
            if (count == kMaxEvents) { count = 0; overflowed = true; }
            auto& e = events[(size_t) count++];
            e = {};
            std::copy (m.data, m.data + m.numBytes, e.data);
            e.size = m.numBytes;
            e.time = elapsed + m.samplePosition;
        }
        elapsed += numSamples;
    }

    // The events to play in this block: the missed ones first, then the block's own. A note that began and ended
    // while the plugin was busy keeps its length if the gap was at most shortGap samples; after a longer gap it is
    // left out, so a slow preset load doesn't end in a burst of old notes. Notes still held start now.
    const juce::MidiBuffer& take (const juce::MidiBuffer& midi, int numSamples, int shortGap)
    {
        if (count == 0 && ! overflowed) { elapsed = 0; return midi; }

        merged.clear();
        const bool isShort = elapsed <= shortGap;
        if (overflowed) // events were lost: end everything rather than leave notes hanging
            for (int ch = 1; ch <= 16; ++ch) merged.addEvent (juce::MidiMessage::allNotesOff (ch), 0);

        for (int i = 0; i < count; ++i)
        {
            const auto& e = events[(size_t) i];
            if (e.isNoteOn() && ! isShort && find (i + 1, e, false) >= 0) continue;
            int at = 0;
            if (e.isNoteOff() && isShort)
            {
                const int on = findLastOn (i, e);
                if (on >= 0 && find (i + 1, e, true) < 0)
                {
                    at = (int) std::clamp<std::int64_t> (e.time - events[(size_t) on].time, 0, std::max (0, numSamples - 1));
                    for (const auto m : midi) // the same key played again in this block must not be cut off
                        if (m.numBytes == 3 && (m.data[0] & 0xe0) == 0x80 && (m.data[0] & 0x0f) == (e.data[0] & 0x0f)
                            && m.data[1] == e.data[1])
                        {
                            at = std::min (at, std::max (0, m.samplePosition));
                            break;
                        }
                }
            }
            merged.addEvent (e.data, e.size, at);
        }
        merged.addEvents (midi, 0, -1, 0);
        clear();
        return merged;
    }

private:
    struct Event
    {
        std::uint8_t data[3] {};
        int size = 0;
        std::int64_t time = 0;
        bool isNoteOn() const { return size == 3 && (data[0] & 0xf0) == 0x90 && data[2] != 0; }
        bool isNoteOff() const { return size == 3 && ((data[0] & 0xf0) == 0x80 || ((data[0] & 0xf0) == 0x90 && data[2] == 0)); }
        bool sameKey (const Event& o) const { return (data[0] & 0x0f) == (o.data[0] & 0x0f) && data[1] == o.data[1]; }
    };

    // First note-on (or note-off) for the same key from index `from` on, -1 if none.
    int find (int from, const Event& e, bool on) const
    {
        for (int i = from; i < count; ++i)
        {
            const auto& o = events[(size_t) i];
            if ((on ? o.isNoteOn() : o.isNoteOff()) && o.sameKey (e)) return i;
        }
        return -1;
    }

    int findLastOn (int before, const Event& e) const
    {
        for (int i = before - 1; i >= 0; --i)
            if (events[(size_t) i].isNoteOn() && events[(size_t) i].sameKey (e)) return i;
        return -1;
    }

    std::array<Event, kMaxEvents> events {};
    int count = 0;
    std::int64_t elapsed = 0; // samples missed so far
    bool overflowed = false;
    juce::MidiBuffer merged;
};

} // namespace fruitcase
