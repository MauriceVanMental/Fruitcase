// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

namespace fruitcase
{

// One of the fixed automation slots. Its display name follows whichever hosted FL parameter
// it is mapped to; the stable ID ("slot001"...) never changes so host automation survives.
class SlotParameter final : public juce::HostedAudioProcessorParameter
{
public:
    // Every slot starts at this marker value, like the first Fruitcase build. Ableton's undo
    // baseline for a parameter is the value it read when the device was created and can't be updated later
    // (trace, 2026-12-07), so a slot assigned later undoes to the marker: the marker then means "the FL knob's
    // value before its first move" (startValue).
    static constexpr float kUntouched = 0.1234567687f;
    static bool isUntouched (float v) { return std::abs (v - kUntouched) < 1.0e-6f; }

    explicit SlotParameter (int slotIndex);

    // The FL knob's value before its first move, which the marker stands for.
    void setStartValue (float v) { startValue.store (juce::jlimit (0.0f, 1.0f, v)); }
    // The value meant by a slot value v: the start value for the marker, else v itself.
    float resolve (float v) const { return isUntouched (v) ? startValue.load() : v; }

    void setDisplayName (const juce::String& newName); // call processor's updateHostDisplay afterwards
    void setActive (bool shouldBeActive) { active.store (shouldBeActive); }
    bool isActive() const { return active.load(); }
    int  getSlotIndex() const { return slot; }

    // juce::AudioProcessorParameter
    float getValue() const override { return value.load(); }
    void  setValue (float newValue) override { value.store (juce::jlimit (0.0f, 1.0f, newValue)); }
    float getDefaultValue() const override { return defaultValue.load(); }
    void  setDefaultValue (float v) { defaultValue.store (juce::jlimit (0.0f, 1.0f, v)); }
    juce::String getName (int maximumStringLength) const override;
    juce::String getLabel() const override { return {}; }
    juce::String getText (float v, int maximumStringLength) const override;
    float getValueForText (const juce::String& text) const override;
    bool  isAutomatable() const override { return true; }

    // juce::HostedAudioProcessorParameter
    juce::String getParameterID() const override { return id; }

private:
    const int slot;
    const juce::String id;
    std::atomic<float> value { kUntouched };
    std::atomic<float> defaultValue { kUntouched }; // a reset to default restores the start value
    std::atomic<float> startValue { 0.0f };
    std::atomic<bool> active { false };
    mutable juce::SpinLock nameLock;
    juce::String name;
};

} // namespace fruitcase
