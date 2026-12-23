// SPDX-License-Identifier: AGPL-3.0-or-later
#include "UpdateChecker.h"

namespace fruitcase::update
{

static constexpr juce::int64 kCheckEveryMs = 24 * 60 * 60 * 1000;
static constexpr juce::int64 kRetryAfterMs = 60 * 60 * 1000; // after a failed check, e.g. offline
static constexpr int kTimeoutMs = 10000;

UpdateChecker::UpdateChecker()
    : UpdateChecker (FRUITCASE_VERSION,
#if JUCE_WINDOWS
                     juce::File::getSpecialLocation (juce::File::windowsLocalAppData).getChildFile ("Fruitcase"))
#else
                     juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Fruitcase"))
#endif
{
}

UpdateChecker::UpdateChecker (const juce::String& currentVersion, const juce::File& dataFolder)
    : Thread ("Fruitcase update"), realVersion (currentVersion), version (currentVersion), folder (dataFolder)
{
}

UpdateChecker::~UpdateChecker()
{
    signalThreadShouldExit();
    {
        const juce::ScopedLock sl (streamLock);
        cancelled = true;
        if (stream != nullptr) stream->cancel();
    }
    // The plugin DLL may be unloaded right after this, so the thread has to be gone.
    stopThread (kTimeoutMs * 2);
    cancelPendingUpdate();
}

// --- settings ------------------------------------------------------------------------------------

juce::PropertiesFile& UpdateChecker::settings()
{
    // The instrument, the effect and other DAWs use the same file: open it afresh every time (reload() would keep
    // values that were removed), and save every change at once.
    juce::PropertiesFile::Options o;
    o.millisecondsBeforeSaving = -1;
    props = std::make_unique<juce::PropertiesFile> (folder.getChildFile ("updates.xml"), o);
    return *props;
}

bool UpdateChecker::isAutomatic() { return settings().getBoolValue ("automatic", true); }

void UpdateChecker::setAutomatic (bool on)
{
    auto& s = settings();
    s.setValue ("automatic", on);
    s.save();
}

juce::File UpdateChecker::installerFile (const UpdateInfo& info) const
{
    return folder.getChildFile ("updates").getChildFile (info.installerName());
}

// Takes the offer from the settings, so a known update shows at once, in every instance and DAW.
void UpdateChecker::loadOffer()
{
    auto& s = settings();
    // Developer test: pretend to be an older version, to see the update button without a newer release.
    const auto pretend = s.getValue ("pretendVersion");
    version = parseVersion (pretend) ? pretend : realVersion;

    UpdateInfo info;
    info.version = s.getValue ("version");
    info.sha256 = s.getValue ("sha256");
    info.size = s.getValue ("size").getLargeIntValue();
    offered.reset();
    installerReady = false;
    if (info.isValid() && info.isNewerThan (version))
    {
        if (info.version == s.getValue ("skipped")) return;
        offered = info;
        installerReady = verifyInstaller (installerFile (info), info);
    }
    else // installed by now: the downloaded installers aren't needed any more
        for (const auto& f : folder.getChildFile ("updates").findChildFiles (juce::File::findFiles, false, "Fruitcase-Setup-*"))
            f.deleteFile();
}

// --- actions -------------------------------------------------------------------------------------

void UpdateChecker::editorOpened()
{
    if (state != State::idle) return;
    loadOffer();
    sendChangeMessage();

    auto& s = settings();
    const auto now = juce::Time::currentTimeMillis();
    const auto next = s.getValue ("nextCheck").getLargeIntValue();
    // A time further ahead than a day means the clock was changed.
    if (s.getBoolValue ("automatic", true) && (now >= next || next > now + kCheckEveryMs)) launch (State::checking);
}

void UpdateChecker::checkNow()
{
    if (state != State::idle) return;
    auto& s = settings();
    s.removeValue ("skipped");
    s.save();
    launch (State::checking);
}

void UpdateChecker::skipUpdate()
{
    if (state != State::idle || ! offered) return;
    auto& s = settings();
    s.setValue ("skipped", offered->version);
    s.save();
    loadOffer();
    sendChangeMessage();
}

void UpdateChecker::download()
{
    if (state != State::idle || ! offered) return;
    jobInfo = *offered;
    launch (State::downloading);
}

bool UpdateChecker::startInstaller()
{
    if (state != State::idle || ! offered) return false;
    const auto file = installerFile (*offered);
    installerReady = verifyInstaller (file, *offered); // again: it may have been sitting there for days
    const bool started = installerReady && file.startAsProcess();
    sendChangeMessage();
    return started;
}

void UpdateChecker::launch (State newJob)
{
    stopThread (kTimeoutMs * 2); // it has reported back already, so it is on its way out
    state = job = newJob;
    outcome = Outcome::none;
    jobOk = false;
    jobFound.reset();
    percent = 0;
    if (! startThread (juce::Thread::Priority::low)) triggerAsyncUpdate(); // reported as failed
    sendChangeMessage();
}

void UpdateChecker::handleAsyncUpdate()
{
    const auto finished = std::exchange (state, State::idle);
    if (finished == State::checking)
    {
        auto& s = settings();
        s.setValue ("nextCheck", juce::String (juce::Time::currentTimeMillis() + (jobOk ? kCheckEveryMs : kRetryAfterMs)));
        if (jobOk)
        {
            const auto info = jobFound.value_or (UpdateInfo {});
            s.setValue ("version", info.version);
            s.setValue ("sha256", info.sha256);
            s.setValue ("size", juce::String (info.size));
        }
        s.save();
        loadOffer();
        outcome = ! jobOk ? Outcome::checkFailed : jobFound ? Outcome::none : Outcome::upToDate;
    }
    else if (finished == State::downloading)
    {
        installerReady = jobOk;
        outcome = jobOk ? Outcome::none : Outcome::downloadFailed;
    }
    sendChangeMessage();
}

// --- network thread --------------------------------------------------------------------------------

void UpdateChecker::run()
{
    if (job == State::checking) runCheck(); else runDownload();
    if (! threadShouldExit()) triggerAsyncUpdate();
}

void UpdateChecker::runCheck()
{
    juce::MemoryOutputStream reply;
    jobOk = fetch (releaseListUrl(), reply, 4 * 1024 * 1024, false) && findUpdate (reply.toUTF8(), version, jobFound);
}

void UpdateChecker::runDownload()
{
    const auto target = installerFile (jobInfo);
    if (target.getParentDirectory().createDirectory().failed()) return;
    juce::TemporaryFile part (target); // deleted again unless it replaces the target
    {
        juce::FileOutputStream out (part.getFile());
        if (! out.openedOk() || ! fetch (jobInfo.installerUrl(), out, jobInfo.size, true)) return;
        out.flush();
        if (out.getStatus().failed()) return;
    }
    jobOk = verifyInstaller (part.getFile(), jobInfo) && part.overwriteTargetFileWithTemporary();
}

bool UpdateChecker::fetch (const juce::String& url, juce::OutputStream& out, juce::int64 maxBytes, bool showProgress)
{
    juce::WebInputStream in (juce::URL (url), false);
    in.withConnectionTimeout (kTimeoutMs);
    {
        const juce::ScopedLock sl (streamLock);
        if (cancelled) return false;
        stream = &in;
    }
    const juce::ScopeGuard forget { [this] { const juce::ScopedLock sl (streamLock); stream = nullptr; } };

    if (! in.connect (nullptr) || in.getStatusCode() != 200) return false;

    juce::HeapBlock<char> buffer (32768);
    juce::int64 total = 0;
    while (! threadShouldExit())
    {
        const int n = in.read (buffer, 32768);
        if (n <= 0) return n == 0 && total > 0; // completeness is checked by the caller (JSON, checksum)
        total += n;
        if (total > maxBytes || ! out.write (buffer, (size_t) n)) return false;
        if (showProgress) percent = (int) (total * 100 / maxBytes);
    }
    return false;
}

} // namespace fruitcase::update
