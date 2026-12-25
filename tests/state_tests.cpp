// SPDX-License-Identifier: AGPL-3.0-or-later
// Minimal self-contained tests for the FLBR state container (no test framework needed).
#include "state/Flbr.h"
#include "state/Fst.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

using namespace fruitcase::state;

static int failures = 0;

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (! (cond)) { std::printf ("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); ++failures; } \
    } while (0)

static Bytes loadFile (const std::string& path)
{
    std::ifstream f (path, std::ios::binary);
    return { std::istreambuf_iterator<char> (f), {} };
}

static void testLegacyFixture (const std::string& dir, const char* file, const char* id, std::size_t payload)
{
    const auto blob = loadFile (dir + "/" + file);
    CHECK (! blob.empty());

    std::string err;
    auto s = read (blob, &err);
    CHECK (s.has_value());
    if (! s) { std::printf ("  %s: %s\n", file, err.c_str()); return; }

    CHECK (s->sourceVersion == 2);
    CHECK (s->pluginId == id);
    CHECK (s->data.size() == payload);
    CHECK (s->relPath.find ('\\') == std::string::npos);

    // Upgrade to v3 and read back: nothing may be lost.
    auto again = read (write (*s), &err);
    CHECK (again.has_value());
    if (! again) return;
    CHECK (again->sourceVersion == 3);
    CHECK (again->pluginId == s->pluginId);
    CHECK (again->relPath == s->relPath);
    CHECK (again->absPath == s->absPath);
    CHECK (again->data == s->data);
}

static void testRoundTrip()
{
    PluginState s;
    s.pluginId = "Harmor";
    s.relPath = "Generators/Harmor/Harmor.dll";
    s.platform = currentPlatform();
    s.paramMap = { 0, 5, -1, 42 };
    s.data = { 1, 2, 3, 0, 255 };
    s.unknownChunks.push_back ({ { 'X', 'T', 'R', 'A' }, { 9, 9 } });

    auto r = read (write (s));
    CHECK (r.has_value());
    if (! r) return;
    CHECK (r->paramMap == s.paramMap);
    CHECK (r->data == s.data);
    CHECK (r->platform == s.platform);
    CHECK (r->unknownChunks.size() == 1 && r->unknownChunks[0].data == Bytes ({ 9, 9 }));
}

static void testRejectsGarbage()
{
    CHECK (! read (Bytes {}).has_value());
    CHECK (! read (Bytes { 'F', 'L', 'B', 'R', 9, 0, 0, 0 }).has_value());

    PluginState s;
    s.pluginId = "X";
    auto blob = write (s);
    for (std::size_t n = 0; n < blob.size(); ++n) // every truncation must fail cleanly
        CHECK (! read (blob.data(), n).has_value());
}

// A v3 blob as written before the preset name existed (six chunks, no PNAM), built by hand.
static Bytes handMadeV3()
{
    Bytes b { 'F', 'L', 'B', 'R', 3, 0, 0, 0, 6, 0, 0, 0 };
    auto chunk = [&] (const char* tag, Bytes d) {
        b.insert (b.end(), tag, tag + 4);
        const auto n = (std::uint32_t) d.size();
        for (int i = 0; i < 4; ++i) b.push_back ((std::uint8_t) (n >> (8 * i)));
        b.insert (b.end(), d.begin(), d.end());
    };
    chunk ("PLID", { 'S', 'y', 't', 'r', 'u', 's' });
    chunk ("RELP", {});
    chunk ("ABSP", {});
    chunk ("PLAT", { 'w', 'i', 'n', '-', 'x', '6', '4' });
    chunk ("PMAP", { 0, 0, 0, 0, 0xff, 0xff, 0xff, 0xff });
    chunk ("DATA", { 7, 8, 9 });
    return b;
}

static void testStateWithoutPresetName()
{
    const auto blob = handMadeV3();
    auto s = read (blob);
    CHECK (s.has_value());
    if (! s) return;
    CHECK (s->presetName.empty());
    CHECK (s->unknownChunks.empty());
    CHECK (write (*s) == blob); // old states are written back byte for byte

}

static void testStateWithPresetName()
{
    PluginState s;
    s.pluginId = "Sytrus";
    s.platform = "win-x64";
    s.paramMap = { 0, -1 };
    s.data = { 1, 2, 3 };
    s.presetName = "3o3ish 2";
    s.unknownChunks.push_back ({ { 'X', 'T', 'R', 'A' }, { 9 } });

    const auto blob = write (s);
    auto unnamed = s;
    unnamed.presetName.clear();
    CHECK (blob.size() == write (unnamed).size() + 8 + s.presetName.size()); // one extra chunk, nothing else
    auto r = read (blob);
    CHECK (r.has_value());
    if (! r) return;
    CHECK (r->presetName == "3o3ish 2");
    CHECK (r->data == s.data);
    CHECK (r->unknownChunks.size() == 1); // PNAM is not an unknown chunk
    CHECK (write (*r) == blob);           // byte for byte

    // What an older Fruitcase sees: PNAM as an unknown chunk, preserved on rewrite.
    auto old = handMadeV3();
    const Bytes pnam { 'P', 'N', 'A', 'M', 2, 0, 0, 0, 'h', 'i' };
    old[8] = 7;
    old.insert (old.end() - (8 + 3), pnam.begin(), pnam.end()); // before DATA
    auto o = read (old);
    CHECK (o.has_value() && o->presetName == "hi");
    if (o) CHECK (write (*o) == old);
}

static void testBendRange()
{
    PluginState s;
    s.pluginId = "Sytrus";
    s.data = { 1, 2, 3 };
    const auto plain = write (s);
    s.bendRange = 12;
    const auto blob = write (s);
    CHECK (blob.size() == plain.size() + 12); // one extra chunk, nothing else
    auto r = read (blob);
    CHECK (r.has_value() && r->bendRange == 12 && r->unknownChunks.empty() && r->data == s.data);
    if (r) CHECK (write (*r) == blob);
    r = read (plain);
    CHECK (r.has_value() && r->bendRange == kDefaultBendRange);

    // A value this version can't use never costs the project: the default applies and the chunk is kept.
    for (const Bytes& bad : { Bytes { 0, 0, 0, 0 }, Bytes { 49, 0, 0, 0 }, Bytes { 255, 255, 255, 255 }, Bytes { 12 }, Bytes {} })
    {
        PluginState b;
        b.pluginId = "Sytrus";
        b.unknownChunks.push_back ({ { 'P', 'B', 'N', 'D' }, bad });
        auto k = read (write (b));
        CHECK (k.has_value() && k->bendRange == kDefaultBendRange && k->unknownChunks.size() == 1 && k->unknownChunks[0].data == bad);
    }
}

// What the processor does on save: a fresh PluginState with new plugin data, carrying the chunks it
// didn't understand from the state it was restored from (e.g. from a newer Fruitcase).
static void testUnknownChunksCarriedOnResave()
{
    auto blob = handMadeV3();
    const Bytes future { 'N', 'E', 'X', 'T', 3, 0, 0, 0, 1, 2, 3 };
    blob[8] = 7;
    blob.insert (blob.end() - (8 + 3), future.begin(), future.end()); // before DATA
    auto restored = read (blob);
    CHECK (restored.has_value());
    if (! restored) return;

    PluginState fresh;
    fresh.pluginId = restored->pluginId;
    fresh.platform = "win-x64";
    fresh.data = { 4, 5, 6, 7 };
    fresh.presetName = "Lead";
    fresh.unknownChunks = restored->unknownChunks;
    auto again = read (write (fresh));
    CHECK (again.has_value());
    if (! again) return;
    CHECK (again->unknownChunks.size() == 1 && again->unknownChunks[0].data == Bytes ({ 1, 2, 3 }));
    CHECK (again->presetName == "Lead" && again->data == fresh.data);
}

// Independent FL-style walk of an .fst: header, then the events (id, payload) in order.
using Events = std::vector<std::pair<int, Bytes>>;
static bool flStyleEvents (const Bytes& b, Events& ev)
{
    if (b.size() < 22 || std::memcmp (b.data(), "FLhd", 4) != 0) return false;
    const std::uint32_t hl = b[4] | b[5] << 8 | b[6] << 16 | (std::uint32_t) b[7] << 24;
    std::size_t o = 8 + hl;
    if (o + 8 > b.size() || std::memcmp (b.data() + o, "FLdt", 4) != 0) return false;
    const std::uint32_t dl = b[o + 4] | b[o + 5] << 8 | b[o + 6] << 16 | (std::uint32_t) b[o + 7] << 24;
    o += 8;
    if (o + dl != b.size()) return false; // FL's own files end exactly at the data chunk's end
    while (o < b.size())
    {
        const int id = b[o++];
        std::size_t n = id < 64 ? 1 : id < 128 ? 2 : id < 192 ? 4 : 0;
        if (id >= 192)
            for (int sh = 0;; sh += 7)
            {
                if (o >= b.size()) return false;
                const auto c = b[o++];
                n |= (std::size_t) (c & 0x7f) << sh;
                if (! (c & 0x80)) break;
            }
        if (n > b.size() - o) return false;
        ev.emplace_back (id, Bytes (b.begin() + (std::ptrdiff_t) o, b.begin() + (std::ptrdiff_t) (o + n)));
        o += n;
    }
    return true;
}

static std::vector<int> ids (const Events& ev)
{
    std::vector<int> r;
    for (auto& e : ev) r.push_back (e.first);
    return r;
}

static Bytes payload (const Events& ev, int id)
{
    for (auto& e : ev) if (e.first == id) return e.second;
    return {};
}

// FL 12+ writes the plugin name as UTF-16LE with a 2-byte NUL.
static bool isUtf16Name (const Bytes& b)
{
    if (b.size() < 2 || b.size() % 2 != 0 || b[b.size() - 2] != 0 || b.back() != 0) return false;
    for (std::size_t i = 0; i + 2 < b.size(); i += 2)
        if (b[i] == 0 && b[i + 1] == 0) return false; // no NUL before the end
    return true;
}

// Event 201 of FL's v24 factory preset "Sytrus/X Saif Sameer/Basses/Crimsonite XL.fst".
static const Bytes kSytrusName201 { 'S', 0, 'y', 0, 't', 0, 'r', 0, 'u', 0, 's', 0, 0, 0 };

static void testFstRoundTrip()
{
    FstPreset p;
    p.pluginName = "Sytrus";
    p.flVersion = "26.1.7.5654";
    p.pluginData.resize (300); // > 127 bytes: a two-byte length
    for (std::size_t i = 0; i < p.pluginData.size(); ++i) p.pluginData[i] = (std::uint8_t) (i * 7);

    const auto file = writeFst (p);
    const Bytes head { 'F', 'L', 'h', 'd', 6, 0, 0, 0, 0x30, 0, 1, 0, 0x60, 0, 'F', 'L', 'd', 't' };
    CHECK (std::equal (head.begin(), head.end(), file.begin()));
    Events ev;
    CHECK (flStyleEvents (file, ev));
    CHECK ((ids (ev) == std::vector<int> { 199, 201, 212, 213 }));
    CHECK (payload (ev, 201) == kSytrusName201);
    const std::string v = "26.1.7.5654";
    Bytes ver (v.begin(), v.end());
    ver.push_back (0);
    CHECK (payload (ev, 199) == ver); // the version stays ANSI

    auto r = readFst (file);
    CHECK (r.has_value());
    if (! r) return;
    CHECK (r->pluginName == "Sytrus");
    CHECK (r->flVersion == "26.1.7.5654");
    CHECK (r->pluginData == p.pluginData);
    CHECK (r->pluginInfo == fstPluginInfo (true));
    CHECK (writeFst (*r) == file);
    CHECK (fstPluginInfo (false)[16] == 0x41 && fstPluginInfo (true)[16] == 0x51 && fstPluginInfo (true).size() == 52);

    // No version given: a known FL version, never an empty string.
    p.flVersion.clear();
    auto q = readFst (writeFst (p));
    CHECK (q.has_value() && q->flVersion == "24.1.2.4394");

    // Non-ASCII names, including a character outside the BMP (surrogate pair), round-trip as UTF-8.
    p.pluginName = "Caf\xC3\xA9 \xF0\x9F\x8E\xB9"; // "Café 🎹"
    Events ev2;
    const auto f2 = writeFst (p);
    CHECK (flStyleEvents (f2, ev2));
    const Bytes name2 { 'C', 0, 'a', 0, 'f', 0, 0xE9, 0, ' ', 0, 0x3C, 0xD8, 0xB9, 0xDF, 0, 0 };
    CHECK (payload (ev2, 201) == name2);
    auto r2 = readFst (f2);
    CHECK (r2.has_value() && r2->pluginName == p.pluginName);
}

// Factory presets from an installed FL (skipped when FL isn't installed): read, write, read again.
static void testFactoryPresets()
{
    const char* env = std::getenv ("FRUITCASE_FL_DIR");
    const std::string fl = env ? env : "C:/Program Files/Image-Line/FL Studio 2026";
    int tested = 0;
    for (const char* rel : { "/Data/Patches/Plugin presets/Generators/Sytrus/X Saif Sameer/Basses/Crimsonite XL.fst", // v24
                             "/Data/Patches/Plugin presets/Generators/Sytrus/Arp/3o3ish 2.fst",                       // v5, ANSI name
                             "/Data/System/FLEX.fst" })
    {
        const auto file = loadFile (fl + rel);
        if (file.empty()) continue;
        ++tested;
        Events orig;
        CHECK (flStyleEvents (file, orig));
        auto p = readFst (file);
        CHECK (p.has_value());
        if (! p) continue;
        const auto out = writeFst (*p);
        Events ev;
        CHECK (flStyleEvents (out, ev));
        CHECK ((ids (ev) == std::vector<int> { 199, 201, 212, 213 }));
        CHECK (isUtf16Name (payload (ev, 201)));                     // always written the FL 12+ way
        if (isUtf16Name (payload (orig, 201)))
            CHECK (payload (ev, 201) == payload (orig, 201));         // byte for byte like FL's own file
        if (std::string (rel).find ("Crimsonite") != std::string::npos)
            CHECK (payload (orig, 201) == kSytrusName201);
        CHECK (payload (ev, 199) == payload (orig, 199));             // version: same ANSI bytes
        CHECK (payload (ev, 213) == payload (orig, 213));
        auto q = readFst (out);
        CHECK (q.has_value());
        if (! q) continue;
        CHECK (q->pluginData == p->pluginData);
        CHECK (q->pluginName == p->pluginName);
        CHECK (q->pluginInfo == p->pluginInfo && q->pluginInfo.size() == 52);
        CHECK (q->flVersion == p->flVersion);
    }
    if (tested == 0) std::printf ("note: FL Studio not found, factory preset test skipped\n");
}

static void testPluginIdFromPath()
{
    CHECK (pluginIdFromPath ("Plugins\\Fruity\\Generators\\Sytrus\\Sytrus_x64.dll") == "Sytrus");
    CHECK (pluginIdFromPath ("Harmor.dylib") == "Harmor");
    CHECK (pluginIdFromPath ("Fruity Reeverb 2_arm64.dll") == "Fruity Reeverb 2");
}

int main (int argc, char** argv)
{
    const std::string fixtures = argc > 1 ? argv[1] : "tests/fixtures/legacy";
    testLegacyFixture (fixtures, "0_Sytrus_x64.flbr", "Sytrus", 1953);
    testLegacyFixture (fixtures, "1_Harmor_x64.flbr", "Harmor", 97205);
    testRoundTrip();
    testRejectsGarbage();
    testStateWithoutPresetName();
    testBendRange();
    testStateWithPresetName();
    testUnknownChunksCarriedOnResave();
    testFstRoundTrip();
    testFactoryPresets();
    testPluginIdFromPath();

    std::printf (failures == 0 ? "all state tests passed\n" : "%d failure(s)\n", failures);
    return failures == 0 ? 0 : 1;
}
