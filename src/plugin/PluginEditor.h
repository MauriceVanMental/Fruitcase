// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

namespace fruitcase
{
class FruitcaseProcessor;

// Top bar (plugin picker + status) with the hosted FL plugin's own editor embedded below.
class FruitcaseEditor final : public juce::AudioProcessorEditor,
                              private juce::ChangeListener,
                              private juce::Timer
{
public:
    explicit FruitcaseEditor (FruitcaseProcessor&);
    ~FruitcaseEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    static constexpr int kBarHeight = 40;

    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override;
    void refresh();
    void attachHostedEditor();
    void detachHostedEditor();
    void fitToHostedEditor (int physicalW, int physicalH);
    double physicalScale() const;

    FruitcaseProcessor& processor;
    void showPresetMenu();
    void stepPreset (int delta);
    void savePresetAs();

    void refreshUpdateButton();
    void showUpdateMenu();
    void showMoreMenu();
    void showNotice (const juce::String&, int ms = 6000); // in place of the status text, for a few seconds

    juce::ComboBox picker;
    juce::TextButton presetButton { "Presets" }, prevButton { "<" }, nextButton { ">" }, saveButton { "Save" };
    juce::TextButton updateButton, moreButton { "..." }, reloadButton { "Reload" };
    juce::TooltipWindow tooltips { this };
    int noticeTicks = 0;
    int knobMovesShown = 0;
    bool askedForCheck = false; // only a check the user asked for reports "up to date" or a failure
    std::unique_ptr<juce::FileChooser> saveChooser;
    juce::Label status;
    bool hostedEditorOpen = false;
    const void* attachedPlugin = nullptr; // identity only, never dereferenced

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FruitcaseEditor)
};
} // namespace fruitcase
