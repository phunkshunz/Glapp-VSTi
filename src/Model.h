#pragma once

// GLAPP: grunddata. Ren C++ utan JUCE, så att motorn kan testas fristående.

#include <array>
#include <atomic>
#include <cstdint>
#include <cmath>
#include <cstdlib>
#include <initializer_list>
#include <string>
#include <vector>

#ifndef GLAPP_XL
#define GLAPP_XL 0         // GLAPP XL: byggs med -DGLAPP_XL=ON (16 spår, egen låtmotor)
#endif

namespace gl
{
constexpr int NT = GLAPP_XL ? 16 : 8;   // antal spår
constexpr int NROLES = 8;               // antal roller (tärningens regler)
constexpr int MAXS = GLAPP_XL ? 64 : 32;   // max steg per spår (XL: längre riff)

// Spårens roller. Rollen styr tärningens regler och interlock (KICK är ankaret).
enum Role { RKick, RRim, RHat, RPerk1, RPerk2, RKlick, RBas, RAckord };

inline const char* roleName (int r)
{
    static const char* n[] = { "KICK", "RIM", "HAT", "PERK 1", "PERK 2", "KLICK", "BAS", "ACKORD" };
    return n[(r < 0 || r >= NROLES) ? 0 : r];
}

// GLAPP XL: spår 9-16 lånar reglerna från en roll men har egna namn.
inline int roleOf (int t)
{
    static const int m[] = { RKick, RRim, RHat, RPerk1, RPerk2, RKlick, RBas, RAckord,
                             RHat, RRim, RPerk1, RPerk2, RPerk1, RKlick, RBas, RAckord };
    return m[(t < 0 || t >= 16) ? 0 : t];
}
inline const char* trackName (int t)
{
    static const char* n[] = { "KICK", "RIM", "HAT", "PERK 1", "PERK 2", "KLICK", "BAS", "ACKORD",
                               "ÖPPEN HAT", "CLAP", "PERK 3", "PERK 4", "TOM", "KLICK 2", "LEAD", "STAB" };
    return n[(t < 0 || t >= NT) ? 0 : t];
}

// ---------------------------------------------------------------- val-listor
// Klockdelare: längd på ett steg i kvartsnoter (ppq).
inline const std::vector<std::string>& divNames() { static const std::vector<std::string> v { "1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32" }; return v; }
inline double divPpq (int d)
{
    static const double v[] = { 1.0, 0.5, 1.0 / 3.0, 0.25, 1.0 / 6.0, 0.125 };
    return v[(d < 0 || d > 5) ? 3 : d];
}
enum Div { D4, D8, D8T, D16, D16T, D32 };

enum Orbit { OAv, OStegFram, OStegBak, OGlid };
inline const std::vector<std::string>& orbitNames() { static const std::vector<std::string> v { "AV", "STEG +", "STEG -", "GLID" }; return v; }

inline const std::vector<std::string>& barsNames() { static const std::vector<std::string> v { "1", "2", "4", "8", "16" }; return v; }
inline int barsValue (int i) { static const int v[] = { 1, 2, 4, 8, 16 }; return v[(i < 0 || i > 4) ? 2 : i]; }

enum Event { EAv, ETyst, EHicka, ERatchet, EHopp, EStuds };
inline const std::vector<std::string>& eventNames() { static const std::vector<std::string> v { "AV", "TYST", "HICKA", "RATCHET", "HOPP", "STUDS" }; return v; }

enum Chord { CEn, CMoll7, CMoll9, CKvart, CDub };
inline const std::vector<std::string>& chordNames() { static const std::vector<std::string> v { "EN TON", "MOLL 7", "MOLL 9", "KVART", "DUB" }; return v; }
// Fast storlek (ingen heap): anropas i ljudtråden för varje not.
struct Intervals
{
    int v[5] {}; int n = 1;
    const int* begin() const { return v; }
    const int* end() const { return v + n; }
};
inline Intervals chordIntervals (int c)
{
    switch (c)
    {
        case CMoll7: return { { 0, 3, 7, 10 }, 4 };
        case CMoll9: return { { 0, 3, 7, 10, 14 }, 5 };
        case CKvart: return { { 0, 5, 10, 15 }, 4 };
        case CDub:   return { { 0, 7, 10, 15 }, 4 };
        default:     return { { 0 }, 1 };
    }
}

// TONART och SKALA (GLAPP 3.4). "NOT" = som förut: spåret spelar sin egen NOT rakt av.
inline const std::vector<std::string>& keyNames() { static const std::vector<std::string> v { "NOT", "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }; return v; }
inline const std::vector<std::string>& scaleNames() { static const std::vector<std::string> v { "FRI", "MOLL", "FRYGISK", "DORISK", "HARM. MOLL", "PENTA", "LOKRISK" }; return v; }
constexpr int NSCALES = 7;
struct ScaleDef { int n; int s[7]; };
inline const ScaleDef& scaleDef (int sc)
{
    static const ScaleDef d[] = {
        { 7, { 0, 2, 3, 5, 7, 8, 10 } },   // FRI: tärningen räknar som moll
        { 7, { 0, 2, 3, 5, 7, 8, 10 } },   // MOLL
        { 7, { 0, 1, 3, 5, 7, 8, 10 } },   // FRYGISK
        { 7, { 0, 2, 3, 5, 7, 9, 10 } },   // DORISK
        { 7, { 0, 2, 3, 5, 7, 8, 11 } },   // HARM. MOLL
        { 5, { 0, 3, 5, 7, 10 } },         // PENTA (moll)
        { 7, { 0, 1, 3, 5, 6, 8, 10 } },   // LOKRISK
    };
    return d[(sc < 0 || sc >= NSCALES) ? 0 : sc];
}
// Skalsteg -> halvtoner (steg kan vara negativa och gå över oktaven)
inline int degreeToSemis (int deg, int sc)
{
    const auto& d = scaleDef (sc);
    const int o = (deg >= 0 ? deg / d.n : -((-deg + d.n - 1) / d.n));
    const int i = deg - o * d.n;
    return o * 12 + d.s[i];
}
// Närmaste skalton (vid lika avstånd: den lägre)
inline int snapToScale (int semis, int sc)
{
    if (sc <= 0) return semis;
    const auto& d = scaleDef (sc);
    const int o = (semis >= 0 ? semis / 12 : -((-semis + 11) / 12));
    const int pc = semis - o * 12;
    int best = 0, bd = 99;
    for (int k = -1; k <= d.n; ++k)
    {
        const int tone = k < 0 ? d.s[d.n - 1] - 12 : (k == d.n ? 12 : d.s[k]);
        const int dist = std::abs (pc - tone);
        if (dist < bd) { bd = dist; best = tone; }
    }
    return o * 12 + best;
}
// Tonen ett spår spelar: spårets NOT, flyttad till tonartens grundton (närmast under),
// plus stegets tonhöjd och ackordtonen, fästa i skalan.
inline int keyedNote (int base, int pitch, int interval, int key, int scale, bool inKey)
{
    if (! inKey || (key <= 0 && scale <= 0)) return base + pitch + interval;
    int root = base;
    if (key > 0)
    {
        const int pc = key - 1;
        const int d = ((base - pc) % 12 + 12) % 12;
        root = base - d + (d > 6 ? 12 : 0);
    }
    return root + snapToScale (pitch + interval, scale);
}

// ---------------------------------------------------------------- GLAPP XL: riff och stök
// ARP: ackordets toner en i taget i stället för alla samtidigt.
enum Arp { AAv, AUpp, ANer, AUppNer, ASlump };
inline const std::vector<std::string>& arpNames() { static const std::vector<std::string> v { "AV", "UPP", "NER", "UPP/NER", "SLUMP" }; return v; }

// FÖLJD: ackordföljd i skalsteg. Spår I TONART flyttas med, en ackordbyte per FÖLJD TAKT.
inline const std::vector<std::string>& progNames() { static const std::vector<std::string> v { "AV", "i VI VII i", "i iv v i", "i VII VI VII", "i III VII iv", "i v", "i II FRYG" }; return v; }
inline int progDegree (int prog, int64_t chordIdx)
{
    static const int d[][4] = { { 0, 0, 0, 0 }, { 0, -2, -1, 0 }, { 0, 3, 4, 0 }, { 0, -1, -2, -1 }, { 0, 2, -1, 3 }, { 0, 4, 0, 4 }, { 0, 1, 0, 1 } };
    const int p = (prog < 0 || prog > 6) ? 0 : prog;
    const int i = (int) (((chordIdx % 4) + 4) % 4);
    return d[p][i];
}

// GLITCH: stök på rätt ställen i frasen (sista slaget i 4-, 8- och 16-taktsfraser).
enum Glitch { GBlandat, GStutter, GRoll, GBaklanges, GFill, GHal, GNedvaxling, NGLITCH };
inline const std::vector<std::string>& glitchNames() { static const std::vector<std::string> v { "BLANDAT", "STUTTER", "ROLL", "BAKLÄNGES", "FILL", "HÅL", "NEDVÄXLING" }; return v; }

enum IlMode { IlSpoke, IlFlytta, IlTyst };
inline const std::vector<std::string>& ilNames() { static const std::vector<std::string> v { "SPOKE", "FLYTTA", "TYST" }; return v; }

// De fyra första är GLAPP 1. KÖLN, KLINISK och RASTER kom i v2 (sist i listan, så att gamla projekt laddar rätt).
// De sju första är glesa och minimala (GLAPP 1-2). De fyra sista hamrar (GLAPP 3).
enum Style { SRominimal, SBerlin, SDub, SOrganisk, SKoln, SKlinisk, SRaster, SHammare, SIndustri, SHypnos, SStok };
constexpr int NSTYLES = 11;
inline bool isHard (int style) { return style >= SHammare; }
inline const std::vector<std::string>& styleNames() { static const std::vector<std::string> v { "BUKAREST", "BERLIN", "MIKRODUB", "ORGANISK", "KÖLN", "KLINISK", "RASTER", "HAMMARE", "INDUSTRI", "HYPNOS", "STÖK" }; return v; }

// Euklidisk fördelning: k träffar jämnt utspridda över n steg, roterad rot steg.
inline bool euclidHit (int i, int k, int n, int rot)
{
    if (n <= 0 || k <= 0) return false;
    const int j = ((i + rot) % n + n) % n;
    return (j * k) % n < k;
}

// EUKLID per spår (XL 2). AV = mönstret som det är. ERSÄTT = bara de euklidiska slagen
// (mönstrets velocity, tonhöjd och upprepning följer med där de finns). PLUS = mönstret
// och de euklidiska slagen. MASK = bara de slag i mönstret som också är euklidiska.
enum Eukl { EuAv, EuErsatt, EuPlus, EuMask };
inline const std::vector<std::string>& euklNames() { static const std::vector<std::string> v { "AV", "ERSÄTT", "PLUS", "MASK" }; return v; }

// SHUFFLE (XL 2): egna tajmingkurvor på 16-delsrutnätet. Allt landar sent, aldrig tidigt,
// och kicken rörs aldrig. MÄNGD 0..1 skalar kurvan.
enum Shuf { ShAv, ShPump, ShGung, ShHalta, ShTriol, ShGrov, ShBak, ShAndas, NSHUF };
inline const std::vector<std::string>& shufNames() { static const std::vector<std::string> v { "AV", "PUMP", "GUNG", "HALTA", "TRIOL", "GROV", "BAKÅT", "ANDAS" }; return v; }
// Förskjutning i kvartsnoter för 16-delsposition pos (0-3 i slaget, b = slag i takten 0-3).
// m = MÄNGD (0..1), breath = 0..1 för ANDAS.
inline double shufCurve (int mode, int pos, int b, double m, double breath)
{
    const double sw = 0.125 * m;   // 50 % -> 75 % swing på 16-delar = 0 .. 1/8 kvartsnot
    switch (mode)
    {
        case ShPump:  return (pos & 1) ? sw : 0.0;                                         // klassisk 16-delsswing
        case ShGung:  return pos == 2 ? 2.0 * sw * 0.66 : (pos & 1 ? sw * 0.66 : 0.0);     // 8-delsswing, 16-delarna följer med
        case ShHalta: return pos == 3 ? sw * 1.3 : (pos == 1 ? sw * 0.35 : 0.0);           // sista 16-delen hänger, som ett haltande ben
        case ShTriol: return (pos == 1 || pos == 3) ? m * (1.0 / 12.0) : 0.0;               // dras mot trioler
        case ShGrov:  { const double s = (pos & 1) ? sw * 1.15 : 0.0; return std::floor (s * 24.0 + 0.5) / 24.0; }   // grovt rutnät, som en gammal sampler
        case ShBak:   return (pos == 0 && (b == 1 || b == 3)) ? 0.06 * m : ((pos & 1) ? sw * 0.5 : 0.0);   // 2 och 4 ligger bakåt
        case ShAndas: return (pos & 1) ? sw * (0.35 + 0.95 * breath) : 0.0;                // swingen andas över takterna
        default:      return 0.0;
    }
}
constexpr double kMaxShufPpq = 0.2;

// ---------------------------------------------------------------- UPPREPA (XL 2)
// Varje steg kan slå 1-8 gånger. AVSTÅND säger hur glappet mellan slagen ser ut.
// STEG delar steget jämnt (vanlig ratchet). GLAPP: varje glapp längre än det förra,
// som en studs som tappar fart. RUSA: tvärtom, slagen tätnar mot slutet.
enum Gap { GapSteg, Gap64, Gap32, Gap32T, Gap16T, Gap16, GapGlapp, GapRusa, NGAP };
inline const std::vector<std::string>& gapNames() { static const std::vector<std::string> v { "STEG", "1/64", "1/32", "1/32T", "1/16T", "1/16", "GLAPP", "RUSA" }; return v; }
constexpr int MAXREP = 8;
// Var upprepning r (0 = första slaget) landar, i kvartsnoter efter stegets början.
inline double repOffset (int gap, int r, int reps, double stepPpq)
{
    if (r <= 0) return 0.0;
    switch (gap)
    {
        case Gap64:  return r * 0.0625;
        case Gap32:  return r * 0.125;
        case Gap32T: return r * (1.0 / 12.0);
        case Gap16T: return r * (1.0 / 6.0);
        case Gap16:  return r * 0.25;
        case GapGlapp: { double p = 0.0, d = 0.0625; for (int i = 0; i < r; ++i) { p += d; d *= 1.4; } return p; }
        case GapRusa:  { double p = 0.0, d = 0.25;   for (int i = 0; i < r; ++i) { p += d; d = d * 0.7 < 1.0 / 48.0 ? 1.0 / 48.0 : d * 0.7; } return p; }
        default:     return r * stepPpq / (double) (reps < 1 ? 1 : reps);
    }
}
// Längsta möjliga svans för en upprepad not (för motorns bakåtblick)
constexpr double kMaxRepPpq = 1.8;

// ---------------------------------------------------------------- mönstret
// Ett steg: velocity (0 = av), tonhöjd i halvtoner (för BAS/ACKORD),
// UPPREPA 1-8 och AVSTÅND (XL 2).
// Lagras packat i en atomic så att GUI och ljudtråd kan dela utan lås.
struct Step { int vel = 0; int pitch = 0; int rep = 1; int gap = GapSteg; };

struct Pattern
{
    std::array<std::array<std::atomic<uint32_t>, MAXS>, NT> cell {};

    Pattern() { clear(); }
    void clear() { for (auto& t : cell) for (auto& c : t) c.store (pack ({}), std::memory_order_relaxed); }

    static uint32_t pack (Step s)
    {
        const int v = s.vel < 0 ? 0 : (s.vel > 127 ? 127 : s.vel);
        const int p = (s.pitch < -24 ? -24 : (s.pitch > 24 ? 24 : s.pitch)) + 64;
        const int r = (s.rep < 1 ? 1 : (s.rep > MAXREP ? MAXREP : s.rep)) - 1;
        const int g = s.gap < 0 || s.gap >= NGAP ? 0 : s.gap;
        return (uint32_t) (v | (p << 8) | (r << 16) | (g << 19));
    }
    static Step unpack (uint32_t c) { return { (int) (c & 0xff), (int) ((c >> 8) & 0xff) - 64, (int) ((c >> 16) & 7) + 1, (int) ((c >> 19) & 7) }; }

    Step get (int t, int i) const { return unpack (cell[(size_t) t][(size_t) i].load (std::memory_order_relaxed)); }
    void set (int t, int i, Step s) { cell[(size_t) t][(size_t) i].store (pack (s), std::memory_order_relaxed); }

    // Text: ett spår per rad, "vel:pitch" kommaseparerat (XL 2: "vel:pitch:upprepa:avstånd"
    // när steget upprepas). Används i state och presets. Gamla projekt läses som förut.
    std::string trackToString (int t) const
    {
        std::string s;
        for (int i = 0; i < MAXS; ++i)
        {
            auto st = get (t, i);
            if (i) s += ',';
            s += std::to_string (st.vel);
            if (st.rep != 1 || st.gap != GapSteg)
            {
                s += ':'; s += std::to_string (st.pitch);
                s += ':'; s += std::to_string (st.rep);
                s += ':'; s += std::to_string (st.gap);
            }
            else if (st.pitch != 0) { s += ':'; s += std::to_string (st.pitch); }
        }
        return s;
    }
    void trackFromString (int t, const std::string& s)
    {
        int i = 0;
        size_t pos = 0;
        while (i < MAXS)
        {
            size_t comma = s.find (',', pos);
            std::string tok = s.substr (pos, comma == std::string::npos ? std::string::npos : comma - pos);
            Step st;
            if (! tok.empty())
            {
                int f[4] { 0, 0, 1, 0 }, k = 0;
                size_t a = 0;
                while (k < 4)
                {
                    const size_t b = tok.find (':', a);
                    f[k++] = std::atoi (tok.substr (a, b == std::string::npos ? std::string::npos : b - a).c_str());
                    if (b == std::string::npos) break;
                    a = b + 1;
                }
                st.vel = f[0]; st.pitch = f[1]; st.rep = k > 2 ? f[2] : 1; st.gap = k > 3 ? f[3] : GapSteg;
            }
            set (t, i++, st);
            if (comma == std::string::npos) break;
            pos = comma + 1;
        }
        for (; i < MAXS; ++i) set (t, i, {});
    }
};

// ---------------------------------------------------------------- inställningar
// Allt motorn behöver om ett spår. Läses från parametrarna varje block.
struct TrackCfg
{
    int role = 0;
    bool mute = false;
    int length = 16;      // 1..32
    int div = D16;
    int note = 36;
    int channel = 1;      // 1..16
    float level = 1.0f;   // 0..1.5
    float drag = 0.0f;    // ms, 0..60
    float inertia = 0.0f; // 0..1
    float jitter = 0.0f;  // ms, 0..5
    float chance = 1.0f;  // 0..1
    float gate = 0.4f;    // del av steget, 0.05..1
    int orbit = OAv;
    int orbitBars = 2;    // index i barsNames
    int event = EAv;
    int eventBars = 3;    // index i barsNames
    int chord = CEn;
    bool inKey = false;   // följer TONART och SKALA (BAS och ACKORD från start)
    int arp = AAv;        // XL: arpeggio över ackordet
    float slide = 0.0f;   // XL: chans att noten glider in i nästa (överlapp = 303-slide i SYRA/GRUND)
    int eukl = EuAv;      // XL 2: EUKLID-läge
    int euSlag = 5;       // XL 2: antal euklidiska slag
    int euRot = 0;        // XL 2: rotation i steg
};

struct GlobalCfg
{
    float slap = 1.0f;    // skalar allt släp, 0..2
    float human = 1.0f;   // skalar jitter, 0..2
    bool followTempo = true;
    bool interlock = true;
    int ilMode = IlSpoke;
    float tomrum = 0.0f;  // 0..1, stryker slag (kicken rörs aldrig)
    uint32_t seed = 1;
    int key = 0;          // 0 = NOT, 1..12 = C..B
    int scale = 0;        // 0 = FRI
    bool chanPerTrack = false;   // XL: spår 1-16 skickar på kanal 1-16
    int prog = 0;         // XL: FÖLJD (0 = av)
    int progBars = 1;     // XL: takter per ackord, index i barsNames
    float glitch = 0.0f;  // XL: hur ofta stöket slår till, 0..1
    int glitchMode = GBlandat;
    // XL: TID + KRYP (samma motor som KUGGE). TID = egen längd på varje 16-del, takten håller längden.
    float tid[16] { 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f };
    bool tidPa = false;
    float kryp = 0.0f;    // 0..1: TID och spårens timing kryper långsamt över takterna (aldrig kicken)
    int64_t krypFran = 0; // takten då HEM trycktes
    int shuf = 0;         // XL 2: SHUFFLE-läge
    float shufMangd = 0.5f;
};

// TOMRUM: hur gärna en roll tappar slag. Hat och klick går först, kicken aldrig.
inline double tomrumWeight (int role)
{
    static const double w[] = { 0.0, 0.35, 1.0, 0.8, 0.8, 0.9, 0.45, 0.6 };
    return w[(role < 0 || role >= NROLES) ? 0 : role];
}

// Snabb deterministisk slump: samma steg ger alltid samma värde, så att
// sökning, loopar och export blir stabila.
inline double hash01 (uint32_t seed, int track, int64_t n, int salt)
{
    uint64_t x = (uint64_t) seed * 0x9E3779B97F4A7C15ull ^ ((uint64_t) (uint32_t) track << 48) ^ (uint64_t) n * 0xBF58476D1CE4E5B9ull ^ ((uint64_t) salt << 56);
    x ^= x >> 30; x *= 0xBF58476D1CE4E5B9ull;
    x ^= x >> 27; x *= 0x94D049BB133111EBull;
    x ^= x >> 31;
    return (double) (x >> 11) * (1.0 / 9007199254740992.0);
}

// Liten egen slumpgenerator för tärningen (inte beroende av JUCE).
struct Rng
{
    uint64_t s;
    explicit Rng (uint64_t seed) : s (seed * 2654435761ull + 0x632BE59BD9B4E019ull) { next(); }
    uint64_t next() { s += 0x9E3779B97F4A7C15ull; uint64_t z = s; z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull; z = (z ^ (z >> 27)) * 0x94D049BB133111EBull; return z ^ (z >> 31); }
    double uni() { return (double) (next() >> 11) * (1.0 / 9007199254740992.0); }
    int range (int lo, int hi) { return lo + (int) (uni() * (double) (hi - lo + 1)); }   // lo..hi inklusive
    float rangef (float lo, float hi) { return lo + (float) uni() * (hi - lo); }
    bool chance (double p) { return uni() < p; }
    template <typename T> T pick (std::initializer_list<T> l) { auto i = (size_t) range (0, (int) l.size() - 1); return *(l.begin() + i); }
};
} // namespace gl
