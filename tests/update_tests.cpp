// SPDX-License-Identifier: AGPL-3.0-or-later
// Update check: reading GitHub's release list and verifying installers. Offline unless started with --live, which
// checks and downloads the newest real release (it never starts the installer).
#include "update/UpdateChecker.h"

#include <cstdio>
#include <functional>

using namespace fruitcase::update;

static int failures = 0;

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (! (cond)) { std::printf ("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); ++failures; } \
    } while (0)

static const juce::String kHash = juce::String::repeatedString ("ab", 32);

static juce::String release (const juce::String& version, const juce::String& digest, const char* state = "uploaded",
                             bool draft = false)
{
    return R"({"tag_name":"v)" + version + R"(","draft":)" + (draft ? "true" : "false")
         + R"(,"prerelease":true,"assets":[{"name":"Fruitcase-Setup-)" + version + R"(.exe","state":")" + state
         + R"(","size":1234,"digest":")" + digest + R"("}]})";
}

static juce::String versionFound (const juce::String& json, const juce::String& current)
{
    std::optional<UpdateInfo> found;
    if (! findUpdate (json, current, found)) return "error";
    return found ? found->version : juce::String ("none");
}

static void offlineTests (const juce::File& folder)
{
    CHECK (parseVersion ("v0.1.10") == (Version { 0, 1, 10 }));
    for (auto* bad : { "", "1.2", "1.2.3.4", "1.2.3-beta", "1..3", "vv1.2.3", "1.2.9999999" }) CHECK (! parseVersion (bad));

    const auto good = "sha256:" + kHash;
    const auto list = "[" + release ("0.1.2", good) + "," + release ("0.1.10", good) + "," + release ("0.1.9", good) + "]";
    CHECK (versionFound (list, "0.1.1") == "0.1.10"); // by number, not by text or order
    CHECK (versionFound (list, "0.1.10") == "none");
    CHECK (versionFound (list, "0.2.0") == "none");
    CHECK (versionFound ("[]", "0.1.1") == "none");

    // Not offered: drafts, and installers that are missing, still uploading or can't be verified.
    CHECK (versionFound ("[" + release ("0.2.0", good, "uploaded", true) + "]", "0.1.1") == "none");
    CHECK (versionFound ("[" + release ("0.2.0", good, "starter") + "]", "0.1.1") == "none");
    CHECK (versionFound ("[" + release ("0.2.0", "") + "," + release ("0.1.2", good) + "]", "0.1.1") == "0.1.2");
    CHECK (versionFound (R"([{"tag_name":"v0.2.0","assets":[]}])", "0.1.1") == "none");
    CHECK (versionFound (R"([1, null, {"tag_name":5}])", "0.1.1") == "none");

    CHECK (versionFound (R"({"message":"API rate limit exceeded"})", "0.1.1") == "error");
    CHECK (versionFound (list.dropLastCharacters (20), "0.1.1") == "error");
    CHECK (versionFound ("", "0.1.1") == "error");

    UpdateInfo info;
    info.version = "0.1.2";
    CHECK (info.installerUrl() == "https://github.com/MauriceVanMental/Fruitcase/releases/download/v0.1.2/Fruitcase-Setup-0.1.2.exe");
    const auto file = folder.getChildFile ("x.exe");
    file.replaceWithText ("abc");
    info.size = 3;
    info.sha256 = "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"; // SHA-256 of "abc"
    CHECK (verifyInstaller (file, info));
    file.replaceWithText ("abd");
    CHECK (! verifyInstaller (file, info));
    CHECK (! verifyInstaller (folder.getChildFile ("missing.exe"), info));

    UpdateChecker off ("0.0.9", folder);
    CHECK (off.isAutomatic());
    off.setAutomatic (false);
    CHECK (! off.isAutomatic());
    off.editorOpened();
    CHECK (off.getState() == UpdateChecker::State::idle); // switched off: no network
}

static bool waitFor (const std::function<bool()>& done)
{
    for (int i = 0; i < 1200 && ! done(); ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
    return done();
}

static void liveTests (const juce::File& folder)
{
    using State = UpdateChecker::State;
    UpdateChecker u ("0.0.9", folder);
    const auto idle = [&u] { return u.getState() == State::idle; };
    u.editorOpened();
    CHECK (u.getState() == State::checking);
    CHECK (waitFor (idle));
    CHECK (u.getUpdate().has_value());
    if (! u.getUpdate()) return;
    std::printf ("offered: %s\n", u.getUpdate()->version.toRawUTF8());
    u.editorOpened();
    CHECK (idle()); // once a day
    u.download();
    CHECK (waitFor (idle));
    CHECK (u.isInstallerReady());

    UpdateChecker other ("0.0.9", folder); // another DAW: knows the offer and the file without the network
    other.editorOpened();
    CHECK (other.getState() == State::idle && other.isInstallerReady());
    other.skipUpdate();
    CHECK (! other.getUpdate());
    other.checkNow();
    CHECK (waitFor ([&other] { return other.getState() == State::idle; }));
    CHECK (other.getUpdate().has_value());

    UpdateChecker current ("999.0.0", folder); // after updating: nothing offered, the installer is deleted
    current.checkNow();
    CHECK (waitFor ([&current] { return current.getState() == State::idle; }));
    CHECK (current.getLastOutcome() == UpdateChecker::Outcome::upToDate);
    CHECK (folder.getChildFile ("updates").getNumberOfChildFiles (juce::File::findFiles) == 0);

    // Removing the plugin in the middle of a check must not hold up the DAW.
    for (int delay : { 0, 5, 50, 150 })
    {
        auto doomed = std::make_unique<UpdateChecker> ("0.0.9", folder);
        doomed->checkNow();
        juce::Thread::sleep (delay);
        const auto start = juce::Time::getMillisecondCounter();
        doomed.reset();
        const auto took = juce::Time::getMillisecondCounter() - start;
        std::printf ("cancelled after %d ms: took %u ms\n", delay, (unsigned) took);
        CHECK (took < 1000);
    }
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juce;
    const auto folder = juce::File::getSpecialLocation (juce::File::tempDirectory)
                            .getNonexistentChildFile ("fruitcase-update-test", "");
    folder.createDirectory();
    offlineTests (folder);
    folder.getChildFile ("updates.xml").deleteFile();
    if (argc > 1 && juce::String (argv[1]) == "--live") liveTests (folder);
    folder.deleteRecursively();
    std::printf (failures == 0 ? "update tests passed\n" : "%d update test(s) FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
