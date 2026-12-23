// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include <juce_data_structures/juce_data_structures.h>
#include <juce_events/juce_events.h>

#include "UpdateInfo.h"

#include <atomic>
#include <memory>

namespace fruitcase::update
{

// Looks for a newer Fruitcase on GitHub and downloads its installer. Shared by all instances in the process
// (juce::SharedResourcePointer). Does nothing until an editor opens. All public functions are for the message
// thread; the network runs on its own thread. Listeners are told about every change of state.
class UpdateChecker final : public juce::ChangeBroadcaster,
                            private juce::Thread,
                            private juce::AsyncUpdater
{
public:
    UpdateChecker();
    UpdateChecker (const juce::String& currentVersion, const juce::File& dataFolder); // for tests
    ~UpdateChecker() override;

    enum class State { idle, checking, downloading };
    enum class Outcome { none, upToDate, checkFailed, downloadFailed };

    State getState() const { return state; }
    Outcome getLastOutcome() const { return outcome; }
    juce::String getCurrentVersion() const { return version; }
    // The newer version on offer, if any (not one the user chose to skip).
    const std::optional<UpdateInfo>& getUpdate() const { return offered; }
    bool isInstallerReady() const { return installerReady; }
    int getDownloadPercent() const { return percent; }

    bool isAutomatic();
    void setAutomatic (bool);

    void editorOpened();  // checks at most once a day, if automatic checks are on
    void checkNow();      // also brings back a skipped version
    void skipUpdate();
    void download();
    bool startInstaller(); // false if the file is damaged or the user refused the admin prompt

private:
    juce::PropertiesFile& settings(); // valid until the next call
    juce::File installerFile (const UpdateInfo&) const;
    void loadOffer();
    void launch (State);
    void run() override;
    void runCheck();
    void runDownload();
    bool fetch (const juce::String& url, juce::OutputStream&, juce::int64 maxBytes, bool showProgress);
    void handleAsyncUpdate() override;

    const juce::String realVersion;
    juce::String version;
    const juce::File folder;
    std::unique_ptr<juce::PropertiesFile> props;

    State state = State::idle;
    Outcome outcome = Outcome::none;
    std::optional<UpdateInfo> offered;
    bool installerReady = false;

    // The running job. Set before the thread starts and read after it has reported back.
    State job = State::idle;
    UpdateInfo jobInfo;
    bool jobOk = false;
    std::optional<UpdateInfo> jobFound;
    std::atomic<int> percent { 0 };

    juce::CriticalSection streamLock;
    juce::WebInputStream* stream = nullptr; // so the destructor can cancel a blocked connection
    bool cancelled = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (UpdateChecker)
};

} // namespace fruitcase::update
