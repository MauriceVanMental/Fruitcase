// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include <juce_core/juce_core.h>

#include <array>
#include <optional>

namespace fruitcase::update
{

// "1.2.3" or "v1.2.3"; anything else (suffixes, missing parts) is rejected.
using Version = std::array<int, 3>;
std::optional<Version> parseVersion (const juce::String&);

// A released version with a Windows installer that can be verified.
struct UpdateInfo
{
    juce::String version; // "1.2.3"
    juce::String sha256;  // of the installer, 64 lower-case hex digits
    juce::int64 size = 0; // of the installer, in bytes

    // Built from the version, never taken from a server reply.
    juce::String installerName() const;
    juce::String installerUrl() const;
    juce::String pageUrl() const;

    bool isValid() const;
    bool isNewerThan (const juce::String& currentVersion) const;
};

// GitHub's release list. ("/releases/latest" would leave out the betas.)
juce::String releaseListUrl();
juce::String releasesPageUrl();

// Reads GitHub's release list. False if it isn't one (an error message, a cut-off reply). `result` is the newest
// release above currentVersion whose installer is uploaded and has a checksum, if any.
bool findUpdate (const juce::String& json, const juce::String& currentVersion, std::optional<UpdateInfo>& result);

// True if the file is exactly the installer described by `info`.
bool verifyInstaller (const juce::File&, const UpdateInfo& info);

} // namespace fruitcase::update
