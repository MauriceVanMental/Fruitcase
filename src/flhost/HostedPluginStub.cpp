// Non-Windows placeholder until the macOS host exists (see docs/ROADMAP.md).
// SPDX-License-Identifier: AGPL-3.0-or-later
#include "HostedPlugin.h"

namespace fruitcase::flhost
{
std::unique_ptr<HostedPlugin> HostedPlugin::load (const std::filesystem::path&, const std::filesystem::path&,
                                                  HostCallbacks, std::string* error)
{
    if (error) *error = "FL plugin hosting is not implemented on this platform yet";
    return nullptr;
}
} // namespace fruitcase::flhost
