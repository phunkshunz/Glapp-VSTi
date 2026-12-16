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
    double gatePpq; double offsetMs=0;   // notlängd
};

class Engine
{
public:
    const Pattern* pat = nullptr;
    std::array<TrackCfg, NT> tr {};
    GlobalCfg g;
    struct Mechanics {
        bool enabled=false, anchor=true;
        double shaft=0, play=0, weight=0, dynamics=0, accent=0, timing=0, strength=0;
        double shift[NT]{}, dna[16]{}, velocity[16]{};
    } mech;
    // Interpolate noise at musical positions, independent of host block and seek history.
    double drift(int lane,double pos,int seed) const {
        auto i=(int64_t)std::floor(pos);
        double x=pos-(double)i;
        double a=hash01(g.seed,lane,i,seed), b=hash01(g.seed,lane,i+1,seed);
        return 2*(a+(b-a)*x*x*(3-2*x))-1;
    }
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

    // ---- TID + KRYP (XL) ----
    static double mjuktBrus (uint32_t seed, int i, double x)
    {
        const double x0 = std::floor (x), f = x - x0;
        auto h = [&] (double xi) { return hash01 (seed, i + 101, (int64_t) xi, 77) * 2.0 - 1.0; };
        const double w = f * f * (3.0 - 2.0 * f);
        return h (x0) + (h (x0 + 1.0) - h (x0)) * w;
    }
    double krypMangd (int64_t bar) const
    {
        if (g.kryp <= 0.0f) return 0.0;
        return (double) g.kryp * clampv ((double) (bar - g.krypFran) / 8.0, 0.0, 1.0);
    }
    // Takten delas i 16 fält som var och ett får egen längd; tiden inuti ett fält sträcks rakt.
    // Ettan i takten ligger alltid kvar, så GLAPP håller takten mot allt annat.
    double tidPos (double ppq) const
    {
        if (! g.tidPa) return ppq;
        const int64_t bar = barOf (ppq);
        const double x = (ppq - (double) bar * barPpq) / barPpq * 16.0;
        const int seg = clampv ((int) std::floor (x), 0, 15);
        double f[16], sum = 0.0;
        const double km = krypMangd (bar);
        for (int i = 0; i < 16; ++i)
        {
            double v = g.tid[i];
            if (km > 0.0) v += 0.15 * km * mjuktBrus (g.seed ^ 0x71D0u, i, (double) (bar - g.krypFran) / 6.0);
            f[i] = std::exp2 ((clampv (v, 0.0, 1.0) - 0.5) * 2.0);
            sum += f[i];
        }
        double start = 0.0;
        for (int i = 0; i < seg; ++i) start += f[i];
        const double pos16 = (start + (x - seg) * f[seg]) * 16.0 / sum;
        return (double) bar * barPpq + pos16 / 16.0 * barPpq;
    }
    // Var ett slag hamnar: utan TID exakt som förut (samma räkneordning, bit för bit)
    double placera (double nom, double rel, double off) const { return g.tidPa ? tidPos (nom + rel) + off : nom + off + rel; }
    // KRYP på ett spårs timing, i ms (aldrig kicken)
    double krypMs (int t, int64_t bar) const
    {
        const double km = krypMangd (bar);
        if (km <= 0.0 || tr[(size_t) t].role == RKick) return 0.0;
        return 8.0 * km * mjuktBrus (g.seed ^ 0x6B52u, t, (double) (bar - g.krypFran) / 5.0);
    }
    double msToPpq (double ms) const { return ms / 1000.0 * bpm / 60.0; }
    // SHUFFLE (XL 2): hur sent en not på det här stället hamnar. Bara på 16-delsrutnätet.
    double shufPpq (int t, double nom) const
    {
        if (g.shuf <= ShAv || g.shuf >= NSHUF || tr[(size_t) t].role == RKick) return 0.0;
        const double s16 = nom * 4.0, r = std::round (s16);
        if (std::abs (s16 - r) > 1e-6) return 0.0;
        const int64_t k = (int64_t) r;
        const int pos = mod (k, 4), b = mod (floorDiv (k, 4), 4);
        double breath = 0.0;
        if (g.shuf == ShAndas)
        {
            const double x = nom / barPpq / 4.0;   // en andning per fyra takter
            breath = 0.5 + 0.5 * mjuktBrus (g.seed ^ 0x5A0Fu, 3, x);
        }
        return shufCurve (g.shuf, pos, b, clampv ((double) g.shufMangd, 0.0, 1.0), clampv (breath, 0.0, 1.0));
    }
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

    // Steget som det faktiskt spelas: mönstret, med EUKLID (XL 2) ovanpå.
    Step effStep (int t, int idx) const
    {
        Step st = pat->get (t, idx);
        const auto& c = tr[(size_t) t];
        if (c.eukl == EuAv) return st;
        const int len = length (t);
        const bool hit = euclidHit (idx, clampv (c.euSlag, 0, len), len, c.euRot);
        // första euklidiska slaget i varvet får accent, resten lite lägre
        int first = -1;
        if (hit && st.vel <= 0) for (int i = 0; i < len; ++i) if (euclidHit (i, clampv (c.euSlag, 0, len), len, c.euRot)) { first = i; break; }
        const int euVel = idx == first ? 112 : 88;
        switch (c.eukl)
        {
            case EuErsatt: if (! hit) return {}; if (st.vel <= 0) st = { euVel, 0, 1, GapSteg }; return st;
            case EuPlus:   if (hit && st.vel <= 0) st = { euVel, 0, 1, GapSteg }; return st;
            case EuMask:   return hit ? st : Step {};
            default:       return st;
        }
    }

    // Grundträff: mönster + CHANS + händelser som tar bort noter. Ingen tidsförskjutning.
    bool baseHit (int t, int64_t n, Step& st) const
    {
        const auto& c = tr[(size_t) t];
        if (c.mute || pat == nullptr) return false;
        const double ppq = (double) n * divPpq (c.div);
        st = effStep (t, stepIndex (t, n));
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

    // ------------------------------------------------------------ FÖLJD och GLITCH (GLAPP XL)
    // FÖLJD: hur många halvtoner spår I TONART flyttas i den här takten.
    int progShift (int64_t bar) const
    {
        if (g.prog <= 0) return 0;
        const int64_t idx = floorDiv (bar, barsValue (g.progBars));
        return degreeToSemis (progDegree (g.prog, idx), g.scale <= 0 ? 1 : g.scale);
    }

    // Spelar spåret alls i den här takten (inte tystat, och med i låten)?
    bool playsAt (int t, int64_t bar) const
    {
        if (tr[(size_t) t].mute) return false;
        return ! song.on || songActive (t, bar);
    }

    // GLITCH: vilket stök (om något) som slår till på sista slaget i den här takten.
    // Bara på frasgränser: sista takten i 4 (sällan), 8 (ofta) och 16 (nästan alltid).
    // Med låtmotorn: alltid i slutet av breaket, aldrig i lyftets sista takt (där rullen bor).
    int glitchAt (int64_t bar) const
    {
        if (g.glitch <= 0.001f) return -1;
        const double gv = (double) g.glitch;
        double p = 0.0;
        if (mod (bar, 16) == 15) p = std::min (1.0, gv * 1.2);
        else if (mod (bar, 8) == 7) p = gv * 0.7;
        else if (mod (bar, 4) == 3) p = gv * 0.35;
        if (song.on)
        {
            const auto sp = songPos (bar);
            const bool last = sp.barInDel == sp.delBars - 1;
            if (sp.fas == FLyft && last) return -1;
            if (sp.fas == FBreak && last) p = std::max (p, std::min (1.0, gv * 1.5));
            if (sp.fas == FIntro || sp.fas == FUtro) p *= 0.5;
        }
        if (p <= 0.0 || hash01 (g.seed, 97, bar, 30) >= p) return -1;
        if (g.glitchMode > GBlandat && g.glitchMode < NGLITCH) return g.glitchMode;
        return clampv (1 + (int) (hash01 (g.seed, 97, bar, 31) * 6.0), 1, NGLITCH - 1);
    }
    // ROLL: hatten (första hat-spåret som spelar). FILL: TOM (XL) eller PERK 1.
    int glitchRollTrack (int64_t bar) const
    {
        for (int t = 0; t < NT; ++t) if (tr[(size_t) t].role == RHat && playsAt (t, bar)) return t;
        return -1;
    }
    int fillTrack (int64_t bar) const
    {
        constexpr int tom = NT > 12 ? 12 : 3;
        if (playsAt (tom, bar)) return tom;
        return playsAt (RPerk1, bar) ? (int) RPerk1 : -1;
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
        // GLITCH: stöket på sista slaget i frasen
        int glz = 0;
        double beatPos = 0.0;   // 0..1 genom sista slaget
        {
            const auto& c = tr[(size_t) t];
            const double step = divPpq (c.div);
            const double nom = (double) n * step;
            const int64_t bar = barOf (nom);
            const int gk = glitchAt (bar);
            const double beatStart = (double) bar * barPpq + barPpq - 1.0;
            if (gk > 0 && nom + step > beatStart + 1e-9 && nom < beatStart + 1.0 - 1e-9)
            {
                beatPos = clampv (nom - beatStart, 0.0, 1.0);
                if (inLastBeat (nom)) glz = gk;
                // HÅL: allt utom kicken tystnar sista halva slaget
                if (gk == GHal && c.role != RKick && nom >= beatStart + 0.5 - 1e-9) return;
                // ROLL och FILL spelar själva, oavsett mönster
                const bool gen = (gk == GRoll && t == glitchRollTrack (bar)) || (gk == GFill && t == fillTrack (bar));
                if (gen)
                {
                    const double res = gk == GRoll ? 0.125 : 0.25;
                    const int ch = g.chanPerTrack ? t + 1 : clampv (c.channel, 1, 16);
                    for (double q = std::max (beatStart, std::ceil ((nom - 1e-9) / res) * res); q < nom + step - 1e-9; q += res)
                    {
                        const double f = clampv (q - beatStart, 0.0, 1.0);
                        const int v0 = gk == GRoll ? (int) (50.0 + 72.0 * f) : (int) (84.0 + 40.0 * f);
                        // fillen går nedåt i tonart på melodiska spår; trumspår behåller sin not (annars byter BETONG pad)
                        const int pit = (gk == GFill && c.inKey) ? -degreeToSemis ((int) (f * 4.0), g.scale <= 0 ? 1 : g.scale) : 0;
                        const int note = clampv (keyedNote (c.note, pit, 0, g.key, g.scale, c.inKey), 0, 127);
                        out.push_back ({ tidPos (q), t, note, ch, clampv ((int) std::lround ((double) v0 * (double) c.level), 1, 127), std::min (res * 0.6, 0.1) });
                    }
                    return;
                }
            }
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
        double velocityScale=1;
        if(mech.enabled && !(mech.anchor && c.role==RKick)) {
            int cell=mod((int64_t)std::llround(nom*4),16);
            double load=0;
            for(int back=1;back<=4;++back) {
                Step prev;
                if(baseHit(t,n-back,prev))
                    load+=prev.vel/127.0*std::exp(-back*step*60.0/bpm/(.06+.25*mech.weight));
            }
            double extra=mech.shift[t]+12*mech.shaft*drift(0,nom*.43,17)
                +9*mech.play*drift(t,nom*2.7,18)+7*load*mech.weight;
            ms=clampv(ms+extra,-85.,250.)*tempoScale();
            ms+=mech.dna[cell]*mech.timing*15000.0/bpm;
            velocityScale=1+mech.dynamics*(.12-.21*load-.004*extra)
                +mech.accent*.23*std::cos(nom*3.14159265*.75+t)
                +mech.strength*mech.velocity[cell];
        } else ms = clampv (ms, 0.0, 250.0) * tempoScale();

        ms += krypMs (t, bar);
        double off = msToPpq (ms) + shufPpq (t, nom);
        if (nav.on)
        {
            // BETONGs swing på udda sextondelar och BETONGs släp på allt
            const double s16 = nom * 4.0, r = std::round (s16);
            if (std::abs (s16 - r) < 1e-6 && (((int64_t) r) & 1) != 0) off += nav.swing * 0.5 * 0.25;
            off += msToPpq (clampv (nav.pocketMs, 0.0, 60.0));
        }

        int vel = (int) std::lround ((double) st.vel * (double) c.level * velocityScale);
        if (g.interlock && c.role != RKick && (collides (t, nom) || navKickAt (nom)))
        {
            if (g.ilMode == IlTyst) return;
            if (g.ilMode == IlSpoke) vel = 18 + (int) (hash01 (g.seed, t, n, 3) * 17.0);   // spöknot 18..35
            else off += 0.125;                                                            // sen 32-del
        }
        vel = clampv (vel, 1, 127);

        double gate = std::max (0.01, (double) c.gate * step);
        // SLIDE: noten hänger kvar in i nästa (överlapp). SYRA, GRUND och 303-kloner glider då.
        if (c.slide > 0.001f && hash01 (g.seed, t, n, 21) < (double) c.slide) gate = step * 1.15;
        const bool studs = evBeat && c.event == EStuds;
        const bool stutter = glz == GStutter, bakl = glz == GBaklanges;
        int reps = (evBeat && c.event == ERatchet) ? 3 : (studs ? studsCount() : 1);
        if (stutter && c.role != RKick) reps = clampv ((int) std::lround (step / 0.0625), 2, 8);
        if (bakl && c.role != RKick) reps = 3;
        // UPPREPA (XL 2): stegets egna slag. Händelser och stök går före.
        const bool stegRep = reps == 1 && ! studs && st.rep > 1;
        if (stegRep) reps = clampv (st.rep, 2, MAXREP);
        // FÖLJD flyttar spår i tonart; NEDVÄXLING drar ner dem stegvis genom sista slaget
        int pitch = st.pitch + (c.inKey ? progShift (bar) : 0);
        if (glz == GNedvaxling && c.inKey) pitch -= 1 + (int) (beatPos * 4.0);
        const auto iv = chordIntervals (c.chord);
        const int ch = g.chanPerTrack ? t + 1 : clampv (c.channel, 1, 16);
        // ARP: en ackordton per steg i stället för alla på en gång
        int arpPick = -1;
        if (c.arp != AAv && iv.n > 1)
        {
            const int N = iv.n;
            const int64_t k = n < 0 ? -n : n;
            switch (c.arp)
            {
                case AUpp:    arpPick = (int) (k % N); break;
                case ANer:    arpPick = N - 1 - (int) (k % N); break;
                case AUppNer: { const int per = 2 * N - 2; const int ph = (int) (k % per); arpPick = ph < N ? ph : per - ph; break; }
                default:      arpPick = clampv ((int) (hash01 (g.seed, t, n, 22) * N), 0, N - 1); break;
            }
        }
        for (int r = 0; r < reps; ++r)
        {
            double p, gg;
            int v;
            if (studs)
            {
                p = placera (nom, studsPos (r) * step, off);
                v = std::max (1, (int) std::lround ((double) vel * studsVel (r)));
                gg = std::min (gate, step * 0.2);
            }
            else if (stutter && c.role != RKick)
            {
                // STUTTER: samma slag hackas i 64-delar, lite svagare för varje
                p = placera (nom, (double) r * 0.0625, off);
                v = std::max (1, (int) std::lround ((double) vel * (1.0 - 0.09 * r)));
                gg = 0.045;
            }
            else if (bakl && c.role != RKick)
            {
                // BAKLÄNGES: ratchet som växer, svagt till starkt, som ett baklängesspelat slag
                static const double bv[] = { 0.35, 0.65, 1.0 };
                p = placera (nom, (double) r * step / 3.0, off);
                v = std::max (1, (int) std::lround ((double) vel * bv[r]));
                gg = std::min (gate, step / 3.0 * 0.8);
            }
            else if (stegRep)
            {
                // UPPREPA: glappet mellan slagen enligt AVSTÅND, varje slag lite svagare
                const double a = repOffset (st.gap, r, reps, step);
                const double nxt = repOffset (st.gap, r + 1, reps, step);
                p = placera (nom, a, off);
                v = std::max (1, (int) std::lround ((double) vel * std::max (0.4, 1.0 - 0.08 * r)));
                gg = std::min (gate, std::max (0.01, (nxt - a) * 0.8));
            }
            else
            {
                p = placera (nom, (double) r * step / 3.0, off);
                v = r == 0 ? vel : std::max (1, (int) ((double) vel * (r == 1 ? 0.7 : 0.5)));
                gg = reps > 1 ? std::min (gate, step / 3.0 * 0.8) : gate;
            }
            if(mech.enabled && nom==0 && p<0)p=0;
            for (int k = 0; k < iv.n; ++k)
            {
                if (arpPick >= 0 && k != arpPick) continue;
                out.push_back ({ p, t, clampv (keyedNote (c.note, pitch, iv.v[k], g.key, g.scale, c.inKey), 0, 127), ch, v, gg, (p-nom)*60000./bpm });
            }
        }
    }

    // Hur långt bakåt vi måste titta: största möjliga förskjutning + FLYTTA + ratchet/studs.
    double maxLookPpq() const { return msToPpq ((g.kryp > 0.0f ? 270.0 : 260.0) * std::max (1.0, tempoScale())) + 0.125 + kMaxShufPpq + std::max (1.5, kMaxRepPpq) + (g.tidPa ? 1.6 : 0.0); }

    // Arbetsminne för collect, reserverat en gång så att ljudtråden aldrig allokerar.
    Engine() { scratch.reserve (1024); }

    // Alla noter som ska spelas i [start, end), sorterade i tid.
    void collect (double start, double end, std::vector<NoteEv>& out) const
    {
        const double look = maxLookPpq()+.125+msToPpq(60);
        auto& tmp = scratch;
        for (int t = 0; t < NT; ++t)
        {
            if (tr[(size_t) t].mute) continue;
            const double step = divPpq (tr[(size_t) t].div);
            const int64_t n0 = (int64_t) std::floor ((start - look) / step);
            const int64_t n1 = (int64_t) std::ceil ((end + msToPpq(85*tempoScale()+10)+.125+kMaxShufPpq+(g.tidPa ? 1.6 : 0.0)) / step);   // TID kan dra ett senare steg framåt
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
            while (k < 4 && k < len - 1 && effStep (t, mod (idx - 1 - k, len)).vel > 0) ++k;
            ms += (double) c.inertia * inertiaMs (k);
        }
        return clampv (ms * (double) g.slap, 0.0, 250.0) * tempoScale();
    }
};
} // namespace gl
