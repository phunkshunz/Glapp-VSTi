#include "PluginProcessor.h"
#if GLAPP_XL
 #include "Licens.h"
#endif
#include "PluginEditor.h"

using namespace gl;

namespace
{
const char* kKeys[18] = { "tyst", "frys", "langd", "takt", "not", "kanal", "niva", "drag", "trog",
                          "jitter", "chans", "gate", "orbit", "orbtakt", "hand", "handtakt", "ackord", "iton" };
enum K { KTyst, KFrys, KLangd, KTakt, KNot, KKanal, KNiva, KDrag, KTrog, KJitter, KChans, KGate, KOrbit, KOrbTakt, KHand, KHandTakt, KAckord, KITon };
}

GlappProcessor::GlappProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "GLAPP", createLayout())
{
    rack.bind(apvts);
    for (int t = 0; t < NT; ++t)
        for (int k = 0; k < 18; ++k)
            raw[(size_t) t].p[k] = apvts.getRawParameterValue (tid (t, kKeys[k]));
    pSlap = apvts.getRawParameterValue ("slap");
    pHuman = apvts.getRawParameterValue ("human");
    pTomrum = apvts.getRawParameterValue ("tomrum");
    pFolj = apvts.getRawParameterValue ("foljtempo");
    pIl = apvts.getRawParameterValue ("interlock");
    pIlMode = apvts.getRawParameterValue ("ilmode");
    pProv = apvts.getRawParameterValue ("prov");
    pProvNiva = apvts.getRawParameterValue ("provniva");
    pKit = apvts.getRawParameterValue ("kit");
    pMuller = apvts.getRawParameterValue ("muller");
    pTryck = apvts.getRawParameterValue ("tryck");
    pMorker = apvts.getRawParameterValue ("morker");
    pSpela = apvts.getRawParameterValue ("spela");
    pTempo = apvts.getRawParameterValue ("tempo");
    pNav = apvts.getRawParameterValue ("nav");
    pMotor = apvts.getRawParameterValue ("motor");
    pKey = apvts.getRawParameterValue ("tonart");
    pScale = apvts.getRawParameterValue ("skala");
#if GLAPP_XL
   #if GLAPP_TEST_UNLOCKED
    licens::upplast().store (true);   // bara testverktygen
   #else
    licens::kontrollera();            // finns en giltig bundlenyckel på datorn?
   #endif
    pSong = apvts.getRawParameterValue ("lmotor");
    pForm = apvts.getRawParameterValue ("lform");
    pEnergi = apvts.getRawParameterValue ("energi");
    pVariation = apvts.getRawParameterValue ("variation");
    pKanalPer = apvts.getRawParameterValue ("kanalper");
    pProg = apvts.getRawParameterValue ("folj");
    pProgBars = apvts.getRawParameterValue ("foljtakt");
    pGlitch = apvts.getRawParameterValue ("glitch");
    pGlitchLage = apvts.getRawParameterValue ("glitchlage");
    for (int i = 0; i < 16; ++i) pTidSteg[(size_t) i] = apvts.getRawParameterValue ("tidsteg" + juce::String (i));
    pTidPa = apvts.getRawParameterValue ("tidpa");
    pKryp = apvts.getRawParameterValue ("kryp");
    pShuf = apvts.getRawParameterValue ("shuffle");
    pShufMangd = apvts.getRawParameterValue ("shufmangd");
    for (int t = 0; t < NT; ++t)
    {
        pArp[(size_t) t] = apvts.getRawParameterValue (tid (t, "arp"));
        pSlide[(size_t) t] = apvts.getRawParameterValue (tid (t, "slide"));
        pEukl[(size_t) t] = apvts.getRawParameterValue (tid (t, "eukl"));
        pEuSlag[(size_t) t] = apvts.getRawParameterValue (tid (t, "euslag"));
        pEuRot[(size_t) t] = apvts.getRawParameterValue (tid (t, "eurot"));
    }
#endif
    startTimerHz (5);

    pending.reserve (512);
    events.reserve (512);
    engine.pat = &pattern;

    // Startläge: första Bukarest-presetet, så att det låter direkt.
    loadPreset (SHammare * PRESETS_PER_STYLE);   // nya GLAPP startar på HAMMARE 01: mörkt och hårt från första slaget
    undoStack.clear();

    // Som fristående app finns ingen DAW: då startar GLAPP med eget ljud och egen klocka.
    if (wrapperType == wrapperType_Standalone)
    {
        setParam ("prov", 1.0f);
        setParam ("spela", 1.0f);
    }
}

// NAV öppnas här, aldrig i ljudtråden
void GlappProcessor::timerCallback()
{
    if (pNav->load() > 0.5f && ! navTried) { navTried = true; bool ok=true; for(int i=0;i<4;++i) ok=groups[(size_t)i].open(i) && ok; navReady.store(ok); }
    else if (pNav->load() <= 0.5f && ! navReady.load()) navTried = false;
}

bool GlappProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono() || out.isDisabled();
}

void GlappProcessor::prepareToPlay (double sampleRate, int)
{
    sr = sampleRate > 0 ? sampleRate : 48000.0;
    prov.prepare (sr);
    pending.clear();
    wasRunning = false;
    expectedPpq = -1.0e9;
}

// ---------------------------------------------------------------- inställningar -> motor
void GlappProcessor::readConfig (Engine& e) const
{
    for (int t = 0; t < NT; ++t)
    {
        const auto& r = raw[(size_t) t];
        auto& c = e.tr[(size_t) t];
        c.role = roleOf (t);
        c.mute = r.p[KTyst]->load() > 0.5f;
        c.length = juce::jlimit (1, MAXS, juce::roundToInt (r.p[KLangd]->load()));
        c.div = juce::roundToInt (r.p[KTakt]->load());
        c.note = juce::roundToInt (r.p[KNot]->load());
        c.channel = juce::roundToInt (r.p[KKanal]->load());
        c.level = r.p[KNiva]->load();
        c.drag = r.p[KDrag]->load();
        c.inertia = r.p[KTrog]->load();
        c.jitter = r.p[KJitter]->load();
        c.chance = r.p[KChans]->load();
        c.gate = r.p[KGate]->load();
        c.orbit = juce::roundToInt (r.p[KOrbit]->load());
        c.orbitBars = juce::roundToInt (r.p[KOrbTakt]->load());
        c.event = juce::roundToInt (r.p[KHand]->load());
        c.eventBars = juce::roundToInt (r.p[KHandTakt]->load());
        c.chord = juce::roundToInt (r.p[KAckord]->load());
        c.inKey = r.p[KITon]->load() > 0.5f;
        c.arp = pArp[(size_t) t] != nullptr ? juce::roundToInt (pArp[(size_t) t]->load()) : 0;
        c.slide = pSlide[(size_t) t] != nullptr ? pSlide[(size_t) t]->load() : 0.0f;
        c.eukl = pEukl[(size_t) t] != nullptr ? juce::roundToInt (pEukl[(size_t) t]->load()) : 0;
        c.euSlag = pEuSlag[(size_t) t] != nullptr ? juce::roundToInt (pEuSlag[(size_t) t]->load()) : 5;
        c.euRot = pEuRot[(size_t) t] != nullptr ? juce::roundToInt (pEuRot[(size_t) t]->load()) : 0;
    }
    auto& m=e.mech;
    m.enabled=rack[0]>.5f; m.anchor=rack[8]<.5f;
    m.shaft=rack[1]; m.play=rack[2]; m.weight=rack[3]; m.dynamics=rack[4];
    m.accent=rack[5]; m.timing=rack[6]; m.strength=rack[7];
    for(int i=0;i<NT;++i) m.shift[i]=rack[10+i];
    for(int i=0;i<16;++i) { m.dna[i]=rack[26+i]; m.velocity[i]=rack[42+i]; }
    e.g.slap = pSlap->load();
    e.g.human = pHuman->load();
    e.g.tomrum = pTomrum->load();
    e.g.followTempo = pFolj->load() > 0.5f;
    e.g.interlock = pIl->load() > 0.5f;
    e.g.ilMode = juce::roundToInt (pIlMode->load());
    e.g.seed = seed.load();
    e.g.key = juce::roundToInt (pKey->load());
    e.g.scale = juce::roundToInt (pScale->load());
    e.song = {};
    e.g.chanPerTrack = false;
    if (pSong != nullptr)
    {
        e.song.on = pSong->load() > 0.5f;
        e.song.form = juce::roundToInt (pForm->load());
        e.song.energy = pEnergi->load();
        e.song.variation = pVariation->load();
        e.g.chanPerTrack = pKanalPer->load() > 0.5f;
        e.g.prog = juce::roundToInt (pProg->load());
        e.g.progBars = juce::roundToInt (pProgBars->load());
        e.g.glitch = pGlitch->load();
        e.g.glitchMode = juce::roundToInt (pGlitchLage->load());
        for (int i = 0; i < 16; ++i) e.g.tid[i] = pTidSteg[(size_t) i]->load();
        e.g.tidPa = pTidPa->load() > 0.5f;
        e.g.kryp = pKryp->load();
        e.g.krypFran = krypFran.load (std::memory_order_relaxed);
        e.g.shuf = pShuf != nullptr ? juce::roundToInt (pShuf->load()) : 0;
        e.g.shufMangd = pShufMangd != nullptr ? pShufMangd->load() : 0.5f;
    }
    e.pat = &pattern;
}

// ---------------------------------------------------------------- ljudtråden
// MOTOR (kräver NAV): BETONG:s motor berättar var i låten vi är. GLAPP spelar glest i introt och
// breaket (TOMRUM stryker slag, kicken rörs aldrig), tätare och mer mänskligt i uppbyggnaden
// och fullt i droppet.
void GlappProcessor::foljMotorn (Engine& e, int n)
{
    if (pNav->load() <= 0.5f || pMotor->load() <= 0.5f || ! navReady.load() || e.song.on) { navMotor.active = false; return; }   // XL: egen låtmotor går före BETONGs
    navMotor.update (bus(), juce::Time::currentTimeMillis(), n / juce::jmax (1.0, sr));
    if (! navMotor.active) return;
    const auto& m = navMotor;
    const float e01 = juce::jlimit (0.0f, 1.0f, m.energy);
    float t = e.g.tomrum + 0.45f * (1.0f - e01) + 0.5f * m.brk - 0.3f * m.lift - 0.4f * m.drop;
    if (m.fas == mh::FasIntro) t += 0.2f;
    e.g.tomrum = juce::jlimit (0.0f, 0.95f, t);
    e.g.human = juce::jlimit (0.0f, 2.0f, e.g.human + 0.4f * m.lift);
    e.g.slap = juce::jlimit (0.0f, 2.0f, e.g.slap * (1.0f + 0.3f * m.brk));
}

void GlappProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    buffer.clear();
#if GLAPP_XL
    // Ingen giltig nyckel: tyst, inga noter, tills XL låses upp med en bundlenyckel
    if (! licens::upplast().load (std::memory_order_relaxed))
    {
        midi.clear();
        for (auto& pn : pending) midi.addEvent (juce::MidiMessage::noteOff (pn.channel, pn.note), 0);
        pending.clear();
        return;
    }
#endif

    readConfig (engine);
    foljMotorn (engine, buffer.getNumSamples());

    // Tid: följ DAW:en när den spelar, annars den egna klockan (SPELA).
    double bpm = (double) pTempo->load();
    double ppq = 0.0;
    double barPpq = 4.0;
    bool hostPlaying = false;
    if (auto* ph = getPlayHead())
    {
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm()) bpm = *b;
            if (auto ts = pos->getTimeSignature())
                if (ts->numerator > 0 && ts->denominator > 0) barPpq = ts->numerator * 4.0 / ts->denominator;
            if (pos->getIsPlaying())
                if (auto p = pos->getPpqPosition()) { hostPlaying = true; ppq = *p; }
        }
    }
    bpm = juce::jlimit (20.0, 400.0, bpm);

    const bool spela = pSpela->load() > 0.5f;
    if (! hostPlaying)
    {
        if (spela && ! internalWasOn) internalPpq = 0.0;
        ppq = internalPpq;
    }
    internalWasOn = spela;
    const bool running = hostPlaying || spela;

    engine.bpm = bpm;
    engine.barPpq = barPpq;
    // NAV: BETONGs swing, släp och kick
    {
        Engine::NavCfg nc;
        int status = 0;
        if (pNav->load() > 0.5f)
        {
            status = 1;
            if (navReady.load() && bus().alive (juce::Time::currentTimeMillis()))
                if (auto* st = bus().state(); st != nullptr && st->playing != 0)
                {
                    status = 2;
                    nc.on = true;
                    nc.swing = juce::jlimit (0.0, 0.75, (double) st->swing);
                    nc.pocketMs = juce::jlimit (0.0, 60.0, (double) st->pocketMs);
                    nc.kickMask = st->kickSteps & 0xFFFFu;
                }
        }
        engine.nav = nc;
        navStatus.store (status);
    }
    const double ppqPerSample = bpm / 60.0 / sr;
    const double end = ppq + n * ppqPerSample;

    // Stopp eller hopp i tiden: släpp alla hängande noter.
    const bool panic=rack.panic.exchange(false);
    if(panic)prov.silence();
    if (panic || ! running || ! wasRunning || std::abs (ppq - expectedPpq) > 1.0e-3)
    {
        for (auto& p : pending) midi.addEvent (juce::MidiMessage::noteOff (p.channel, p.note), 0);
        pending.clear();
    }

    prov.colour=engine.mech.enabled ? rack[58] : 0;
    const bool provOn = buffer.getNumChannels()>0 && pProv->load() > 0.5f;
    const float provLevel = pProvNiva->load();
    prov.kit.store (juce::roundToInt (pKit->load()), std::memory_order_relaxed);
    prov.muller.store (pMuller->load(), std::memory_order_relaxed);
    prov.tryck.store (pTryck->load(), std::memory_order_relaxed);
    prov.morker.store (pMorker->load(), std::memory_order_relaxed);
    auto* L = provOn ? buffer.getWritePointer (0):nullptr;
    auto* R = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : L;
    int rendered = 0;

    if (running && !panic)
    {
        events.clear();
        engine.collect (ppq, end, events);

        for (auto& e : events)
        {
            const int s = juce::jlimit (0, n - 1, (int) std::floor ((e.ppq - ppq) / ppqPerSample));
            const int64_t on = sampleClock + s;
            rack.meter[e.track].store((float)e.offsetMs);
            rack.velocity[e.track].store((float)e.vel);

            // samma ton spelas redan: släpp den först
            for (size_t i = 0; i < pending.size(); ++i)
                if (pending[i].note == e.note && pending[i].channel == e.channel)
                {
                    midi.addEvent (juce::MidiMessage::noteOff (e.channel, e.note), (int) juce::jlimit<int64_t> (0, s, pending[i].at - sampleClock));
                    pending.erase (pending.begin() + (long) i);
                    break;
                }

            midi.addEvent (juce::MidiMessage::noteOn (e.channel, e.note, (juce::uint8) e.vel), s);
            const int64_t len = juce::jmax<int64_t> (1, (int64_t) (e.gatePpq / ppqPerSample));
            if (pending.size() < 500) pending.push_back ({ e.note, e.channel, on + len });

            if (provOn)
            {
                if (s > rendered) { prov.render (L, R, rendered, s - rendered, provLevel); rendered = s; }
                // spår 9-16 (XL) spelar sin rolls sampling; tonhöjden räknas från spårets egen standardnot
                const int role = roleOf (e.track);
                prov.trigger (role, e.note - (36 + e.track) + (36 + role), e.vel);
            }
            uiHits[(size_t) e.track].fetch_add (1, std::memory_order_relaxed);
        }
    }

    // noter vars längd tar slut i det här blocket
    for (size_t i = 0; i < pending.size();)
    {
        if (pending[i].at < sampleClock + n)
        {
            midi.addEvent (juce::MidiMessage::noteOff (pending[i].channel, pending[i].note), (int) juce::jmax<int64_t> (0, pending[i].at - sampleClock));
            pending.erase (pending.begin() + (long) i);
        }
        else ++i;
    }

    if (provOn && rendered < n) prov.render (L, R, rendered, n - rendered, provLevel);
    if (provOn)
        for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
        {
            auto* d = buffer.getWritePointer (ch);
            for (int i = 0; i < n; ++i) d[i] = std::tanh (d[i]);
        }

    sampleClock += n;
    expectedPpq = end;
    wasRunning = running;
    if (! hostPlaying && spela) internalPpq = end;

    uiPpq.store (ppq);
    uiBpm.store (bpm);
    uiBarPpq.store (barPpq);
    uiPlaying.store (running);
    uiSong.store (engine.song.on);
}

void GlappProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    buffer.clear();
    for (auto& p : pending) midi.addEvent (juce::MidiMessage::noteOff (p.channel, p.note), 0);
    pending.clear();
    wasRunning = false;   // när bypass släpps börjar GLAPP om rent
}

// ---------------------------------------------------------------- tärning, presets, ångra
void GlappProcessor::setParam (const juce::String& id, float value)
{
    if (auto* p = apvts.getParameter (id))
        p->setValueNotifyingHost (p->convertTo0to1 (value));
}

void GlappProcessor::applyTrack (int t, const TrackGen& g)
{
    const auto& c = g.cfg;
    setParam (tid (t, "langd"), (float) c.length);
    setParam (tid (t, "takt"), (float) c.div);
    setParam (tid (t, "drag"), c.drag);
    setParam (tid (t, "trog"), c.inertia);
    setParam (tid (t, "jitter"), c.jitter);
    setParam (tid (t, "chans"), c.chance);
    setParam (tid (t, "gate"), c.gate);
    setParam (tid (t, "orbit"), (float) c.orbit);
    setParam (tid (t, "orbtakt"), (float) c.orbitBars);
    setParam (tid (t, "hand"), (float) c.event);
    setParam (tid (t, "handtakt"), (float) c.eventBars);
    setParam (tid (t, "ackord"), (float) c.chord);
    for (int i = 0; i < MAXS; ++i) pattern.set (t, i, g.steps[(size_t) i]);
}

void GlappProcessor::diceAll()
{
    pushUndo();
    Engine cur;
    readConfig (cur);
    const int style = juce::roundToInt (apvts.getRawParameterValue ("stil")->load());
    Rng r ((uint64_t) juce::Random::getSystemRandom().nextInt64());
    int perk1Len = cur.tr[RPerk1].length;
    for (int t = 0; t < NT; ++t)
    {
        const bool frozen = apvts.getRawParameterValue (tid (t, "frys"))->load() > 0.5f;
        if (frozen) { if (t == RPerk1) perk1Len = cur.tr[RPerk1].length; continue; }
        auto g = diceTrack (roleOf (t), style, r, cur.tr[(size_t) t], t == RPerk2 ? perk1Len : (t == RPerk1 ? cur.tr[RPerk2].length : 0));
        if (t == RPerk1) perk1Len = g.cfg.length;
        applyTrack (t, g);
    }
    auto gg = diceGlobal (style, r);
    setParam ("slap", gg.slap);
    setParam ("human", gg.human);
    setParam ("ilmode", (float) gg.ilMode);
    setParam ("tomrum", gg.tomrum);
    seed.store ((uint32_t) r.next());
    currentPreset.store (-1);
}

void GlappProcessor::diceLane (int t)
{
    pushUndo();
    Engine cur;
    readConfig (cur);
    const int style = juce::roundToInt (apvts.getRawParameterValue ("stil")->load());
    Rng r ((uint64_t) juce::Random::getSystemRandom().nextInt64());
    const int avoid = t == RPerk1 ? cur.tr[RPerk2].length : (t == RPerk2 ? cur.tr[RPerk1].length : 0);
    applyTrack (t, diceTrack (roleOf (t), style, r, cur.tr[(size_t) t], avoid));
    currentPreset.store (-1);
}

// RIFF: ett nytt riff i tonarten på ett spår (BAS ger basgång, ACKORD stötar, övriga en melodislinga).
// Spåret slås på I TONART så att riffet hörs i rätt tonart.
void GlappProcessor::riffLane (int t)
{
    pushUndo();
    Engine cur;
    readConfig (cur);
    const int style = juce::roundToInt (apvts.getRawParameterValue ("stil")->load());
    Rng r ((uint64_t) juce::Random::getSystemRandom().nextInt64());
    applyRiff (t, style, r, cur);
    setParam (tid (t, "iton"), 1.0f);
    currentPreset.store (-1);
}

// GLAPP: vanliga riff. GLAPP XL: längre riff med svar, slide och ibland arpeggio.
void GlappProcessor::applyRiff (int t, int style, Rng& r, const Engine& cur)
{
#if GLAPP_XL
    const auto g = riffTrackXL (roleOf (t), style, r, cur.tr[(size_t) t], cur.g.scale);
    applyTrack (t, g);
    setParam (tid (t, "arp"), (float) g.cfg.arp);
    setParam (tid (t, "slide"), g.cfg.slide);
#else
    applyTrack (t, riffTrack (roleOf (t), style, r, cur.tr[(size_t) t], cur.g.scale));
#endif
}

void GlappProcessor::riffAll()
{
    pushUndo();
    Engine cur;
    readConfig (cur);
    const int style = juce::roundToInt (apvts.getRawParameterValue ("stil")->load());
    Rng r ((uint64_t) juce::Random::getSystemRandom().nextInt64());
    for (int t = 0; t < NT; ++t)
    {
        if (apvts.getRawParameterValue (tid (t, "frys"))->load() > 0.5f) continue;
        if (! (roleOf (t) == RBas || roleOf (t) == RAckord || cur.tr[(size_t) t].inKey)) continue;
        applyRiff (t, style, r, cur);
    }
    currentPreset.store (-1);
}

void GlappProcessor::orbitEvolve()
{
    pushUndo();
    Engine cur;
    readConfig (cur);
    Rng r ((uint64_t) juce::Random::getSystemRandom().nextInt64());
    for (int t = 0; t < NT; ++t)
    {
        if (apvts.getRawParameterValue (tid (t, "frys"))->load() > 0.5f) continue;
        auto c = cur.tr[(size_t) t];
        diceOrbit (roleOf (t), r, c);
        setParam (tid (t, "orbit"), (float) c.orbit);
        setParam (tid (t, "orbtakt"), (float) c.orbitBars);
        setParam (tid (t, "hand"), (float) c.event);
        setParam (tid (t, "handtakt"), (float) c.eventBars);
    }
    currentPreset.store (-1);
}

void GlappProcessor::clearLane (int t)
{
    pushUndo();
    for (int i = 0; i < MAXS; ++i) pattern.set (t, i, {});
}

void GlappProcessor::loadPreset (int index)
{
    index = juce::jlimit (0, NUM_PRESETS - 1, index);
    pushUndo();
    Engine cur;
    readConfig (cur);
    Rng r (presetSeed (index));
    const int style = presetStyle (index);
    int perk1Len = 0;
    Rng rx (presetSeed (index) ^ 0x584C584Cull);   // XL: spår 9-16 har en egen slump, så spår 1-8 blir exakt som i GLAPP
    for (int t = 0; t < NT; ++t)
    {
        // frysta spår lämnas i fred även vid preset-byte
        const bool frozen = apvts.getRawParameterValue (tid (t, "frys"))->load() > 0.5f;
        auto g = diceTrack (roleOf (t), style, t < 8 ? r : rx, cur.tr[(size_t) t], t == RPerk2 ? perk1Len : 0);
        if (t == RPerk1) perk1Len = g.cfg.length;
        if (! frozen) applyTrack (t, g);
#if GLAPP_XL
        if (! frozen) setParam (tid (t, "eukl"), 0.0f);   // ett preset låter alltid som presetet
#endif
    }
    auto gg = diceGlobal (style, r);
    setParam ("stil", (float) style);
    setParam ("slap", gg.slap);
    setParam ("human", gg.human);
    setParam ("interlock", gg.interlock ? 1.0f : 0.0f);
    setParam ("ilmode", (float) gg.ilMode);
    setParam ("tomrum", gg.tomrum);
    // de hårda stilarna är kompletta paket: de väljer kit också (samma preset = samma kit, alltid)
    if (isHard (style))
    {
        static const int kitFor[4][5] = { { 0, 1, 4, 0, 2 }, { 1, 3, 4, 1, 0 }, { 5, 2, 3, 5, 2 }, { 2, 0, 5, 3, 2 } };
        setParam ("kit", (float) kitFor[style - SHammare][(index % PRESETS_PER_STYLE) % 5]);
    }
#if GLAPP_XL
    {
        // XL: låtmotor, följd och stök efter stilen, och riff med svar, slide och arpeggio på BAS, ACKORD, LEAD och STAB
        Rng rs (presetSeed (index) ^ 0x58534F4E47ull);
        const auto x = xlPreset (style, rs);
        setParam ("lmotor", 1.0f);
        setParam ("lform", (float) x.form);
        setParam ("energi", x.energy);
        setParam ("variation", x.variation);
        setParam ("glitch", x.glitch);
        setParam ("glitchlage", (float) x.glitchMode);
        setParam ("folj", (float) x.prog);
        setParam ("foljtakt", (float) x.progBars);
        Engine now;
        readConfig (now);
        for (int t = 0; t < NT; ++t)
        {
            const int ro = roleOf (t);
            if (ro != RBas && ro != RAckord) continue;
            if (apvts.getRawParameterValue (tid (t, "frys"))->load() > 0.5f) continue;
            applyRiff (t, style, rs, now);
            setParam (tid (t, "iton"), 1.0f);
        }
    }
#endif
    seed.store ((uint32_t) (presetSeed (index) & 0xffffffffu));
    currentPreset.store (index);
}

juce::String GlappProcessor::presetLabel() const
{
    const int p = currentPreset.load();
    return p >= 0 ? juce::String::fromUTF8 (presetName (p).c_str()) : juce::String::fromUTF8 ("EGET (tärnat)");
}

juce::ValueTree GlappProcessor::snapshot()
{
    auto tree = apvts.copyState();
    juce::ValueTree pt ("PATTERN");
    for (int t = 0; t < NT; ++t) pt.setProperty ("t" + juce::String (t), juce::String (pattern.trackToString (t)), nullptr);
    pt.setProperty ("seed", (int) seed.load(), nullptr);
    pt.setProperty ("preset", currentPreset.load(), nullptr);
    tree.removeChild (tree.getChildWithName ("PATTERN"), nullptr);
    tree.appendChild (pt, nullptr);
    return tree;
}

void GlappProcessor::restore (const juce::ValueTree& tree)
{
    if (! tree.isValid()) return;
    auto pt = tree.getChildWithName ("PATTERN");
    auto copy = tree.createCopy();
    copy.removeChild (copy.getChildWithName ("PATTERN"), nullptr);
    apvts.replaceState (copy);
    if (pt.isValid())
    {
        for (int t = 0; t < NT; ++t)
            pattern.trackFromString (t, pt.getProperty ("t" + juce::String (t)).toString().toStdString());
        seed.store ((uint32_t) (int) pt.getProperty ("seed", 1));
        currentPreset.store ((int) pt.getProperty ("preset", -1));
    }
}

void GlappProcessor::pushUndo()
{
    undoStack.push_back (snapshot());
    if (undoStack.size() > 40) undoStack.erase (undoStack.begin());
}

bool GlappProcessor::undo()
{
    if (undoStack.empty()) return false;
    auto t = undoStack.back();
    undoStack.pop_back();
    restore (t);
    return true;
}

void GlappProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = snapshot().createXml()) copyXmlToBinary (*xml, destData);
}

void GlappProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            restore (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* GlappProcessor::createEditor() { return new GlappEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new GlappProcessor(); }

#if GLAPP_XL
// TID: SLUMP ger de flesta 16-delar raka och några korta eller långa. Ettan i takten rörs inte.
void GlappProcessor::slumpaTid()
{
    auto& r = juce::Random::getSystemRandom();
    setParam ("tidsteg0", 0.5f);
    for (int i = 1; i < 16; ++i)
        setParam ("tidsteg" + juce::String (i), r.nextFloat() < 0.55f ? 0.5f : (r.nextBool() ? 0.2f + 0.2f * r.nextFloat() : 0.62f + 0.3f * r.nextFloat()));
    setParam ("tidpa", 1.0f);
}
void GlappProcessor::rakTid() { for (int i = 0; i < 16; ++i) setParam ("tidsteg" + juce::String (i), 0.5f); }
void GlappProcessor::krypHem()
{
    const double bp = std::max (0.25, uiBarPpq.load());
    krypFran.store ((int64_t) std::floor (uiPpq.load() / bp + 1e-9), std::memory_order_relaxed);
}
#endif
