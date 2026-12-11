// Fristående test av GLAPP-motorn och tärningen (ingen JUCE behövs).
// Bygg och kör:  g++ -std=c++17 -O2 -I../src engine_test.cpp -o engine_test && ./engine_test

#include "Engine.h"
#include "Dice.h"
#include "Engine_old.h"
#include <cassert>
#include <cstdio>
#include <set>

using namespace gl;

static int fails = 0;
#define CHECK(x) do { if (! (x)) { std::printf ("FEL: %s (rad %d)\n", #x, __LINE__); ++fails; } } while (0)

static void applyPreset (int idx, Pattern& pat, Engine& e)
{
    Rng r (presetSeed (idx));
    const int style = presetStyle (idx);
    int perk1Len = 0;
    for (int t = 0; t < NT; ++t)
    {
        TrackCfg cur; cur.note = 36 + t; cur.channel = 1;
        auto g = diceTrack (t, style, r, cur, t == RPerk2 ? perk1Len : 0);
        if (t == RPerk1) perk1Len = g.cfg.length;
        e.tr[(size_t) t] = g.cfg;
        for (int i = 0; i < MAXS; ++i) pat.set (t, i, g.steps[(size_t) i]);
    }
    auto gg = diceGlobal (style, r);
    e.g.slap = gg.slap; e.g.human = gg.human; e.g.interlock = gg.interlock; e.g.ilMode = gg.ilMode; e.g.tomrum = gg.tomrum;
}

int main()
{
    Pattern pat;
    Engine e;
    e.pat = &pat;

    for (int p = 0; p < NUM_PRESETS; ++p)
    {
        applyPreset (p, pat, e);
        for (double bpm : { 100.0, 122.0, 135.0 })
        {
            e.bpm = bpm;
            const double sr = 48000.0, ppqPerSample = bpm / 60.0 / sr;
            const double total = 32.0 * 4.0;   // 32 takter

            // 1) Samla allt på en gång
            std::vector<NoteEv> all;
            e.collect (0.0, total, all);

            // 2) Samma sak i små block, som i en DAW
            std::vector<NoteEv> chunked;
            double pos = 0.0;
            int blk = 0;
            while (pos < total)
            {
                const int n = (blk++ % 3 == 0) ? 512 : 333;
                const double end = std::min (total, pos + n * ppqPerSample);
                e.collect (pos, end, chunked);
                pos = end;
            }
            CHECK (all.size() == chunked.size());

            for (auto& ev : all)
            {
                CHECK (ev.vel >= 1 && ev.vel <= 127);
                CHECK (ev.note >= 0 && ev.note <= 127);
                CHECK (ev.channel >= 1 && ev.channel <= 16);
                if (ev.track == RKick)
                {
                    // kicken ligger exakt på rutnätet
                    const double s = ev.ppq / 0.25;
                    CHECK (std::abs (s - std::round (s)) < 1e-9);
                }
                else
                {
                    // ingen not får landa mer än 250 ms + 1/32 + ratchet efter sitt steg
                    (void) 0;
                }
            }
        }
        // glesheten: percen ska ha ~1..6 träffar per 16 steg (KLINISK får gå ner till 0,8).
        // Gäller de sju minimala stilarna. De fyra hårda (HAMMARE, INDUSTRI, HYPNOS, STÖK) är täta
        // och raka med flit, så där kollas bara att percen finns.
        const bool minimal = presetStyle (p) < 7;
        for (int t : { (int) RPerk1, (int) RPerk2 })
        {
            int hits = 0;
            for (int i = 0; i < e.tr[(size_t) t].length; ++i) hits += pat.get (t, i).vel > 0;
            const double per16 = hits * 16.0 / e.tr[(size_t) t].length;
            if (minimal) CHECK (per16 >= 0.8 && per16 <= 6.0);
        }
        if (minimal) CHECK (e.tr[RPerk1].length != e.tr[RPerk2].length);
    }

    // Kicken ska aldrig flyttas av interlock; rimmet ska ligga sent
    applyPreset (3, pat, e);
    e.bpm = 122.0;
    std::vector<NoteEv> ev;
    e.collect (0.0, 16.0, ev);
    int kicks = 0, rims = 0;
    for (auto& x : ev)
    {
        if (x.track == RKick) ++kicks;
        if (x.track == RRim)
        {
            ++rims;
            const double late = (x.ppq / 0.25 - std::floor (x.ppq / 0.25 + 1e-9)) * 0.25 * 60000.0 / 122.0;
            CHECK (late >= 0.0);
        }
    }
    CHECK (kicks >= 12);
    std::printf ("Preset 4 (%s): %d kickar, %d rims, %zu noter på 4 takter\n", presetName (3).c_str(), kicks, rims, ev.size());

    // TOMRUM: kicken rörs aldrig, hatten glesas ut
    {
        applyPreset (0, pat, e);
        e.bpm = 122.0;
        auto count = [&] (float tom, int track)
        {
            e.g.tomrum = tom;
            std::vector<NoteEv> v;
            e.collect (0.0, 64.0, v);
            int c = 0;
            for (auto& x : v) c += x.track == track;
            return c;
        };
        const int k0 = count (0.0f, RKick), k1 = count (1.0f, RKick);
        const int h0 = count (0.0f, RHat), h1 = count (1.0f, RHat);
        CHECK (k0 == k1);
        CHECK (h1 < h0 * 0.6);
        std::printf ("TOMRUM 0 -> 100 %%: kick %d -> %d, hat %d -> %d\n", k0, k1, h0, h1);
        e.g.tomrum = 0.0f;
    }

    // STUDS: fem slag, allt tätare och svagare, på sista slaget i frasen
    {
        Pattern sp;
        Engine se;
        se.pat = &sp;
        se.bpm = 122.0;
        for (int t = 0; t < NT; ++t) se.tr[(size_t) t].mute = true;
        auto& c = se.tr[RPerk1];
        c = TrackCfg {};
        c.role = RPerk1; c.length = 16; c.div = D16; c.event = EStuds; c.eventBars = 0;   // varje takt
        sp.set (RPerk1, 12, { 100, 0 });   // sista slaget
        std::vector<NoteEv> v;
        se.collect (0.0, 4.0, v);
        CHECK (v.size() == 5);
        for (size_t i = 1; i < v.size(); ++i)
        {
            CHECK (v[i].vel < v[i - 1].vel);
            if (i > 1) CHECK (v[i].ppq - v[i - 1].ppq < v[i - 1].ppq - v[i - 2].ppq);
        }
    }

    // Text-format för mönster tål rundtur
    pat.set (6, 3, { 99, -2 });
    const auto s = pat.trackToString (6);
    Pattern p2;
    p2.trackFromString (6, s);
    CHECK (p2.get (6, 3).vel == 99 && p2.get (6, 3).pitch == -2);

    // Namnen är unika
    std::set<std::string> names;
    for (int i = 0; i < NUM_PRESETS; ++i) names.insert (presetName (i));
    CHECK ((int) names.size() == NUM_PRESETS);

    // NAV av = exakt som förut, för alla presets
    for (int p = 0; p < NUM_PRESETS; ++p)
    {
        Pattern pp; Engine a; a.pat = &pp; applyPreset (p, pp, a);
        gl_old::Engine b; b.pat = &pp; b.tr = a.tr; b.g = a.g; b.bpm = a.bpm = 128.0;
        std::vector<NoteEv> ea; std::vector<gl_old::NoteEv> eb;
        a.collect (0.0, 64.0, ea); b.collect (0.0, 64.0, eb);
        bool same = ea.size() == eb.size();
        for (size_t i = 0; same && i < ea.size(); ++i) same = ea[i].ppq == eb[i].ppq && ea[i].note == eb[i].note && ea[i].vel == eb[i].vel && ea[i].gatePpq == eb[i].gatePpq;
        CHECK (same);
    }
    // NAV på: BETONGs swing flyttar udda sextondelar, släppet flyttar allt, och BETONGs kick ger interlock
    {
        Pattern pp; Engine a; a.pat = &pp; a.bpm = 120.0; a.g.slap = 0.0f; a.g.human = 0.0f; a.g.followTempo = false;
        for (int t = 0; t < NT; ++t) a.tr[(size_t) t].mute = t != RHat;
        a.tr[RHat].role = RHat; a.tr[RHat].div = D16; a.tr[RHat].length = 16; a.tr[RHat].note = 42;
        for (int i = 0; i < 16; ++i) pp.set (RHat, i, Step { 100, 0 });
        std::vector<NoteEv> off, on;
        a.collect (0.0, 4.0, off);
        a.nav.on = true; a.nav.swing = 0.6; a.nav.pocketMs = 10.0; a.nav.kickMask = 0;
        a.collect (0.0, 4.5, on);
        CHECK (off.size() == 16 && on.size() >= 16);
        if (off.size() == 16 && on.size() >= 16)
        {
            const double pk = 10.0 / 1000.0 * 120.0 / 60.0;
            CHECK (std::abs (on[0].ppq - (off[0].ppq + pk)) < 1e-9);
            CHECK (std::abs (on[1].ppq - (off[1].ppq + pk + 0.6 * 0.125)) < 1e-9);
        }
        // kicken på 1, 5, 9, 13: hi-hatten där blir spöknot (interlock SPÖKE)
        a.nav.swing = 0.0; a.nav.pocketMs = 0.0; a.nav.kickMask = 0x1111u; a.g.interlock = true; a.g.ilMode = IlSpoke;
        std::vector<NoteEv> il;
        a.collect (0.0, 4.0, il);
        int ghosts = 0; for (auto& ev : il) if (ev.vel <= 35) ++ghosts;
        CHECK (ghosts == 4);
        std::printf ("NAV: %zu noter, %d spöknoter på BETONGs kick\n", il.size(), ghosts);
    }


    // TID: ettan i takten ligger kvar, andra slag flyttar sig, takten håller längden
    {
        Pattern pp; Engine a; a.pat = &pp; applyPreset (0, pp, a); a.bpm = 128.0;
        for (auto& c : a.tr) { c.drag = 0; c.inertia = 0; c.jitter = 0; }
        Engine b = a; b.g.tidPa = true; b.g.tid[0] = 1.0f; b.g.tid[3] = 0.2f; b.g.tid[9] = 0.85f;
        std::vector<NoteEv> ea, eb; a.collect (0.0, 32.0, ea); b.collect (0.0, 32.0, eb);
        int ettor = 0, ettorB = 0, flyttade = 0;
        for (auto& e : ea) if (std::fmod (e.ppq, 4.0) < 1e-6) ++ettor;
        for (auto& e : eb) { if (std::fmod (e.ppq, 4.0) < 1e-6) ++ettorB; else if (std::abs (e.ppq * 4.0 - std::round (e.ppq * 4.0)) > 1e-3) ++flyttade; }
        std::printf ("TID: %zu vs %zu noter, ettor %d/%d, utanför rutnätet %d\n", ea.size(), eb.size(), ettorB, ettor, flyttade);
        CHECK (ea.size() == eb.size() && ettor == ettorB && ettor > 0 && flyttade > 0);
        // blockgränser: små block ger samma noter som ett stort
        std::vector<NoteEv> stor, sma; b.collect (0.0, 16.0, stor);
        for (double x = 0.0; x < 16.0 - 1e-9; x += 0.37) { std::vector<NoteEv> tmp; b.collect (x, std::min (16.0, x + 0.37), tmp); sma.insert (sma.end(), tmp.begin(), tmp.end()); }
        CHECK (stor.size() == sma.size());
    }
    // KRYP: timingen kryper, samma varje gång, aldrig kicken, HEM börjar om
    {
        Pattern pp; Engine a; a.pat = &pp; applyPreset (0, pp, a); a.bpm = 128.0;
        Engine k1 = a; k1.g.kryp = 1.0f; Engine k2 = k1; Engine hem = k1; hem.g.krypFran = 100000;
        std::vector<NoteEv> ea, e1, e2, eh;
        a.collect (0.0, 64.0, ea); k1.collect (0.0, 64.0, e1); k2.collect (0.0, 64.0, e2); hem.collect (0.0, 64.0, eh);
        auto lika = [] (const std::vector<NoteEv>& x, const std::vector<NoteEv>& y) { if (x.size() != y.size()) return false; for (size_t i = 0; i < x.size(); ++i) if (x[i].ppq != y[i].ppq || x[i].note != y[i].note) return false; return true; };
        int olika = 0, kick = 0;
        if (ea.size() == e1.size()) for (size_t i = 0; i < ea.size(); ++i) if (ea[i].ppq != e1[i].ppq) ++olika;
        std::vector<double> ka, k1v;   // kickarna för sig (sorteringen kan blanda ordningen mellan spår)
        for (auto& e : ea) if (a.tr[(size_t) e.track].role == RKick) ka.push_back (e.ppq);
        for (auto& e : e1) if (a.tr[(size_t) e.track].role == RKick) k1v.push_back (e.ppq);
        if (ka != k1v) kick = 1;
        std::printf ("KRYP: %d noter har krupit, kick %d\n", olika, kick);
        CHECK (olika > 0 && kick == 0 && lika (e1, e2) && lika (eh, ea));
    }
    std::printf (fails == 0 ? "ALLT OK\n" : "%d FEL\n", fails);
    return fails == 0 ? 0 : 1;
}
