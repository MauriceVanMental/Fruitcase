// SPDX-License-Identifier: AGPL-3.0-or-later
#include "SlotParameter.h"

namespace fruitcase
{

static juce::String emptySlotName (int slot) { return "Slot " + juce::String (slot + 1); }

SlotParameter::SlotParameter (int slotIndex)
    : slot (slotIndex),
      id ("slot" + juce::String (slotIndex + 1).paddedLeft ('0', 3)),
      name (emptySlotName (slotIndex))
{
}

void SlotParameter::setDisplayName (const juce::String& newName)
{
    const juce::SpinLock::ScopedLockType lock (nameLock);
    name = newName.isEmpty() ? emptySlotName (slot) : newName;
}

juce::String SlotParameter::getName (int maximumStringLength) const
{
    const juce::SpinLock::ScopedLockType lock (nameLock);
    return name.substring (0, maximumStringLength);
}

juce::String SlotParameter::getText (float v, int maximumStringLength) const
{
    // Later: ask the hosted plugin for its own value text.
    return juce::String (resolve (v), 3).substring (0, maximumStringLength);
}

float SlotParameter::getValueForText (const juce::String& text) const
{
    return juce::jlimit (0.0f, 1.0f, text.getFloatValue());
}

} // namespace fruitcase
