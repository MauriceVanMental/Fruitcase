// Reader and writer for FL Studio plugin preset files (.fst): an FLP-style event stream ("FLhd" + "FLdt").
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "Flbr.h"

namespace fruitcase::state
{

struct FstPreset
{
    std::string pluginName; // event 201 (0xC9), UTF-8 here, UTF-16LE in the file (ANSI before FL 12)
    Bytes pluginData;       // event 213 (0xD5): the plugin's own state, for SaveRestoreState
    std::string flVersion;  // event 199 (0xC7), ANSI, e.g. "26.1.7.5654"; written as "24.1.2.4394" if empty
    Bytes pluginInfo;       // event 212 (0xD4), 52 bytes; empty = fstPluginInfo() when written
};

// Parses an .fst file's bytes. nullopt (and `error`) if it isn't one or has no plugin data.
// Events other than 199, 201, 212 and 213 are skipped.
std::optional<FstPreset> readFst (const Bytes& file, std::string* error = nullptr);

// Writes the minimal layout FL itself uses for hundreds of factory presets: header
// "FLhd" len 6 (30 00 01 00 60 00), "FLdt", then events 199 (ANSI), 201 (UTF-16LE + 2-byte NUL), 212, 213.
Bytes writeFst (const FstPreset& preset);

// The 52-byte event 212 block FL writes most often: zeros except u32 2 at offset 8 and flags
// at offset 16 (0x151 in generator presets, 0x141 in effect presets). The window rect is left 0.
Bytes fstPluginInfo (bool generator);

} // namespace fruitcase::state
