// SPDX-License-Identifier: AGPL-3.0-or-later
#include "Fst.h"

#include <algorithm>
#include <cstring>
#include <iterator>

namespace fruitcase::state
{
namespace
{
constexpr std::uint8_t kEvVersion    = 199; // 0xC7, FL version, text
constexpr std::uint8_t kEvPluginName = 201; // 0xC9, text
constexpr std::uint8_t kEvPluginInfo = 212; // 0xD4, 52-byte block
constexpr std::uint8_t kEvPluginData = 213; // 0xD5, plugin state
constexpr std::size_t  kPluginInfoSize = 52;
constexpr const char*  kFallbackFlVersion = "24.1.2.4394"; // a version FL's own factory presets carry

std::uint32_t u32At (const Bytes& b, std::size_t o)
{
    return (std::uint32_t) b[o] | (std::uint32_t) b[o + 1] << 8 | (std::uint32_t) b[o + 2] << 16 | (std::uint32_t) b[o + 3] << 24;
}

std::optional<FstPreset> fail (std::string* e, const char* why) { if (e) *e = why; return std::nullopt; }

void putU32 (Bytes& out, std::uint32_t v)
{
    for (int i = 0; i < 4; ++i) out.push_back ((std::uint8_t) (v >> (8 * i)));
}

void putEvent (Bytes& out, std::uint8_t id, const std::uint8_t* p, std::size_t n)
{
    out.push_back (id);
    for (std::size_t v = n;;) // 7-bit varint length, as in FLP
    {
        const auto c = (std::uint8_t) (v & 0x7f);
        v >>= 7;
        out.push_back (v != 0 ? (std::uint8_t) (c | 0x80) : c);
        if (v == 0) break;
    }
    out.insert (out.end(), p, p + n);
}

void putText (Bytes& out, std::uint8_t id, const std::string& s)
{
    Bytes b (s.begin(), s.end());
    b.push_back (0);
    putEvent (out, id, b.data(), b.size());
}

// UTF-8 -> UTF-16LE with a 2-byte NUL, as FL 12+ writes text events such as the plugin name.
// Invalid UTF-8 bytes are taken as Latin-1.
void putUtf16Text (Bytes& out, std::uint8_t id, const std::string& s)
{
    Bytes b;
    auto unit = [&b] (unsigned u) { b.push_back ((std::uint8_t) (u & 0xff)); b.push_back ((std::uint8_t) (u >> 8)); };
    for (std::size_t i = 0; i < s.size();)
    {
        const auto c = (unsigned char) s[i];
        const std::size_t len = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 0;
        bool ok = len != 0 && i + len <= s.size();
        for (std::size_t k = 1; ok && k < len; ++k) ok = ((unsigned char) s[i + k] >> 6) == 2;
        if (! ok) { unit (c); ++i; continue; }
        unsigned cp = len == 1 ? c : len == 2 ? (c & 0x1f) : len == 3 ? (c & 0x0f) : (c & 0x07);
        for (std::size_t k = 1; k < len; ++k) cp = cp << 6 | ((unsigned char) s[i + k] & 0x3f);
        i += len;
        if (cp >= 0x10000) { cp -= 0x10000; unit (0xD800 | cp >> 10); unit (0xDC00 | (cp & 0x3ff)); }
        else unit (cp);
    }
    unit (0);
    putEvent (out, id, b.data(), b.size());
}

void putUtf8 (std::string& s, unsigned c)
{
    if (c < 0x80) s += (char) c;
    else if (c < 0x800) { s += (char) (0xC0 | c >> 6); s += (char) (0x80 | (c & 0x3F)); }
    else if (c < 0x10000) { s += (char) (0xE0 | c >> 12); s += (char) (0x80 | (c >> 6 & 0x3F)); s += (char) (0x80 | (c & 0x3F)); }
    else { s += (char) (0xF0 | c >> 18); s += (char) (0x80 | (c >> 12 & 0x3F)); s += (char) (0x80 | (c >> 6 & 0x3F)); s += (char) (0x80 | (c & 0x3F)); }
}

// Text events are ANSI in older files and UTF-16LE in newer ones (from FL 12, and FLEX.fst); ANSI ends
// with one NUL, UTF-16 with two.
std::string decodeText (const std::uint8_t* p, std::size_t n)
{
    if (n >= 2 && n % 2 == 0 && (p[1] == 0 || (p[n - 2] == 0 && p[n - 1] == 0)))
    {
        std::string s;
        for (std::size_t i = 0; i + 1 < n; i += 2)
        {
            unsigned c = p[i] | (unsigned) p[i + 1] << 8;
            if (c == 0) break;
            if (c >= 0xD800 && c < 0xDC00 && i + 3 < n) // surrogate pair
            {
                const unsigned lo = p[i + 2] | (unsigned) p[i + 3] << 8;
                if (lo >= 0xDC00 && lo < 0xE000) { c = 0x10000 + ((c - 0xD800) << 10) + (lo - 0xDC00); i += 2; }
            }
            putUtf8 (s, c);
        }
        return s;
    }
    std::string s (reinterpret_cast<const char*> (p), n);
    if (auto z = s.find ('\0'); z != std::string::npos) s.resize (z);
    return s;
}
} // namespace

std::optional<FstPreset> readFst (const Bytes& b, std::string* error)
{
    if (b.size() < 22 || std::memcmp (b.data(), "FLhd", 4) != 0) return fail (error, "not an FL preset file");
    const std::size_t hdrLen = u32At (b, 4);
    std::size_t o = 8 + hdrLen;
    if (o + 8 > b.size() || std::memcmp (b.data() + o, "FLdt", 4) != 0) return fail (error, "missing FLdt chunk");
    const std::size_t dataLen = u32At (b, o + 4);
    o += 8;
    const std::size_t end = std::min (b.size(), o + dataLen);

    FstPreset p;
    bool haveData = false;
    while (o < end)
    {
        const std::uint8_t id = b[o++];
        std::size_t len;
        if      (id < 64)  len = 1;
        else if (id < 128) len = 2;
        else if (id < 192) len = 4;
        else
        {
            len = 0;
            int shift = 0;
            for (;;)
            {
                if (o >= end || shift > 28) return fail (error, "truncated event length");
                const std::uint8_t c = b[o++];
                len |= (std::size_t) (c & 0x7f) << shift;
                shift += 7;
                if ((c & 0x80) == 0) break;
            }
        }
        if (len > end - o) return fail (error, "truncated event");

        if (id == kEvPluginName)
            p.pluginName = decodeText (b.data() + o, len);
        else if (id == kEvVersion)
            p.flVersion = decodeText (b.data() + o, len);
        else if (id == kEvPluginInfo && p.pluginInfo.empty())
            p.pluginInfo.assign (b.begin() + (std::ptrdiff_t) o, b.begin() + (std::ptrdiff_t) (o + len));
        else if (id == kEvPluginData && ! haveData)
        {
            p.pluginData.assign (b.begin() + (std::ptrdiff_t) o, b.begin() + (std::ptrdiff_t) (o + len));
            haveData = true;
        }
        o += len;
    }

    if (! haveData) return fail (error, "preset has no plugin data");
    return p;
}

Bytes fstPluginInfo (bool generator)
{
    Bytes b (kPluginInfoSize, 0);
    b[8] = 2;
    b[16] = generator ? 0x51 : 0x41;
    b[17] = 0x01;
    return b;
}

Bytes writeFst (const FstPreset& p)
{
    Bytes events;
    putText (events, kEvVersion, p.flVersion.empty() ? std::string (kFallbackFlVersion) : p.flVersion);
    putUtf16Text (events, kEvPluginName, p.pluginName);
    const Bytes info = p.pluginInfo.size() == kPluginInfoSize ? p.pluginInfo : fstPluginInfo (true);
    putEvent (events, kEvPluginInfo, info.data(), info.size());
    putEvent (events, kEvPluginData, p.pluginData.data(), p.pluginData.size());

    Bytes out { 'F', 'L', 'h', 'd' };
    putU32 (out, 6);
    static constexpr std::uint8_t kHeader[] = { 0x30, 0x00, 0x01, 0x00, 0x60, 0x00 };
    out.insert (out.end(), std::begin (kHeader), std::end (kHeader));
    out.insert (out.end(), { 'F', 'L', 'd', 't' });
    putU32 (out, (std::uint32_t) events.size());
    out.insert (out.end(), events.begin(), events.end());
    return out;
}

} // namespace fruitcase::state
