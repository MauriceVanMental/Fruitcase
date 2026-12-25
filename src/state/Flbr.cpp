// SPDX-License-Identifier: AGPL-3.0-or-later
#include "Flbr.h"

#include <algorithm>
#include <cstring>

namespace fruitcase::state
{
namespace
{
constexpr char kMagic[4] = { 'F', 'L', 'B', 'R' };
constexpr std::uint32_t kMaxChunks = 4096;

constexpr Tag tag (const char (&s)[5]) { return { s[0], s[1], s[2], s[3] }; }

constexpr Tag kPLID = tag ("PLID");
constexpr Tag kRELP = tag ("RELP");
constexpr Tag kABSP = tag ("ABSP");
constexpr Tag kPLAT = tag ("PLAT");
constexpr Tag kPMAP = tag ("PMAP");
constexpr Tag kDATA = tag ("DATA");
constexpr Tag kPNAM = tag ("PNAM"); // optional, written only when non-empty (added 2026-12)
constexpr Tag kPBND = tag ("PBND"); // optional, written only when not the default (added 2026-12)

void putU32 (Bytes& out, std::uint32_t v)
{
    for (int i = 0; i < 4; ++i)
        out.push_back (static_cast<std::uint8_t> (v >> (8 * i)));
}

void putChunk (Bytes& out, const Tag& t, const std::uint8_t* p, std::size_t n)
{
    out.insert (out.end(), t.begin(), t.end());
    putU32 (out, static_cast<std::uint32_t> (n));
    out.insert (out.end(), p, p + n);
}

void putChunk (Bytes& out, const Tag& t, const std::string& s)
{
    putChunk (out, t, reinterpret_cast<const std::uint8_t*> (s.data()), s.size());
}

class Reader
{
public:
    Reader (const std::uint8_t* d, std::size_t n) : data (d), size (n) {}

    bool u32 (std::uint32_t& v)
    {
        if (size - pos < 4) return false;
        v = 0;
        for (int i = 0; i < 4; ++i)
            v |= static_cast<std::uint32_t> (data[pos + i]) << (8 * i);
        pos += 4;
        return true;
    }

    bool bytes (std::size_t n, const std::uint8_t*& out)
    {
        if (size - pos < n) return false;
        out = data + pos;
        pos += n;
        return true;
    }

    bool lenPrefixed (Bytes& out)
    {
        std::uint32_t n = 0;
        const std::uint8_t* p = nullptr;
        if (! u32 (n) || ! bytes (n, p)) return false;
        out.assign (p, p + n);
        return true;
    }

    bool atEnd() const { return pos == size; }

private:
    const std::uint8_t* data;
    std::size_t size;
    std::size_t pos = 0;
};

std::string toString (const Bytes& b) { return { b.begin(), b.end() }; }

std::optional<PluginState> fail (std::string* error, const char* why)
{
    if (error != nullptr) *error = why;
    return std::nullopt;
}

std::optional<PluginState> readV2 (Reader& r, std::string* error)
{
    // Legacy layout: absPath, relPath, payload — each u32 length + bytes. See docs/ARCHITECTURE.md.
    Bytes absPath, relPath;
    PluginState s;
    if (! r.lenPrefixed (absPath) || ! r.lenPrefixed (relPath) || ! r.lenPrefixed (s.data))
        return fail (error, "truncated v2 blob");
    if (! r.atEnd())
        return fail (error, "trailing bytes after v2 payload");

    s.absPath = toString (absPath);
    s.relPath = toString (relPath);
    std::replace (s.relPath.begin(), s.relPath.end(), '\\', '/');
    s.pluginId = pluginIdFromPath (s.relPath);
    s.platform = "win-x64"; // the legacy build only ever existed on Windows x64
    s.sourceVersion = 2;
    return s;
}

std::optional<PluginState> readV3 (Reader& r, std::string* error)
{
    std::uint32_t count = 0;
    if (! r.u32 (count)) return fail (error, "truncated v3 header");
    if (count > kMaxChunks) return fail (error, "implausible chunk count");

    PluginState s;
    s.sourceVersion = 3;
    bool haveData = false;

    for (std::uint32_t i = 0; i < count; ++i)
    {
        const std::uint8_t* t = nullptr;
        Chunk c;
        if (! r.bytes (4, t) || ! r.lenPrefixed (c.data))
            return fail (error, "truncated chunk");
        std::memcpy (c.tag.data(), t, 4);

        if      (c.tag == kPLID) s.pluginId = toString (c.data);
        else if (c.tag == kRELP) s.relPath  = toString (c.data);
        else if (c.tag == kABSP) s.absPath  = toString (c.data);
        else if (c.tag == kPLAT) s.platform = toString (c.data);
        else if (c.tag == kPNAM) s.presetName = toString (c.data);
        else if (std::uint32_t range = 0; c.tag == kPBND && c.data.size() == 4 && Reader (c.data.data(), 4).u32 (range)
                                          && range >= 1 && range <= (std::uint32_t) kMaxBendRange)
            s.bendRange = (int) range; // anything else is kept as an unknown chunk
        else if (c.tag == kDATA) { s.data = std::move (c.data); haveData = true; }
        else if (c.tag == kPMAP)
        {
            if (c.data.size() % 4 != 0) return fail (error, "malformed PMAP");
            Reader pr (c.data.data(), c.data.size());
            for (std::size_t k = 0; k < c.data.size() / 4; ++k)
            {
                std::uint32_t v = 0;
                pr.u32 (v);
                s.paramMap.push_back (static_cast<std::int32_t> (v));
            }
        }
        else
            s.unknownChunks.push_back (std::move (c));
    }

    if (! r.atEnd()) return fail (error, "trailing bytes after chunks");
    if (s.pluginId.empty()) return fail (error, "missing PLID");
    if (! haveData) return fail (error, "missing DATA");
    return s;
}
} // namespace

Bytes write (const PluginState& s)
{
    Bytes out;
    out.insert (out.end(), std::begin (kMagic), std::end (kMagic));
    putU32 (out, kCurrentVersion);

    // PNAM and PBND are left out when they say nothing, so a state without them is written exactly as before.
    const bool hasName = ! s.presetName.empty();
    const bool hasRange = s.bendRange != kDefaultBendRange;
    const auto count = 6 + (hasName ? 1 : 0) + (hasRange ? 1 : 0) + s.unknownChunks.size();
    putU32 (out, static_cast<std::uint32_t> (count));

    putChunk (out, kPLID, s.pluginId);
    putChunk (out, kRELP, s.relPath);
    putChunk (out, kABSP, s.absPath);
    putChunk (out, kPLAT, s.platform);

    Bytes pmap;
    for (auto v : s.paramMap) putU32 (pmap, static_cast<std::uint32_t> (v));
    putChunk (out, kPMAP, pmap.data(), pmap.size());
    if (hasName) putChunk (out, kPNAM, s.presetName);
    if (hasRange)
    {
        Bytes range;
        putU32 (range, static_cast<std::uint32_t> (s.bendRange));
        putChunk (out, kPBND, range.data(), range.size());
    }

    for (const auto& c : s.unknownChunks)
        putChunk (out, c.tag, c.data.data(), c.data.size());

    putChunk (out, kDATA, s.data.data(), s.data.size());
    return out;
}

std::optional<PluginState> read (const std::uint8_t* data, std::size_t size, std::string* error)
{
    if (data == nullptr || size < 8 || std::memcmp (data, kMagic, 4) != 0)
        return fail (error, "not an FLBR blob");

    Reader r (data + 4, size - 4);
    std::uint32_t version = 0;
    r.u32 (version);

    switch (version)
    {
        case 2: return readV2 (r, error);
        case 3: return readV3 (r, error);
        default: return fail (error, "unsupported FLBR version");
    }
}

std::string pluginIdFromPath (const std::string& path)
{
    const auto slash = path.find_last_of ("/\\");
    std::string name = slash == std::string::npos ? path : path.substr (slash + 1);

    if (const auto dot = name.find_last_of ('.'); dot != std::string::npos)
        name.erase (dot);

    for (const char* suffix : { "_x64", "_x86", "_arm64" })
    {
        const auto n = std::strlen (suffix);
        if (name.size() > n && name.compare (name.size() - n, n, suffix) == 0)
        {
            name.erase (name.size() - n);
            break;
        }
    }
    return name;
}

std::string currentPlatform()
{
#if defined(_WIN32)
  #if defined(_M_ARM64) || defined(__aarch64__)
    return "win-arm64";
  #else
    return "win-x64";
  #endif
#elif defined(__APPLE__)
  #if defined(__aarch64__) || defined(__arm64__)
    return "mac-arm64";
  #else
    return "mac-x64";
  #endif
#else
    return "unknown";
#endif
}

} // namespace fruitcase::state
