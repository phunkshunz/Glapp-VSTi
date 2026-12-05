#pragma once

// GLAPP-motorn: räknar ut exakt när varje not ska landa.
//
// Allt är tillståndslöst: en not bestäms bara av spåret, stegets nummer (räknat
// från låtens början) och inställningarna. Därför tål motorn att Bitwig hoppar,
// loopar eller spolar, och samma ställe i låten låter alltid likadant.

#include "Model.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace gl
{
struct NoteEv
{
    double ppq;       // när noten ska spelas, i kvartsnoter från låtens början
    int track;
    int note;
    int channel;      // 1..16
    int vel;          // 1..127
    double gatePpq;   // notlängd
};

class Engine
{
public:
    const Pattern* pat = nullptr;
    std::array<TrackCfg, NT> tr {};
    GlobalCfg g;
    double bpm = 122.0;
    double barPpq = 4.0;

    // NAV: BETONG berättar hur det svänger. on = false: allt som förut.
    struct NavCfg { bool on = false; double swing = 0.0; double pocketMs = 0.0; uint32_t kickMask = 0; };
    NavCfg nav;
    // ligger BETONGs kick på just det här stället (en sextondel i takten)?
    bool navKickAt (double ppq) const
    {
        if (! nav.on || nav.kickMask == 0) return false;
        const double s16 = ppq * 4.0;
        const double r = std::round (s16);
        if (std::abs (s16 - r) > 1e-6) return false;
        return ((nav.kickMask >> mod ((int64_t) r, 16)) & 1u) != 0;
    }

    // ------------------------------------------------------------ LÅTMOTOR (GLAPP XL)
    // GLAPP bygger hela låten själv: intro, uppbyggnad, dropp, break, lyft och utro.
    // Tillståndslöst som resten av motorn: fasen räknas fram ur taktnumret, så hopp,
    // loopar och export ger alltid samma låt. Spår kommer in och går ut bara på
    // 4-taktsgränser, så att ingenting låter som ett misstag.
    struct SongCfg { bool on = false; int form = 0; float energy = 0.75f; float variation = 0.5f; };
    SongCfg song;

    enum Fas { FIntro, FBygg, FDropp, FBreak, FLyft, FUtro, NFAS };
    static const char* fasName (int f)
    {
        static const char* n[] = { "INTRO", "BYGG", "DROPP", "BREAK", "LYFT", "UTRO" };
        return n[clampv (f, 0, NFAS - 1)];
    }
    struct Del { int fas; int bars; };
    struct Form { const Del* d; int n; };
    static int numForms() { return 4; }
    static const std::vector<std::string>& formNames()
    {
        static const std::vector<std::string> v { "KLUBB 128", "KORT 64", "HYPNOS 96", "MARATON" };
        return v;
    }
    static Form form (int f)
    {
        static const Del klubb[]   = { { FIntro, 16 }, { FBygg, 16 }, { FDropp, 32 }, { FBreak, 16 }, { FLyft, 8 }, { FDropp, 32 }, { FUtro, 8 } };
        static const Del kort[]    = { { FIntro, 8 }, { FBygg, 8 }, { FDropp, 16 }, { FBreak, 8 }, { FLyft, 8 }, { FDropp, 16 } };
        static const Del hypnos[]  = { { FIntro, 16 }, { FBygg, 24 }, { FDropp, 40 }, { FBreak, 8 }, { FLyft, 8 } };
        static const Del maraton[] = { { FDropp, 32 }, { FBreak, 8 }, { FLyft, 8 }, { FDropp, 48 }, { FBygg, 16 } };
        switch (f)
        {
            case 1:  return { kort, 6 };
            case 2:  return { hypnos, 5 };
            case 3:  return { maraton, 5 };
            default: return { klubb, 7 };
        }
    }
    static int formBars (int f) { auto F = form (f); int b = 0; for (int i = 0; i < F.n; ++i) b += F.d[i].bars; return b; }

    struct SongPos { int fas = FDropp; int del = 0; int barInDel = 0; int delBars = 1; int64_t cycle = 0; double pos = 0.0; };
    SongPos songPos (int64_t bar) const
    {
        SongPos p;
        const int f = clampv (song.form, 0, numForms() - 1);
        const auto F = form (f);
        const int total = formBars (f);
        // MARATON börjar med en kort uppbyggnad första varvet (takt 0-15), sedan rullar den för evigt
        int64_t b = bar < 0 ? 0 : bar;
        p.cycle = b / total;
        int r = (int) (b % total);
        for (int i = 0; i < F.n; ++i)
        {
            if (r < F.d[i].bars)
            {
                p.fas = F.d[i].fas; p.del = i; p.barInDel = r; p.delBars = F.d[i].bars;
                p.pos = (double) r / (double) F.d[i].bars;
                return p;
            }
            r -= F.d[i].bars;
        }
        return p;
    }

    // Lager: 0 = grunden (kick, hat), 1 = groovet (rim, klick, bas), 2 = färgen (perk, ackord), 3 = XL-lagren (spår 9-16).
    static int layerOf (int t, int role)
    {
        if (t >= 8) return 3;
        switch (role)
        {
            case RKick: case RHat: return 0;
            case RRim: case RKlick: case RBas: return 1;
            default: return 2;
        }
    }

    // Spelar spåret i den här takten?
    bool songActive (int t, int64_t bar) const
    {
        const auto& c = tr[(size_t) t];
        const auto p = songPos (bar);
        const int L = layerOf (t, c.role);
        const int block = p.barInDel / 4, blocks = std::max (1, p.delBars / 4);
        const double prog = (double) block / (double) blocks;       // 0..1 i hela 4-taktssteg
        const bool lastBar = p.barInDel == p.delBars - 1;
        const double e = (double) song.energy;
        // vilka färg- och XL-spår som får vara med: byts ut var 8:e takt (VARIATION), aldrig samma två varv
        const int64_t rot = (bar / 8) + p.cycle * 131;
        const double pick = hash01 (g.seed, t, rot, 11);
        const double keep = 0.35 + 0.65 * e;                          // hur stor del av lagren som är med
        const bool rotOut = song.variation > 0.01f && L >= 2 && pick < (double) song.variation * 0.45 * (1.0 - e * 0.5);
        const bool xlIn = hash01 (g.seed, t, p.cycle, 12) < keep;    // XL-lagren: valda per varv

        switch (p.fas)
        {
            case FIntro:
                // kick och hat först, sedan groovet i andra halvan. Inga färger.
                if (L == 0) return true;
                if (L == 1) return prog >= 0.5 && c.role != RBas;
                return false;
            case FBygg:
                // lager för lager: groovet direkt, basen i andra fjärdedelen, färgen i andra halvan, XL sist
                if (L == 0) return true;
                if (L == 1) return c.role != RBas || prog >= 0.25;
                if (L == 2) return prog >= 0.5 && ! rotOut;
                return prog >= 0.75 && xlIn && e > 0.5;
            case FDropp:
                if (L <= 1) return true;
                if (L == 2) return ! rotOut;
                return xlIn && ! rotOut;
            case FBreak:
                // kicken och basen ut. Hat glest (TOMRUM sköter det), färg, ackord, stab och lead kvar.
                if (c.role == RKick || (c.role == RBas && t < 8)) return false;
                if (L == 0 || L == 2) return true;
                if (L == 3) return c.role == RAckord || c.role == RBas || c.role == RPerk1 || c.role == RHat;
                return c.role == RKlick;
            case FLyft:
                // kicken tillbaka i andra halvan, sista takten helt utan kick och bas: luft före droppet
                if (lastBar && (c.role == RKick || c.role == RBas)) return false;
                if (c.role == RKick) return p.pos >= 0.5;
                if (c.role == RBas) return p.pos >= 0.75;
                if (L <= 1) return true;
                if (L == 2) return ! rotOut;
                return xlIn && p.pos >= 0.5;
            case FUtro:
                if (L == 0) return true;
                if (L == 1) return prog < 0.5;
                return false;
            default: return true;
        }
    }

    // Extra TOMRUM per fas: glest i intro och break, inget alls i droppet.
    double songTomrum (int64_t bar) const
    {
        if (! song.on) return 0.0;
        const auto p = songPos (bar);
        const double e = (double) song.energy;
        switch (p.fas)
        {
            case FIntro: return 0.45 * (1.0 - p.pos);
            case FBygg:  return 0.30 * (1.0 - p.pos);
            case FBreak: return 0.40;
            case FLyft:  return 0.20 * (1.0 - p.pos);
            case FUtro:  return 0.20 + 0.40 * p.pos;
            default:     return std::max (0.0, 0.15 - 0.2 * e);
        }
    }

    // LYFT: virvelrullen. Clapen (XL) eller rimmet rullar allt tätare mot droppet:
    // fjärdedelar, åttondelar, sextondelar och sista takten 32-delar. Velocity stiger.
    int rollTrack() const
    {
        constexpr int cl = NT > 9 ? 9 : 0;
        if (cl == 9 && ! tr[(size_t) cl].mute && tr[(size_t) cl].role == RRim) return 9;
        return tr[RRim].mute ? -1 : (int) RRim;
    }
    // Rullens slag för steg n (räknat i spårets steg). 0 = ingen rulle här, -1 = tyst (rullen spelar,
    // men inte på det här steget), annars velocity. reps = 2 för 32-delar.
    int rollVel (int t, int64_t n, int& reps) const
    {
        reps = 1;
        if (! song.on || t != rollTrack()) return 0;
        const auto& c = tr[(size_t) t];
        const double step = divPpq (c.div);
        const double nom = (double) n * step;
        const auto p = songPos (barOf (nom));
        if (p.fas != FLyft) return 0;
        // rullen bara i andra halvan av lyftet
        const double half = 0.5;
        if (p.pos < half) return 0;
        const double q = (p.pos - half) / (1.0 - half);   // 0..1 i hela takter
        const double grid = q < 0.25 ? 1.0 : (q < 0.5 ? 0.5 : 0.25);
        const double m = nom / grid;
        if (std::abs (m - std::round (m)) > 1e-6) return -1;   // mellan rullens slag: tyst (mönstret tar paus)
        if (p.barInDel == p.delBars - 1) reps = 2;
        const double inLyft = ((double) p.barInDel + (nom - (double) barOf (nom) * barPpq) / barPpq) / (double) p.delBars;
        return clampv ((int) std::lround (40.0 + 85.0 * inLyft), 1, 127);
    }

    static int64_t floorDiv (int64_t a, int64_t b) { int64_t q = a / b; if ((a % b != 0) && ((a < 0) != (b < 0))) --q; return q; }
    static int mod (int64_t a, int b) { if (b <= 0) return 0; int r = (int) (a % b); return r < 0 ? r + b : r; }
    template <typename T> static T clampv (T v, T lo, T hi) { return v < lo ? lo : (v > hi ? hi : v); }

    int64_t barOf (double ppq) const { return (int64_t) std::floor (ppq / barPpq + 1e-9); }
    double msToPpq (double ms) const { return ms / 1000.0 * bpm / 60.0; }
    // FÖLJ TEMPO: släppet är inställt för 122 BPM och krymper/växer med tempot,
    // så att groovet känns lika oavsett tempo.
    double tempoScale() const { return g.followTempo ? 122.0 / std::max (20.0, bpm) : 1.0; }
    int length (int t) const { return clampv (tr[(size_t) t].length, 1, MAXS); }

    // ORBIT STEG: hur många steg mönstret har vandrat vid en viss takt.
    int orbitShift (int t, int64_t bar) const
    {
        const auto& c = tr[(size_t) t];
        if (c.orbit != OStegFram && c.orbit != OStegBak) return 0;
        const int64_t r = floorDiv (bar, barsValue (c.orbitBars));
        const int s = mod (r, length (t));
        return c.orbit == OStegFram ? s : -s;
    }

    int stepIndex (int t, int64_t n) const
    {
        const double ppq = (double) n * divPpq (tr[(size_t) t].div);
        return mod (n - orbitShift (t, barOf (ppq)), length (t));
    }

    bool inLastBeat (double ppq) const
    {
        const double inBar = ppq - (double) barOf (ppq) * barPpq;
        return inBar >= barPpq - 1.0 - 1e-9;
    }

    // Händelsetakten är sista takten i varje fras (t.ex. takt 8, 16, 24 ...).
    bool isEventBar (int t, int64_t bar) const
    {
        const auto& c = tr[(size_t) t];
        if (c.event == EAv) return false;
        const int eb = barsValue (c.eventBars);
        return mod (bar, eb) == eb - 1;
    }

    // Grundträff: mönster + CHANS + händelser som tar bort noter. Ingen tidsförskjutning.
    bool baseHit (int t, int64_t n, Step& st) const
    {
        const auto& c = tr[(size_t) t];
        if (c.mute || pat == nullptr) return false;
        const double ppq = (double) n * divPpq (c.div);
        st = pat->get (t, stepIndex (t, n));
        if (st.vel <= 0) return false;
        if (song.on && ! songActive (t, barOf (ppq))) return false;
        if (c.chance < 0.999f && hash01 (g.seed, t, n, 1) >= (double) c.chance) return false;
        if ((g.tomrum > 0.001f || song.on) && tomrumGone (t, n, st)) return false;
        if (isEventBar (t, barOf (ppq)))
        {
            if (c.event == ETyst) return false;
            if (c.event == EHopp && inLastBeat (ppq)) return false;
        }
        return true;
    }

    // TOMRUM: stryker slag efter roll. Spöknoter försvinner först, slag på
    // fjärdedelarna hänger kvar längst. Samma slag försvinner alltid på samma
    // ställe (hash), så tomrummet blir ett mönster, inte brus.
    bool tomrumGone (int t, int64_t n, const Step& st) const
    {
        const auto& c = tr[(size_t) t];
        const double stepPpq0 = divPpq (c.div);
        const double tom = std::min (1.0, (double) g.tomrum + songTomrum (barOf ((double) n * stepPpq0)));
        double p = tom * tomrumWeight (c.role) * 0.8;
        if (p <= 0.0) return false;
        if (st.vel < 60) p *= 1.35;
        const double stepPpq = divPpq (c.div);
        const double ppq = (double) n * stepPpq;
        if (std::abs (ppq - std::round (ppq)) < 1e-6) p *= 0.5;   // på slaget
        return hash01 (g.seed, t, n, 7) < std::min (0.92, p);
    }

    // STUDS: en skiftnyckel som studsar nerför en trappa. Varje studs kortare och svagare.
    static int studsCount() { return 5; }
    static double studsPos (int r)   // i steg efter första slaget
    {
        static const double v[] = { 0.0, 0.62, 1.0, 1.24, 1.39 };
        return v[clampv (r, 0, 4)];
    }
    static double studsVel (int r) { static const double v[] = { 1.0, 0.72, 0.52, 0.37, 0.26 }; return v[clampv (r, 0, 4)]; }

    // TRÖGHET: hur många träffar i rad som kom precis före det här steget.
    int runBefore (int t, int64_t n) const
    {
        int k = 0;
        Step s;
        while (k < 4 && baseHit (t, n - 1 - k, s)) ++k;
        return k;
    }
    static double inertiaMs (int k) { static const double v[] = { 0.0, 12.0, 24.0, 38.0, 54.0 }; return v[clampv (k, 0, 4)]; }

    // INTERLOCK: har ett spår med högre prioritet (lägre nummer) en träff exakt samtidigt?
    bool collides (int t, double ppq) const
    {
        for (int u = 0; u < t; ++u)
        {
            if (tr[(size_t) u].mute) continue;
            const double su = divPpq (tr[(size_t) u].div);
            const double m = std::round (ppq / su);
            if (std::abs (m * su - ppq) > 1e-6) continue;
            Step s;
            if (baseHit (u, (int64_t) m, s)) return true;
        }
        return false;
    }

    double glideMs (int t, int64_t bar) const
    {
        const auto& c = tr[(size_t) t];
        if (c.orbit != OGlid) return 0.0;
        const int ph = mod (floorDiv (bar, barsValue (c.orbitBars)), 8);
        return 3.0 * (ph <= 4 ? ph : 8 - ph);   // 0, 3, 6, 9, 12, 9, 6, 3 ms ...
    }

    // Alla noter som steg n på spår t ger upphov till.
    void stepEvents (int t, int64_t n, std::vector<NoteEv>& out) const
    {
        Step st;
        int rollReps = 1;
        const int rv = rollVel (t, n, rollReps);
        if (rv < 0) return;
        if (rv > 0)
        {
            // virvelrullen ersätter mönstret på sitt spår, rakt på rutnätet (ingen släp: den ska driva framåt)
            const auto& c = tr[(size_t) t];
            const double step = divPpq (c.div);
            const double nom = (double) n * step;
            const int ch = g.chanPerTrack ? t + 1 : clampv (c.channel, 1, 16);
            const int note = clampv (keyedNote (c.note, 0, 0, g.key, g.scale, c.inKey), 0, 127);
            for (int r = 0; r < rollReps; ++r)
                out.push_back ({ nom + (double) r * step * 0.5, t, note, ch, std::max (1, (int) std::lround ((double) rv * (double) c.level * (r ? 0.8 : 1.0))), std::min (step * 0.4, 0.1) });
            return;
        }
        if (! baseHit (t, n, st)) return;
        const auto& c = tr[(size_t) t];
        const double step = divPpq (c.div);
        const double nom = (double) n * step;
        const int64_t bar = barOf (nom);
        const bool evBeat = isEventBar (t, bar) && inLastBeat (nom);

        double ms = c.drag;
        if (c.inertia > 0.0f) ms += (double) c.inertia * inertiaMs (runBefore (t, n));
        ms += glideMs (t, bar);
        if (evBeat && c.event == EHicka) ms += 45.0;
        ms *= (double) g.slap;
        ms += (hash01 (g.seed, t, n, 2) * 2.0 - 1.0) * (double) c.jitter * (double) g.human;
        ms = clampv (ms, 0.0, 250.0) * tempoScale();
        double off = msToPpq (ms);
        if (nav.on)
        {
            // BETONGs swing på udda sextondelar och BETONGs släp på allt
            const double s16 = nom * 4.0, r = std::round (s16);
            if (std::abs (s16 - r) < 1e-6 && (((int64_t) r) & 1) != 0) off += nav.swing * 0.5 * 0.25;
            off += msToPpq (clampv (nav.pocketMs, 0.0, 60.0));
        }

        int vel = (int) std::lround ((double) st.vel * (double) c.level);
        if (g.interlock && c.role != RKick && (collides (t, nom) || navKickAt (nom)))
        {
            if (g.ilMode == IlTyst) return;
            if (g.ilMode == IlSpoke) vel = 18 + (int) (hash01 (g.seed, t, n, 3) * 17.0);   // spöknot 18..35
            else off += 0.125;                                                            // sen 32-del
        }
        vel = clampv (vel, 1, 127);

        const double gate = std::max (0.01, (double) c.gate * step);
        const bool studs = evBeat && c.event == EStuds;
        const int reps = (evBeat && c.event == ERatchet) ? 3 : (studs ? studsCount() : 1);
        const auto iv = chordIntervals (c.chord);
        for (int r = 0; r < reps; ++r)
        {
            double p, gg;
            int v;
            if (studs)
            {
                p = nom + off + studsPos (r) * step;
                v = std::max (1, (int) std::lround ((double) vel * studsVel (r)));
                gg = std::min (gate, step * 0.2);
            }
            else
            {
                p = nom + off + (double) r * step / 3.0;
                v = r == 0 ? vel : std::max (1, (int) ((double) vel * (r == 1 ? 0.7 : 0.5)));
                gg = reps > 1 ? std::min (gate, step / 3.0 * 0.8) : gate;
            }
            for (int i : iv)
                out.push_back ({ p, t, clampv (keyedNote (c.note, st.pitch, i, g.key, g.scale, c.inKey), 0, 127), g.chanPerTrack ? t + 1 : clampv (c.channel, 1, 16), v, gg });
        }
    }

    // Hur långt bakåt vi måste titta: största möjliga förskjutning + FLYTTA + ratchet/studs.
    double maxLookPpq() const { return msToPpq (260.0 * std::max (1.0, tempoScale())) + 0.125 + 1.5; }

    // Arbetsminne för collect, reserverat en gång så att ljudtråden aldrig allokerar.
    Engine() { scratch.reserve (1024); }

    // Alla noter som ska spelas i [start, end), sorterade i tid.
    void collect (double start, double end, std::vector<NoteEv>& out) const
    {
        const double look = maxLookPpq();
        auto& tmp = scratch;
        for (int t = 0; t < NT; ++t)
        {
            if (tr[(size_t) t].mute) continue;
            const double step = divPpq (tr[(size_t) t].div);
            const int64_t n0 = (int64_t) std::floor ((start - look) / step);
            const int64_t n1 = (int64_t) std::ceil (end / step);
            tmp.clear();
            for (int64_t n = n0; n <= n1; ++n) stepEvents (t, n, tmp);
            for (auto& e : tmp)
                if (e.ppq >= start && e.ppq < end) out.push_back (e);
        }
        // stabil insättningssortering: få noter per block, och std::stable_sort kan allokera
        for (size_t i = 1; i < out.size(); ++i)
        {
            const NoteEv e = out[i];
            size_t j = i;
            while (j > 0 && out[j - 1].ppq > e.ppq) { out[j] = out[j - 1]; --j; }
            out[j] = e;
        }
    }

private:
    mutable std::vector<NoteEv> scratch;
public:

    // För GUI:t: hur sent ett steg i mönstret ligger (DRAG + TRÖGHET), utan slump.
    double staticOffsetMs (int t, int idx) const
    {
        const auto& c = tr[(size_t) t];
        if (pat == nullptr) return 0.0;
        const int len = length (t);
        double ms = c.drag;
        if (c.inertia > 0.0f)
        {
            int k = 0;
            while (k < 4 && k < len - 1 && pat->get (t, mod (idx - 1 - k, len)).vel > 0) ++k;
            ms += (double) c.inertia * inertiaMs (k);
        }
        return clampv (ms * (double) g.slap, 0.0, 250.0) * tempoScale();
    }
};
} // namespace gl
