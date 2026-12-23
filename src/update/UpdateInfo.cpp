// SPDX-License-Identifier: AGPL-3.0-or-later
#include "UpdateInfo.h"

#include <juce_cryptography/juce_cryptography.h>

namespace fruitcase::update
{

static const juce::String kRepo { "MauriceVanMental/Fruitcase" };
static constexpr juce::int64 kMaxInstallerBytes = 200 * 1024 * 1024;

std::optional<Version> parseVersion (const juce::String& text)
{
    const auto parts = juce::StringArray::fromTokens (text.startsWithChar ('v') ? text.substring (1) : text, ".", "");
    if (parts.size() != 3) return {};
    Version v {};
    for (int i = 0; i < 3; ++i)
    {
        const auto& p = parts[i];
        if (p.isEmpty() || p.length() > 6 || ! p.containsOnly ("0123456789")) return {};
        v[(size_t) i] = p.getIntValue();
    }
    return v;
}

juce::String UpdateInfo::installerName() const { return "Fruitcase-Setup-" + version + ".exe"; }
juce::String UpdateInfo::installerUrl() const
{
    return "https://github.com/" + kRepo + "/releases/download/v" + version + "/" + installerName();
}
juce::String UpdateInfo::pageUrl() const { return "https://github.com/" + kRepo + "/releases/tag/v" + version; }

juce::String releaseListUrl()  { return "https://api.github.com/repos/" + kRepo + "/releases?per_page=20"; }
juce::String releasesPageUrl() { return "https://github.com/" + kRepo + "/releases"; }

bool UpdateInfo::isValid() const
{
    return parseVersion (version).has_value() && ! version.startsWithChar ('v')
        && sha256.length() == 64 && sha256.containsOnly ("0123456789abcdef")
        && size > 0 && size <= kMaxInstallerBytes;
}

bool UpdateInfo::isNewerThan (const juce::String& currentVersion) const
{
    const auto mine = parseVersion (version), current = parseVersion (currentVersion);
    return mine && current && *mine > *current;
}

bool findUpdate (const juce::String& json, const juce::String& currentVersion, std::optional<UpdateInfo>& result)
{
    result.reset();
    juce::var parsed;
    if (juce::JSON::parse (json, parsed).failed() || ! parsed.isArray()) return false;

    for (const auto& release : *parsed.getArray())
    {
        if ((bool) release["draft"]) continue;
        UpdateInfo info;
        const auto tag = release["tag_name"].toString();
        if (! tag.startsWithChar ('v')) continue;
        info.version = tag.substring (1);
        if (! info.isNewerThan (result ? result->version : currentVersion)) continue;

        // The installer appears a moment after the release itself: without it, the release doesn't count yet.
        if (const auto* assets = release["assets"].getArray())
            for (const auto& asset : *assets)
            {
                if (asset["name"].toString() != info.installerName() || asset["state"].toString() != "uploaded") continue;
                const auto digest = asset["digest"].toString().toLowerCase();
                if (digest.startsWith ("sha256:")) info.sha256 = digest.substring (7);
                info.size = (juce::int64) asset["size"];
            }
        if (info.isValid()) result = info;
    }
    return true;
}

bool verifyInstaller (const juce::File& file, const UpdateInfo& info)
{
    return info.isValid() && file.existsAsFile() && file.getSize() == info.size
        && juce::SHA256 (file).toHexString() == info.sha256;
}

} // namespace fruitcase::update
