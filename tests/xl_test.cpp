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

    // ---------------- RIFF XL och GLITCH
    {
        Pattern sp; Engine se; se.pat = &sp; se.bpm = 128.0; se.g.slap = 0.0f; se.g.human = 0.0f; se.g.interlock = false;
        for (int t = 0; t < NT; ++t) { se.tr[(size_t) t].mute = true; se.tr[(size_t) t].role = roleOf (t); }
        auto& c = se.tr[RAckord];
        c.mute = false; c.length = 16; c.div = D16; c.chord = CMoll7; c.inKey = true; c.note = 48; c.gate = 0.5f;
        for (int i = 0; i < 16; ++i) sp.set (RAckord, i, { 100, 0 });
        se.g.key = 1; se.g.scale = 1;   // C moll
        // utan ARP: fyra toner per steg; med ARP UPP: en, som går uppåt
        CHECK (bars (se, 0, 1).size() == 64);
        c.arp = AUpp;
        const auto a = bars (se, 0, 1);
        CHECK (a.size() == 16);
        if (a.size() == 16) CHECK (a[1].note > a[0].note && a[2].note > a[1].note && a[4].note == a[0].note);
        // FÖLJD: andra ackordet i "i VI VII i" ligger lägre (VI under roten)
        se.g.prog = 1; se.g.progBars = 0;   // ett ackord per takt
        const auto b0 = bars (se, 0, 1), b1 = bars (se, 1, 2);
        CHECK (! b0.empty() && ! b1.empty() && b1[0].note < b0[0].note);
        se.g.prog = 0; c.arp = AAv;
        // SLIDE: noten hänger över nästa steg
        c.chord = CEn; c.slide = 1.0f;
        const auto sl = bars (se, 0, 1);
        CHECK (! sl.empty() && sl[0].gatePpq > 0.25);
        c.slide = 0.0f;

        // GLITCH: takt 16 (index 15) får nästan alltid stök; HÅL tystar sista halva slaget utom kicken
        se.tr[RKick].mute = false; se.tr[RKick].length = 4; se.tr[RKick].div = D4;
        sp.set (RKick, 0, { 110, 0 });
        se.g.glitch = 1.0f; se.g.glitchMode = GHal;
        CHECK (se.glitchAt (15) == GHal);
        int lateNonKick = 0, lateKick = 0;
        for (auto& x : bars (se, 15, 16))
            if (x.ppq >= 15 * 4.0 + 3.5) (x.track == RKick ? lateKick : lateNonKick)++;
        CHECK (lateNonKick == 0);
        // STUTTER: fler noter på sista slaget än utan
        se.g.glitch = 0.0f;
        const auto plain = bars (se, 15, 16);
        se.g.glitch = 1.0f; se.g.glitchMode = GStutter;
        const auto stut = bars (se, 15, 16);
        CHECK (stut.size() > plain.size());
        // ROLL på hatten även när mönstret är tomt
        se.tr[RHat].mute = false; se.tr[RHat].length = 16; se.tr[RHat].div = D16; se.tr[RHat].note = 42;
        se.g.glitchMode = GRoll;
        int hats = 0; for (auto& x : bars (se, 15, 16)) hats += x.track == RHat;
        CHECK (hats == 8);
        std::printf ("GLITCH: stutter %zu -> %zu noter i takt 16, roll %d hattar på sista slaget\n", plain.size(), stut.size(), hats);
    }
    // riffTrackXL: ofta 64 steg, och svaret i slutet skiljer sig från början
    {
        int longs = 0;
        for (int i = 0; i < 60; ++i)
        {
            Rng r ((uint64_t) i * 77 + 5);
            TrackCfg cur; cur.note = 42;
            auto g = riffTrackXL (RBas, SHammare, r, cur, 1);
            CHECK (g.cfg.length <= MAXS);
            CHECK (g.cfg.slide > 0.0f);
            if (g.cfg.length == 64) ++longs;
        }
        CHECK (longs > 10);
        std::printf ("RIFF XL: %d av 60 basriff blev 64 steg\n", longs);
    }
    // block och svep lika med allt på (glitch, följd, arp, slide)
    {
        applyPreset (SStok * PRESETS_PER_STYLE + 3, pat, e);
        e.song.on = true; e.song.form = 0; e.g.glitch = 0.8f; e.g.glitchMode = GBlandat; e.g.prog = 3; e.g.progBars = 1;
        e.tr[RAckord].arp = AUppNer; e.tr[RBas].slide = 0.4f; e.tr[14].inKey = true;
        std::vector<NoteEv> all, chunked;
        e.collect (0.0, 128.0 * 4.0, all);
        const double pps = 128.0 / 60.0 / 48000.0;
        for (double pos = 0.0; pos < 512.0;) { const double end = std::min (512.0, pos + 441 * pps); e.collect (pos, end, chunked); pos = end; }
        CHECK (all.size() == chunked.size());
        for (auto& ev : all) CHECK (ev.vel >= 1 && ev.vel <= 127 && ev.note >= 0 && ev.note <= 127);
    }

    // UPPREPA + AVSTÅND (XL 2)
    {
        Pattern rp;
        Engine re; re.pat = &rp;
        for (int t = 0; t < NT; ++t) { re.tr[(size_t) t].mute = true; re.tr[(size_t) t].role = roleOf (t); }
        re.g.interlock = false; re.g.glitch = 0.0f; re.g.human = 0.0f;
        auto& c = re.tr[RPerk1]; c.mute = false; c.length = 16; c.div = D16; c.note = 39; c.drag = 0.0f;
        // packning och text tål alla värden
        for (int rep = 1; rep <= MAXREP; ++rep)
            for (int gp = 0; gp < NGAP; ++gp)
            {
                rp.set (RPerk1, 3, { 90, -5, rep, gp });
                const auto s = rp.get (RPerk1, 3);
                CHECK (s.vel == 90 && s.pitch == -5 && s.rep == rep && s.gap == gp);
                Pattern cp; cp.trackFromString (RPerk1, rp.trackToString (RPerk1));
                const auto s2 = cp.get (RPerk1, 3);
                CHECK (s2.vel == 90 && s2.pitch == -5 && s2.rep == rep && s2.gap == gp);
            }
        // gammalt format läses som förut
        { Pattern op; op.trackFromString (0, "100,0,64:3"); CHECK (op.get (0, 2).pitch == 3 && op.get (0, 2).rep == 1 && op.get (0, 2).gap == GapSteg); }
        rp.clear();
        rp.set (RPerk1, 0, { 100, 0, 1, GapSteg });
        CHECK (bars (re, 0, 1).size() == 1);
        for (int gp = 0; gp < NGAP; ++gp)
        {
            rp.set (RPerk1, 0, { 100, 0, 5, gp });
            const auto v = bars (re, 0, 1);
            CHECK (v.size() == 5);
            for (size_t i = 1; i < v.size(); ++i) { CHECK (v[i].ppq > v[i - 1].ppq); CHECK (v[i].vel <= v[i - 1].vel); }
            for (size_t i = 0; i < v.size(); ++i) CHECK (std::abs (v[i].ppq - repOffset (gp, (int) i, 5, 0.25)) < 1e-9);
        }
        // GLAPP: glappen växer. RUSA: glappen krymper.
        {
            rp.set (RPerk1, 0, { 100, 0, 6, GapGlapp });
            auto v = bars (re, 0, 1);
            CHECK ((v[2].ppq - v[1].ppq) > (v[1].ppq - v[0].ppq) && (v[5].ppq - v[4].ppq) > (v[4].ppq - v[3].ppq));
            rp.set (RPerk1, 0, { 100, 0, 6, GapRusa });
            v = bars (re, 0, 1);
            CHECK ((v[2].ppq - v[1].ppq) < (v[1].ppq - v[0].ppq));
        }
        // längsta svansen ryms i bakåtblicken: 8 x 1/16 från sista steget i takten, sett i blockets mitt
        {
            rp.clear();
            rp.set (RPerk1, 15, { 100, 0, 8, Gap16 });
            std::vector<NoteEv> all, chunked;
            re.collect (0.0, 16.0, all);
            for (double pos = 0.0; pos < 16.0; pos += 0.01) re.collect (pos, std::min (16.0, pos + 0.01), chunked);
            CHECK (all.size() == chunked.size());
            CHECK (all.size() == 4 * 8);
            std::printf ("UPPREPA: 8 x 1/16 från steg 16 ger %zu noter på 4 takter (block = svep)\n", all.size());
        }
    }

    // EUKLID per spår (XL 2)
    {
        Pattern ep;
        Engine ee; ee.pat = &ep;
        for (int t = 0; t < NT; ++t) { ee.tr[(size_t) t].mute = true; ee.tr[(size_t) t].role = roleOf (t); }
        ee.g.interlock = false; ee.g.glitch = 0.0f; ee.g.human = 0.0f;
        auto& c = ee.tr[RPerk2]; c.mute = false; c.length = 16; c.div = D16; c.note = 40;
        auto count = [&] { return (int) bars (ee, 0, 1).size(); };
        ep.set (RPerk2, 0, { 100 }); ep.set (RPerk2, 1, { 100 }); ep.set (RPerk2, 2, { 100, 3, 3, Gap32 });
        c.eukl = EuAv; CHECK (count() == 3 + 2);   // steg 3 slår 3 gånger
        c.eukl = EuErsatt; c.euSlag = 5; c.euRot = 0;
        CHECK (count() == 5);
        for (int i = 0; i < 16; ++i) CHECK ((ee.effStep (RPerk2, i).vel > 0) == euclidHit (i, 5, 16, 0));
        c.eukl = EuPlus;
        { int n = 0; for (int i = 0; i < 16; ++i) n += (ep.get (RPerk2, i).vel > 0 || euclidHit (i, 5, 16, 0)); CHECK ((int) ee.effStep (RPerk2, 0).vel > 0); CHECK (n >= 5); }
        c.eukl = EuMask;
        for (int i = 0; i < 16; ++i) CHECK ((ee.effStep (RPerk2, i).vel > 0) == (ep.get (RPerk2, i).vel > 0 && euclidHit (i, 5, 16, 0)));
        // rotation flyttar slagen, och slag fler än längden blir alla steg
        c.eukl = EuErsatt; c.euRot = 3;
        for (int i = 0; i < 16; ++i) CHECK ((ee.effStep (RPerk2, i).vel > 0) == euclidHit (i, 5, 16, 3));
        c.euSlag = 40; CHECK (count() >= 16);
        c.euSlag = 0; CHECK (count() == 0);
        // udda längd: 7 slag på 13 steg, block = svep
        c.length = 13; c.euSlag = 7; c.euRot = 2;
        std::vector<NoteEv> all, chunked;
        ee.collect (0.0, 32.0, all);
        for (double pos = 0.0; pos < 32.0; pos += 0.37) ee.collect (pos, std::min (32.0, pos + 0.37), chunked);
        CHECK (all.size() == chunked.size());
        std::printf ("EUKLID: 7/13 ger %zu noter på 8 takter, block = svep\n", all.size());
    }

    // SHUFFLE (XL 2)
    {
        Pattern sp;
        Engine se2; se2.pat = &sp;
        for (int t = 0; t < NT; ++t) { se2.tr[(size_t) t].mute = true; se2.tr[(size_t) t].role = roleOf (t); }
        se2.g.interlock = false; se2.g.glitch = 0.0f; se2.g.human = 0.0f;
        auto& h = se2.tr[RHat]; h.mute = false; h.length = 16; h.div = D16; h.note = 42;
        auto& k = se2.tr[RKick]; k.mute = false; k.length = 16; k.div = D16; k.note = 36;
        for (int i = 0; i < 16; ++i) sp.set (RHat, i, { 100 });
        for (int i = 0; i < 16; i += 4) sp.set (RKick, i, { 110 });
        const auto rak = bars (se2, 0, 4);
        for (int m = 1; m < NSHUF; ++m)
        {
            se2.g.shuf = m; se2.g.shufMangd = 1.0f;
            const auto v = bars (se2, 0, 4);
            CHECK (v.size() == rak.size());
            double maxd = 0.0; int moved = 0;
            // samma noter i samma ordning per spår, bara senare (aldrig tidigt), kicken orörd
            for (int tt : { (int) RKick, (int) RHat })
            {
                std::vector<double> a0, a1;
                for (auto& r : rak) if (r.track == tt) a0.push_back (r.ppq);
                for (auto& x : v) if (x.track == tt) a1.push_back (x.ppq);
                CHECK (a0.size() == a1.size());
                for (size_t i = 0; i < a0.size() && i < a1.size(); ++i)
                {
                    const double d = a1[i] - a0[i];
                    CHECK (d >= -1e-9 && d <= kMaxShufPpq + 1e-9);
                    if (tt == RKick) CHECK (std::abs (d) < 1e-9);
                    maxd = std::max (maxd, d); moved += d > 1e-6;
                }
            }
            CHECK (moved > 0);
            se2.g.shufMangd = 0.0f;
            if (m != ShTriol) { const auto z = bars (se2, 0, 4); bool same = z.size() == rak.size(); for (size_t i = 0; same && i < z.size(); ++i) same = std::abs (z[i].ppq - rak[i].ppq) < 1e-9; CHECK (same); }
            std::printf ("SHUFFLE %s: %d noter flyttade, max %.3f kvartsnot\n", shufNames()[(size_t) m].c_str(), moved, maxd);
        }
        // block = svep med ANDAS
        se2.g.shuf = ShAndas; se2.g.shufMangd = 0.8f;
        std::vector<NoteEv> all, chunked;
        se2.collect (0.0, 64.0, all);
        for (double pos = 0.0; pos < 64.0; pos += 0.29) se2.collect (pos, std::min (64.0, pos + 0.29), chunked);
        CHECK (all.size() == chunked.size());
    }

    // XL-presets: alla stilar ger giltiga värden, och samma preset blir alltid samma
    {
        int forms[4] = { 0, 0, 0, 0 }, progs = 0;
        for (int i = 0; i < NUM_PRESETS; ++i)
        {
            Rng a (presetSeed (i) ^ 0x58534F4E47ull), b (presetSeed (i) ^ 0x58534F4E47ull);
            const auto x = xlPreset (presetStyle (i), a), y = xlPreset (presetStyle (i), b);
            CHECK (x.form == y.form && x.glitch == y.glitch && x.prog == y.prog);
            CHECK (x.form >= 0 && x.form < Engine::numForms());
            CHECK (x.energy >= 0.0f && x.energy <= 1.0f && x.glitch >= 0.0f && x.glitch <= 1.0f);
            CHECK (x.glitchMode >= 0 && x.glitchMode < NGLITCH && x.prog >= 0 && x.prog <= 6);
            ++forms[x.form]; progs += x.prog > 0;
        }
        for (int f = 0; f < 4; ++f) CHECK (forms[f] > 0);
        std::printf ("XL-presets: former %d/%d/%d/%d, %d av %d med ackordföljd\n", forms[0], forms[1], forms[2], forms[3], progs, NUM_PRESETS);
    }

    // Spårnamnen är unika
    std::set<std::string> names;
    for (int t = 0; t < NT; ++t) names.insert (trackName (t));
    CHECK ((int) names.size() == NT);

    std::printf (fails == 0 ? "XL: ALLT OK\n" : "XL: %d FEL\n", fails);
    return fails == 0 ? 0 : 1;
}
