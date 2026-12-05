// Test av GLAPP XL: 16 spår, låtmotorn och kanal per spår (ingen JUCE behövs).
// Bygg och kör:  g++ -std=c++17 -O2 -DGLAPP_XL=1 -Isrc tests/xl_test.cpp -o xl_test && ./xl_test

#include "Engine.h"
#include "Dice.h"
#include <cstdio>
#include <set>

using namespace gl;

static_assert (NT == 16, "xl_test ska byggas med -DGLAPP_XL=1");

static int fails = 0;
#define CHECK(x) do { if (! (x)) { std::printf ("FEL: %s (rad %d)\n", #x, __LINE__); ++fails; } } while (0)

// Som loadPreset i pluginet: spår 1-8 med presetets slump, spår 9-16 med en egen.
static void applyPreset (int idx, Pattern& pat, Engine& e)
{
    Rng r (presetSeed (idx));
    Rng rx (presetSeed (idx) ^ 0x584C584Cull);
    const int style = presetStyle (idx);
    int perk1Len = 0;
    for (int t = 0; t < NT; ++t)
    {
        TrackCfg cur; cur.note = 36 + t; cur.channel = 1;
        auto g = diceTrack (roleOf (t), style, t < 8 ? r : rx, cur, t == RPerk2 ? perk1Len : 0);
        if (t == RPerk1) perk1Len = g.cfg.length;
        e.tr[(size_t) t] = g.cfg;
        e.tr[(size_t) t].role = roleOf (t);
        for (int i = 0; i < MAXS; ++i) pat.set (t, i, g.steps[(size_t) i]);
    }
    auto gg = diceGlobal (style, r);
    e.g.slap = gg.slap; e.g.human = gg.human; e.g.interlock = gg.interlock; e.g.ilMode = gg.ilMode; e.g.tomrum = gg.tomrum;
    e.g.seed = (uint32_t) (presetSeed (idx) & 0xffffffffu);
}

static std::vector<NoteEv> bars (const Engine& e, int64_t b0, int64_t b1)
{
    std::vector<NoteEv> v;
    e.collect ((double) b0 * 4.0, (double) b1 * 4.0, v);
    return v;
}
static int count (const std::vector<NoteEv>& v, int track) { int c = 0; for (auto& x : v) c += x.track == track; return c; }

int main()
{
    Pattern pat;
    Engine e;
    e.pat = &pat;

    // Formerna går jämnt upp och delarna hittas
    for (int f = 0; f < Engine::numForms(); ++f)
    {
        e.song.form = f;
        const int total = Engine::formBars (f);
        CHECK (total >= 64);
        CHECK (e.songPos (0).barInDel == 0);
        CHECK (e.songPos (total).cycle == 1);
        CHECK (e.songPos (total - 1).cycle == 0);
    }

    // Samma låt i ett svep och i små DAW-block, för flera presets och alla former
    int checked = 0;
    for (int p = 0; p < NUM_PRESETS; p += 23)
    {
        applyPreset (p, pat, e);
        e.song.on = true;
        for (int f = 0; f < Engine::numForms(); ++f)
        {
            e.song.form = f;
            e.bpm = 128.0;
            const double total = (double) Engine::formBars (f) * 4.0 + 16.0;
            std::vector<NoteEv> all;
            e.collect (0.0, total, all);
            std::vector<NoteEv> chunked;
            const double pps = e.bpm / 60.0 / 48000.0;
            double pos = 0.0;
            int blk = 0;
            while (pos < total)
            {
                const double end = std::min (total, pos + ((blk++ % 3 == 0) ? 512 : 333) * pps);
                e.collect (pos, end, chunked);
                pos = end;
            }
            CHECK (all.size() == chunked.size());
            for (auto& ev : all)
            {
                CHECK (ev.vel >= 1 && ev.vel <= 127);
                CHECK (ev.note >= 0 && ev.note <= 127);
                CHECK (ev.channel >= 1 && ev.channel <= 16);
                CHECK (ev.track >= 0 && ev.track < NT);
            }
            ++checked;
        }
    }
    std::printf ("Låtmotorn: %d preset/form-kombinationer lika i block och svep\n", checked);

    // KLUBB 128: intro 0-15, bygg 16-31, dropp 32-63, break 64-79, lyft 80-87, dropp 88-119, utro 120-127
    applyPreset (SHammare * PRESETS_PER_STYLE, pat, e);
    for (int t = 0; t < NT; ++t) e.tr[(size_t) t].mute = false;
    e.g.tomrum = 0.0f;
    e.song.on = true; e.song.form = 0; e.song.energy = 1.0f; e.song.variation = 0.0f;
    e.bpm = 130.0;
    {
        const auto intro = bars (e, 0, 8), dropp = bars (e, 40, 48), brk = bars (e, 64, 72);
        CHECK (count (intro, RKick) > 0);
        CHECK (count (intro, RPerk1) == 0 && count (intro, RAckord) == 0 && count (intro, 14) == 0);
        CHECK (count (dropp, RKick) > 0 && count (dropp, RHat) > 0);
        CHECK (count (brk, RKick) == 0 && count (brk, RBas) == 0);
        CHECK (dropp.size() > intro.size());
        int xl = 0; for (auto& x : dropp) xl += x.track >= 8;
        CHECK (xl > 0);   // XL-lagren hörs i droppet
        std::printf ("KLUBB: intro %zu, dropp %zu (varav %d från spår 9-16), break %zu noter per 8 takter\n", intro.size(), dropp.size(), xl, brk.size());

        // LYFT: rullen på CLAP (spår 10) blir tätare, sista takten utan kick
        const int rt = e.rollTrack();
        CHECK (rt == 9);
        const auto l1 = bars (e, 84, 85), l4 = bars (e, 87, 88);
        CHECK (count (l4, rt) > count (l1, rt));
        CHECK (count (l4, RKick) == 0);
        int lastVel = 0, firstVel = 127;
        for (auto& x : l1) if (x.track == rt) firstVel = std::min (firstVel, x.vel);
        for (auto& x : l4) if (x.track == rt) lastVel = std::max (lastVel, x.vel);
        CHECK (lastVel > firstVel);
        std::printf ("LYFT: rullen %d -> %d slag per takt, velocity %d -> %d\n", count (l1, rt), count (l4, rt), firstVel, lastVel);

        // efter lyftet: droppet slår in med kick på takt 89
        CHECK (count (bars (e, 88, 89), RKick) > 0);
    }

    // Spår kommer bara in och går ut på 4-taktsgränser (inget som låter som misstag)
    {
        for (int t = 0; t < NT; ++t)
        {
            bool prev = e.songActive (t, 0);
            for (int64_t b = 1; b < 128; ++b)
            {
                const bool cur = e.songActive (t, b);
                const auto p = e.songPos (b);
                // undantag: LYFT tar ut kick och bas i sista takten (luft före droppet)
                if (cur != prev && p.fas != Engine::FLyft) CHECK (b % 4 == 0);
                prev = cur;
            }
        }
    }

    // Kanal per spår
    {
        e.g.chanPerTrack = true;
        const auto v = bars (e, 40, 44);
        for (auto& x : v) CHECK (x.channel == x.track + 1);
        e.g.chanPerTrack = false;
        std::set<int> ch;
        for (auto& x : bars (e, 40, 44)) ch.insert (x.channel);
        CHECK (ch.size() == 1 && *ch.begin() == 1);
    }

    // Låtmotorn av: alla spår spelar som i vanliga GLAPP
    {
        e.song.on = false;
        CHECK (count (bars (e, 64, 72), RKick) > 0);
        CHECK (count (bars (e, 0, 8), 14) == count (bars (e, 40, 48), 14));
    }

    // Spårnamnen är unika
    std::set<std::string> names;
    for (int t = 0; t < NT; ++t) names.insert (trackName (t));
    CHECK ((int) names.size() == NT);

    std::printf (fails == 0 ? "XL: ALLT OK\n" : "XL: %d FEL\n", fails);
    return fails == 0 ? 0 : 1;
}
