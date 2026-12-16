#include "PluginEditor.h"

using namespace gl;
using namespace ArmColours;

namespace
{
juce::String U (const char* s) { return sprak::tr (juce::String::fromUTF8 (s)); }

void label (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& t, juce::Colour c = muted, float size = 9.5f,
            juce::Justification j = juce::Justification::centredLeft)
{
    g.setColour (c == muted ? mh::Form::ink3() : c);
    g.setFont (mh::Form::text (size + 0.5f, false, 0.1f));
    g.drawText (sprak::tr (t), r, j, false);
}

double stepMs (const Engine& e, int t) { return divPpq (e.tr[(size_t) t].div) * 60000.0 / std::max (20.0, e.bpm); }

// Var spelhuvudet står på ett spår, i steg (med decimaler), räknat inom mönstret.
double headPos (const Engine& e, int t, double ppq)
{
    const double sp = divPpq (e.tr[(size_t) t].div);
    const double pos = ppq / sp;
    const int64_t n = (int64_t) std::floor (pos);
    const int len = e.length (t);
    const int idx = e.stepIndex (t, n);
    return std::fmod ((double) idx + (pos - (double) n), (double) len);
}
} // namespace

// ---------------------------------------------------------------- loggan
class GlappLogo : public juce::Component
{
public:
    static constexpr const char* kName = GLAPP_XL ? "GLAPP XL" : "GLAPP";
    std::function<void()> onClick;
    void paint (juce::Graphics& g) override
    {
        // ordmärket: bara namnet, i Plex, med luft mellan bokstäverna. Inga ikoner.
        auto r = getLocalBounds();
        g.setColour (mh::Form::ink());
        g.setFont (mh::Form::text (30.0f, true, 0.22f));
        g.drawText (kName, r.removeFromTop (40), juce::Justification::centredLeft);
        g.setColour (mh::Form::ink3());
        g.setFont (mh::Form::text (9.5f, false, 0.2f));
        g.drawText ("MASKINHALLEN  /  PHUNKSHUNZ", r.removeFromTop (14), juce::Justification::centredLeft);
        // signalfärgen, en gång: en liten fyrkant efter namnet
        g.setColour (mh::Form::accent());
        const float wx = 6.0f + juce::GlyphArrangement::getStringWidth (mh::Form::text (30.0f, true, 0.22f), kName);
        g.fillRect (juce::Rectangle<float> (wx, 25.0f, 5.0f, 5.0f));
    }
    void mouseUp (const juce::MouseEvent&) override { if (onClick) onClick(); }
    void mouseEnter (const juce::MouseEvent&) override { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
};

// ---------------------------------------------------------------- stegrutnätet
// Klick = på/av. Dra upp/ner = velocity. Scrollhjul = tonhöjd. Shift-klick = spöknot.
class StepGrid : public juce::Component
{
public:
    StepGrid (GlappProcessor& p, int track) : proc (p), t (track) {}

    void setView (const Engine& e, double ppq, bool isPlaying)
    {
        len = e.length (t);
        stepDiv = e.tr[(size_t) t].div;
        lage = proc.ritaLage.load();
        playing = isPlaying;
        head = headPos (e, t, ppq);
        const double sm = stepMs (e, t);
        for (int i = 0; i < len; ++i) offs[(size_t) i] = (float) (e.staticOffsetMs (t, i) / sm);
        // EUKLID (XL 2): vad som faktiskt spelas, ovanpå mönstret
        eukl = e.tr[(size_t) t].eukl;
        for (int i = 0; i < len; ++i)
        {
            const auto own = proc.pattern.get (t, i);
            const auto eff = eukl != EuAv && e.pat != nullptr ? e.effStep (t, i) : own;
            euGen[(size_t) i] = eff.vel > 0 && own.vel <= 0;    // slaget kommer från EUKLID
            ghost[(size_t) i] = own.vel > 0 && eff.vel <= 0;    // mönstrets slag som EUKLID tar bort
            euVel[(size_t) i] = eff.vel;
        }
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        const auto col = ArmColours::lane (t);   // spårets egen färg
        const float cw = r.getWidth() / (float) len;
        const int cur = (int) std::floor (head);

        for (int i = 0; i < len; ++i)
        {
            auto c = juce::Rectangle<float> (r.getX() + i * cw, r.getY(), cw, r.getHeight()).reduced (1.0f, 4.0f);
            const bool beat = (i % 4) == 0;
            g.setColour (beat ? mh::Form::cell() : mh::Form::raised());
            g.fillRect (c);
            const auto st = proc.pattern.get (t, i);
            if (eukl != EuAv && euGen[(size_t) i])
            {
                // euklidiskt slag: ram i spårets färg och en prick, så att det syns att det inte är ritat
                const float h = c.getHeight() * (0.18f + 0.82f * (float) euVel[(size_t) i] / 127.0f);
                auto bar = c.withTop (c.getBottom() - h);
                g.setColour (col.withAlpha (0.28f));
                g.fillRect (bar);
                g.setColour (col.withAlpha (0.95f));
                g.drawRect (bar, 1.2f);
                g.fillEllipse (c.getCentreX() - 2.0f, c.getY() + 3.0f, 4.0f, 4.0f);
            }
            if (st.vel > 0 && eukl != EuAv && ghost[(size_t) i])
            {
                // mönstrets slag som EUKLID tystar: bara en svag skugga
                const float h = c.getHeight() * (0.18f + 0.82f * (float) st.vel / 127.0f);
                g.setColour (col.withAlpha (0.16f));
                g.fillRect (c.withTop (c.getBottom() - h));
            }
            else if (st.vel > 0)
            {
                const float h = c.getHeight() * (0.18f + 0.82f * (float) st.vel / 127.0f);
                auto bar = c.withTop (c.getBottom() - h);
                g.setColour (st.vel < 40 ? col.withAlpha (0.45f) : col.withAlpha (0.95f));
                g.fillRect (bar);
                // var noten faktiskt landar: en tunn linje förskjuten med släpet
                const float ox = c.getX() + juce::jlimit (0.0f, 1.0f, offs[(size_t) i]) * cw;
                g.setColour (mh::Form::ink());
                g.fillRect (juce::Rectangle<float> (ox, c.getY() - 3.0f, 1.5f, 3.0f));
                // UPPREPA: små streck där slagen landar inne i steget
                if (st.rep > 1)
                {
                    const double sp = divPpq (stepDiv);
                    g.setColour (mh::Form::accent());
                    for (int k = 0; k < st.rep; ++k)
                    {
                        const float fx = (float) juce::jlimit (0.0, 1.0, repOffset (st.gap, k, st.rep, sp) / sp);
                        g.fillRect (juce::Rectangle<float> (c.getX() + fx * (cw - 3.0f), c.getY(), 2.0f, 4.0f));
                    }
                }
                if (lage == 1 && st.rep > 1 && cw > 11.0f)
                {
                    g.setColour (mh::Form::bg());
                    g.setFont (mh::Form::mono (9.0f));
                    g.drawText ("x" + juce::String (st.rep), bar.toNearestInt(), juce::Justification::centredTop, false);
                }
                else if (lage == 2 && st.rep > 1 && cw > 11.0f)
                {
                    g.setColour (mh::Form::bg());
                    g.setFont (mh::Form::mono (cw > 30.0f ? 8.5f : 7.0f));
                    auto nm = U (gapNames()[(size_t) juce::jlimit (0, NGAP - 1, st.gap)].c_str());
                    if (cw < 30.0f) nm = nm.substring (0, nm.startsWith ("1/") ? 4 : 2);
                    g.drawText (nm, bar.toNearestInt(), juce::Justification::centredTop, false);
                }
                else if (st.pitch != 0 && cw > 11.0f)
                {
                    g.setColour (mh::Form::bg());
                    g.setFont (mh::Form::mono (8.5f));
                    g.drawText ((st.pitch > 0 ? "+" : "") + juce::String (st.pitch), bar.toNearestInt(), juce::Justification::centredBottom, false);
                }
            }
            if (playing && i == cur)
            {
                // spelhuvudet: orange slöja över rutan och en tydlig orange list under
                g.setColour (mh::Form::accent().withAlpha (0.28f));
                g.fillRect (c);
                g.setColour (mh::Form::accent());
                g.fillRect (juce::Rectangle<float> (c.getX(), c.getBottom() + 1.0f, c.getWidth(), 3.0f));
            }
        }
    }

    int cellAt (juce::Point<float> p) const
    {
        const float cw = (float) getWidth() / (float) len;
        return juce::jlimit (0, len - 1, (int) (p.x / cw));
    }

    // UPPREPA-läget: höjden i rutan = antal slag (botten 1, toppen 8)
    int repAtY (float y) const { return juce::jlimit (1, MAXREP, 1 + (int) ((1.0f - y / (float) juce::jmax (1, getHeight())) * (float) MAXREP)); }

    void mouseDown (const juce::MouseEvent& e) override
    {
        lage = proc.ritaLage.load();
        const int i = cellAt (e.position);
        auto st = proc.pattern.get (t, i);
        dragCell = -1;
        if (lage == 1 || lage == 2)
        {
            // UPPREPA / AVSTÅND: bara steg som är på. Högerklick = tillbaka till ett slag / STEG.
            if (st.vel <= 0) return;
            if (lage == 1) st.rep = e.mods.isPopupMenu() ? 1 : repAtY (e.position.y);
            else if (e.mods.isPopupMenu()) st.gap = GapSteg;
            else
            {
                st.gap = (st.gap + (e.mods.isShiftDown() ? NGAP - 1 : 1)) % NGAP;
                if (st.rep < 2) st.rep = 3;   // ett avstånd hörs först när steget upprepas
            }
            proc.setStep (t, i, st);
            dragCell = lage == 1 && ! e.mods.isPopupMenu() ? i : -1;
            proc.currentPreset.store (-1);
            repaint();
            return;
        }
        if (e.mods.isPopupMenu()) { st.vel = 0; st.pitch = 0; st.rep = 1; st.gap = GapSteg; }
        else if (e.mods.isShiftDown()) st.vel = 30;
        else st.vel = st.vel > 0 ? 0 : 100;
        proc.setStep (t, i, st);
        dragCell = i;
        dragStartVel = st.vel;
        proc.currentPreset.store (-1);
        repaint();
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (lage == 1)
        {
            // dra över flera steg: alla får samma antal slag
            const int i = cellAt (e.position);
            auto st = proc.pattern.get (t, i);
            if (dragCell < 0 || st.vel <= 0) return;
            st.rep = repAtY (e.position.y);
            proc.setStep (t, i, st);
            repaint();
            return;
        }
        if (lage == 2) return;
        if (dragCell < 0 || dragStartVel == 0) return;
        auto st = proc.pattern.get (t, dragCell);
        st.vel = juce::jlimit (1, 127, dragStartVel - e.getDistanceFromDragStartY());
        proc.setStep (t, dragCell, st);
        repaint();
    }

    void mouseUp (const juce::MouseEvent&) override { dragCell = -1; }

    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        const int i = cellAt (e.position);
        auto st = proc.pattern.get (t, i);
        if (st.vel == 0) return;
        const int d = w.deltaY > 0 ? 1 : -1;
        if (lage == 1) st.rep = juce::jlimit (1, MAXREP, st.rep + d);
        else if (lage == 2) { st.gap = (st.gap + d + NGAP) % NGAP; if (st.rep < 2) st.rep = 3; }
        else st.pitch = juce::jlimit (-24, 24, st.pitch + d);
        proc.setStep (t, i, st);
        repaint();
    }

private:
    GlappProcessor& proc;
    int t;
    int len = 16;
    int stepDiv = D16;
    int lage = 0;   // ritläge, läses från processorn
    int eukl = EuAv;
    std::array<bool, MAXS> euGen {}, ghost {};
    std::array<int, MAXS> euVel {};
    double head = 0.0;
    bool playing = false;
    std::array<float, MAXS> offs {};
    int dragCell = -1, dragStartVel = 0;
};

// ---------------------------------------------------------------- en spårrad
class LaneRow : public juce::Component
{
public:
    LaneRow (GlappProcessor& p, int track, std::function<void (int)> onSelect) : proc (p), t (track), grid (p, track), select (std::move (onSelect))
    {
        auto& s = proc.apvts;
        nameBtn.setButtonText (U (trackName (t)));
        nameBtn.setColour (juce::TextButton::textColourOffId, mh::Form::ink());
        nameBtn.setTooltip (U ("Visa ") + U (trackName (t)) + U (" i verkstaden"));
        nameBtn.onClick = [this] { select (t); };
        addAndMakeVisible (nameBtn);
        addAndMakeVisible (grid);

        langd.attach (s, tid (t, "langd"), U ("LÄNGD"));
        drag.attach (s, tid (t, "drag"), "DRAG");
        trog.attach (s, tid (t, "trog"), U ("TRÖGHET"));
        jitter.attach (s, tid (t, "jitter"), "JITTER");
        for (auto* k : { &langd, &drag, &trog, &jitter }) { k->setAccent (ArmColours::lane (t)); addAndMakeVisible (*k); }
        langd.slider.setTooltip (U ("Antal steg. Udda längder (11, 13, 15, 17, 23) driver mot varandra i all evighet."));
        drag.slider.setTooltip (U ("Hur sent spåret slår, i millisekunder. Rimmet trivs runt 14–32 ms."));
        trog.slider.setTooltip (U ("Tröghet: slag tätt efter varandra halkar allt senare, som på en oljefläck."));
        jitter.slider.setTooltip (U ("Liten mänsklig slump i tid."));

        frys.attach (s, tid (t, "frys"));
        frys.setColour (juce::TextButton::buttonOnColourId, concrete);
        frys.setTooltip (U ("Lås spåret. DICE, ORBIT EVOLVE och presets lämnar det i fred."));
        tyst.attach (s, tid (t, "tyst"));
        tyst.setTooltip (U ("Tysta spåret."));
        addAndMakeVisible (frys);
        addAndMakeVisible (tyst);

        dice.accent = ArmColours::lane (t);
        dice.setTooltip (U ("Slumpa ") + U (trackName (t)) + U (" med reglerna för vald STIL."));
        dice.onClick = [this] { proc.diceLane (t); };
        addAndMakeVisible (dice);
    }

    void setView (const Engine& e, double ppq, bool playing, int hits)
    {
        grid.setView (e, ppq, playing);
        if (hits != lastHits) { flash = 1.0f; lastHits = hits; }
        else flash *= 0.8f;
        repaint (ledArea);
    }

    void setSelected (bool b) { if (sel != b) { sel = b; repaint(); } }

    void resized() override
    {
        auto r = getLocalBounds().reduced (6, 4);
        ledArea = r.removeFromLeft (8).withSizeKeepingCentre (6, 6);
        r.removeFromLeft (4);
        nameBtn.setBounds (r.removeFromLeft (70).reduced (0, 12));
        r.removeFromLeft (8);
        dice.setBounds (r.removeFromRight (26).withSizeKeepingCentre (22, 22));
        r.removeFromRight (6);
        auto tb = r.removeFromRight (46);
        frys.setBounds (tb.removeFromTop (tb.getHeight() / 2).reduced (0, 2));
        tyst.setBounds (tb.reduced (0, 2));
        r.removeFromRight (6);
        for (auto* k : { &jitter, &trog, &drag, &langd }) k->setBounds (r.removeFromRight (46));
        r.removeFromRight (8);
        grid.setBounds (r);
    }

    void paint (juce::Graphics& g) override
    {
        // formspråket: ingen ruta. En hårlinje under, och det valda spåret får en tunn signalrand till vänster.
        auto b = getLocalBounds();
        if (sel) { g.setColour (mh::Form::panel().brighter (0.03f)); g.fillRect (b); g.setColour (mh::Form::accent()); g.fillRect (b.withWidth (2)); }
        g.setColour (mh::Form::hair());
        g.fillRect (b.withTop (b.getBottom() - 1));
        g.setColour (flash > 0.05f ? mh::Form::accent().withAlpha (0.25f + 0.75f * flash) : mh::Form::hair2());
        g.fillEllipse (ledArea.toFloat().reduced (1.0f));
    }

    void mouseDown (const juce::MouseEvent&) override { select (t); }

private:
    GlappProcessor& proc;
    int t;
    StepGrid grid;
    std::function<void (int)> select;
    juce::TextButton nameBtn;
    MiniKnob langd, drag, trog, jitter;
    ParamToggle frys { "FRYS" }, tyst { "TYST" };
    DiceButton dice;
    juce::Rectangle<int> ledArea;
    float flash = 0.0f;
    int lastHits = 0;
    bool sel = false;
};

// ---------------------------------------------------------------- urverket
// Åtta ringar, kicken innerst. Varje träff är en prick på sin ring, förskjuten med
// släpet. Spelhuvudena snurrar i olika hastighet, så du ser hur spåren glider isär.
class Urverket : public juce::Component
{
public:
    explicit Urverket (GlappProcessor& p) : proc (p) {}

    void setView (const Engine& e, double ppq, bool isPlaying)
    {
        playing = isPlaying;
        for (int t = 0; t < NT; ++t)
        {
            auto& r = rings[(size_t) t];
            r.len = e.length (t);
            r.mute = e.tr[(size_t) t].mute;
            r.head = headPos (e, t, ppq);
            const double sm = stepMs (e, t);
            for (int i = 0; i < r.len; ++i)
            {
                r.vel[(size_t) i] = proc.pattern.get (t, i).vel;
                r.off[(size_t) i] = (float) juce::jlimit (0.0, 1.0, e.staticOffsetMs (t, i) / sm);
            }
        }
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        auto area = getLocalBounds().toFloat();
        const float size = std::min (area.getWidth(), area.getHeight()) - 8.0f;
        auto c = area.getCentre();
        const float rMax = size * 0.5f, rMin = size * 0.12f;
        const float tw = juce::MathConstants<float>::twoPi;


        for (int t = 0; t < NT; ++t)
        {
            const auto& r = rings[(size_t) t];
            const float rad = rMin + (rMax - rMin) * ((float) t + 0.5f) / (float) NT;
            const auto col = ArmColours::lane (t).withMultipliedAlpha (r.mute ? 0.25f : 1.0f);
            g.setColour (mh::Form::hair());
            g.drawEllipse (c.x - rad, c.y - rad, rad * 2, rad * 2, 1.0f);
            for (int i = 0; i < r.len; ++i)
            {
                const float a = tw * (float) i / (float) r.len - juce::MathConstants<float>::halfPi;
                const juce::Point<float> tick (c.x + std::cos (a) * rad, c.y + std::sin (a) * rad);
                g.setColour (mh::Form::hair2());
                g.fillEllipse (tick.x - 0.8f, tick.y - 0.8f, 1.6f, 1.6f);
                const int v = r.vel[(size_t) i];
                if (v <= 0) continue;
                const float aa = tw * ((float) i + r.off[(size_t) i]) / (float) r.len - juce::MathConstants<float>::halfPi;
                const float d = 2.5f + 3.0f * (float) v / 127.0f;
                g.setColour (col.withAlpha (v < 40 ? 0.5f : 0.95f));
                g.fillEllipse (c.x + std::cos (aa) * rad - d * 0.5f, c.y + std::sin (aa) * rad - d * 0.5f, d, d);
            }
            if (playing)
            {
                const float ah = tw * (float) (r.head / r.len) - juce::MathConstants<float>::halfPi;
                g.setColour (mh::Form::accent().withAlpha (0.7f));
                g.drawLine (c.x + std::cos (ah) * (rad - 3), c.y + std::sin (ah) * (rad - 3),
                            c.x + std::cos (ah) * (rad + 3), c.y + std::sin (ah) * (rad + 3), 1.5f);
            }
        }
        g.setColour (mh::Form::accent());
        g.fillEllipse (c.x - 2.5f, c.y - 2.5f, 5.0f, 5.0f);
    }

private:
    GlappProcessor& proc;
    struct Ring { int len = 16; bool mute = false; double head = 0.0; std::array<int, MAXS> vel {}; std::array<float, MAXS> off {}; };
    std::array<Ring, NT> rings;
    bool playing = false;
};

// ---------------------------------------------------------------- huvudfönstret
GlappPanel::GlappPanel (GlappProcessor& p) : proc (p)
{
    setLookAndFeel (&lnf);
    juce::LookAndFeel::setDefaultLookAndFeel (&lnf);   // all text (även tooltips och menyer) får Plex
    auto& s = proc.apvts;

    auto* lg = new GlappLogo();
    lg->onClick = [this] { about.setVisible (true); about.toFront (false); };
    logo.reset (lg);
    addAndMakeVisible (*logo);

    prevBtn.onClick = [this] { const int c = proc.currentPreset.load(); proc.loadPreset (c <= 0 ? NUM_PRESETS - 1 : c - 1); };
    nextBtn.onClick = [this] { const int c = proc.currentPreset.load(); proc.loadPreset (c < 0 || c >= NUM_PRESETS - 1 ? 0 : c + 1); };
    presetBtn.onClick = [this] { showPresetMenu(); };
    presetBtn.setTooltip (U ("350 presets i sju stilar. Frysta spår lämnas i fred."));
    for (auto* b : { &prevBtn, &nextBtn, &presetBtn }) addAndMakeVisible (*b);

    stil.attach (s, "stil");
    stil.setTooltip (U ("Stilen styr tärningens regler: hur sent, hur glest, vilka längder."));
    addAndMakeVisible (stil);

    diceAllBtn.setColour (juce::TextButton::buttonColourId, sodiumDk);
    diceAllBtn.setColour (juce::TextButton::textColourOffId, text);
    diceAllBtn.setTooltip (U ("Nytt groove på alla spår som inte är frysta. Slumpen följer stilens regler, aldrig kaos."));
    diceAllBtn.onClick = [this] { proc.diceAll(); };
    bigDice.setTooltip (diceAllBtn.getTooltip());
    bigDice.onClick = [this] { proc.diceAll(); };
    orbitBtn.setTooltip (U ("Nya rörelser över tid (ORBIT och HÄNDELSER), samma mönster."));
    orbitBtn.onClick = [this] { proc.orbitEvolve(); };
    undoBtn.setTooltip (U ("Tillbaka till hur det var innan senaste tärning eller preset."));
    undoBtn.onClick = [this] { proc.undo(); };
    for (auto* b : { &diceAllBtn, &orbitBtn, &undoBtn }) addAndMakeVisible (*b);
    addAndMakeVisible (bigDice);

    spela.attach (s, "spela");
    spela.setTooltip (U ("Egen klocka när DAW:en står still. Spelar DAW:en följer GLAPP den."));
    prov.attach (s, "prov");
    prov.setTooltip (U ("Inbyggda provljud så att du hör GLAPP direkt. Stäng av när BETONG tar över."));
    prov.setColour (juce::TextButton::buttonOnColourId, cold);
    tempo.attach (s, "tempo", "TEMPO");
    for (auto* c : std::initializer_list<juce::Component*> { &spela, &prov, &tempo }) addAndMakeVisible (*c);

    for (int t = 0; t < NT; ++t)
    {
        lanes.push_back (std::make_unique<LaneRow> (proc, t, [this] (int i) { selectLane (i); }));
        addAndMakeVisible (*lanes.back());
    }

    urverk = std::make_unique<Urverket> (proc);
    addAndMakeVisible (*urverk);

    slap.attach (s, "slap", U ("SLÄP"));
    slap.slider.setTooltip (U ("Skalar allt släp på alla spår. 0 % = rakt, 200 % = riktigt fullt."));
    human.attach (s, "human", "HUMAN");
    human.slider.setTooltip (U ("Skalar all jitter."));
    tomrum.attach (s, "tomrum", "TOMRUM");
    tomrum.slider.setTooltip (U ("Groovet byggs av det som inte spelas. Stryker slag: hat och klick först, spöknoter före huvudslag, kicken aldrig. Samma slag försvinner alltid på samma ställe."));
    provNiva.attach (s, "provniva", U ("NIVÅ"));
    provNiva.slider.setTooltip (U ("Hur högt GLAPP spelar sina egna samplingar."));
    kit.attach (s, "kit");
    kit.setTooltip (U ("Sex tunga, mörka kit. De hårda presetsen väljer kit själva."));
    muller.attach (s, "muller", "MULLER");
    muller.slider.setTooltip (U ("Kicken genom ett mörkt betongrum, bara basen kvar och duckad av kicken: mullret under hård techno."));
    tryck.attach (s, "tryck", "TRYCK");
    tryck.slider.setTooltip (U ("Kicken klipps hårt, allt annat parallellkomprimeras och mättas. Mer = fläskigare och tätare."));
    morker.attach (s, "morker", U ("MÖRKER"));
    morker.slider.setTooltip (U ("Allt utom kicken tappar sin gnistrande diskant."));
    tonart.attach (s, "tonart");
    tonart.setTooltip (U ("Tonart för spår som är I TONART (BAS och ACKORD från start). NOT = varje spår spelar sin egen NOT som förut."));
    skala.attach (s, "skala");
    skala.setTooltip (U ("Skala: tonerna fästs i skalan, så att inget kan låta fel. FRI = halvtonerna som de står."));
    for (auto* c : std::initializer_list<juce::Component*> { &kit, &muller, &tryck, &morker, &tonart, &skala }) addAndMakeVisible (*c);
    folj.attach (s, "foljtempo");
    folj.setTooltip (U ("Släppet är inställt för 122 BPM och följer med tempot, så att känslan blir densamma."));
    interlock.attach (s, "interlock");
    interlock.setTooltip (U ("Två spår får aldrig slå exakt samtidigt. Spåret längre upp vinner, kicken vinner alltid."));
    ilMode.attach (s, "ilmode");
    ilMode.setTooltip (U ("Vad som händer med förloraren: SPÖKE = svag spöknot, FLYTTA = en sen 32-del, TYST = tas bort."));
    navBtn.attach (s, "nav");
    motorBtn.attach (s, "motor");
    motorBtn.setTooltip (U ("MOTOR: följ motorn i BETONG (kräver NAV). Glest i introt och breaket, tätare i uppbyggnaden och fullt i droppet. Kicken rörs aldrig."));
    navBtn.setTooltip (U ("NAV: lyssna på BETONG. Alla spår svänger med BETONGs swing och släp, och INTERLOCK viker undan för BETONGs kick. Slå på NAV i BETONG också. Grön prick = GLAPP hör BETONG."));
    for (auto* c : std::initializer_list<juce::Component*> { &slap, &human, &tomrum, &provNiva, &folj, &interlock, &ilMode, &navBtn, &motorBtn }) addAndMakeVisible (*c);

    rensa.setTooltip (U ("Töm mönstret på valt spår."));
    rensa.onClick = [this] { proc.clearLane (selected); };
    riffBtn.setColour (juce::TextButton::buttonColourId, sodiumDk);
    riffBtn.setColour (juce::TextButton::textColourOffId, text);
    riffBtn.setTooltip (U ("Nytt riff i tonarten på valt spår: basgång på BAS, stötar på ACKORD, melodislinga på övriga. Skift-klick = riff på BAS, ACKORD och alla spår i tonart."));
    riffBtn.onClick = [this] { if (juce::ModifierKeys::currentModifiers.isShiftDown()) proc.riffAll(); else proc.riffLane (selected); };
    iton.setTooltip (U ("Spåret följer TONART och SKALA. Slå på för att spela melodier på vilket spår som helst."));
    for (auto* c : std::initializer_list<juce::Component*> { &takt, &orbit, &orbTakt, &hand, &handTakt, &ackord, &note, &kanal, &niva, &chans, &gate, &rensa, &riffBtn, &iton })
        addAndMakeVisible (*c);

#if GLAPP_XL
    songBtn.attach (s, "lmotor");
    songBtn.setColour (juce::TextButton::buttonOnColourId, sodiumDk);
    songBtn.setTooltip (U ("LÅTMOTOR: GLAPP XL bygger hela låten själv. Intro, uppbyggnad, dropp, break, lyft med virvelrulle och utro. Spår kommer in och går ut på 4-taktsgränser, så att det låter som en låt och inte som misstag. Följer låtens position i Bitwig: takt 1 = introts början."));
    formBox.attach (s, "lform");
    formBox.setTooltip (U ("Låtens form. KLUBB 128 = full klubblåt, KORT 64 = snabb skiss, HYPNOS 96 = långa uppbyggnader och långt dropp, MARATON = rullar i evighet utan intro och utro."));
    energi.attach (s, "energi", "ENERGI");
    energi.slider.setTooltip (U ("Hur fullt droppet blir: hur många av lagren (färgspår och spår 9–16) som är med."));
    variation.attach (s, "variation", "VARIATION");
    variation.slider.setTooltip (U ("Hur ofta lagren byts ut. Var åttonde takt kan ett färgspår gå ut och ett annat komma in, och varje varv väljer nya."));
    kanalPer.attach (s, "kanalper");
    kanalPer.setTooltip (U ("Spår 1–16 skickar på MIDI-kanal 1–16. Då kan ett GLAPP XL styra flera maskiner samtidigt: lägg en Note Receiver per maskin i Bitwig och välj kanal."));
    for (auto* k : { &energi, &variation }) k->setAccent (sodium);
    bankA.onClick = [this] { setBank (0); };
    bankB.onClick = [this] { setBank (1); };
    bankA.setTooltip (U ("Visa spår 1–8 (grunden)."));
    bankB.setTooltip (U ("Visa spår 9–16 (XL-lagren: öppen hat, clap, perk 3, perk 4, tom, klick 2, lead, stab)."));
    for (auto* c : std::initializer_list<juce::Component*> { &songBtn, &formBox, &energi, &variation, &kanalPer, &bankA, &bankB }) addAndMakeVisible (*c);
    // SHUFFLE (XL 2)
    shufBox.attach (s, "shuffle");
    shufBox.setTooltip (U ("SHUFFLE: egna tajmingkurvor för hela GLAPP, aldrig på kicken. PUMP = klassisk 16-delsswing, GUNG = 8-delsswing, HALTA = sista 16-delen hänger, TRIOL = dras mot trioler, GROV = grovt rutnät som en gammal sampler, BAKÅT = 2 och 4 ligger bakåt, ANDAS = swingen andas över fyra takter."));
    shufKnob.attach (s, "shufmangd", "SHUFFLE");
    shufKnob.slider.setTooltip (U ("Hur mycket shuffle: 50 % = rakt, 75 % = maximalt."));
    shufKnob.setAccent (sodium);
    for (auto* c : std::initializer_list<juce::Component*> { &shufBox, &shufKnob }) addAndMakeVisible (*c);

    foljBox.attach (s, "folj");
    foljBox.setTooltip (U ("Ackordföljd för alla spår I TONART (BAS, ACKORD, LEAD, STAB och de du slår på). Mörka mollföljder i skalsteg, så att inget kan låta fel."));
    foljTakt.attach (s, "foljtakt");
    foljTakt.setTooltip (U ("Hur många takter varje ackord ligger."));
    glitchKnob.attach (s, "glitch", "GLITCH");
    glitchKnob.slider.setTooltip (U ("Hur ofta stöket slår till. Det hamnar bara på sista slaget i frasen: sällan efter 4 takter, ofta efter 8 och nästan alltid efter 16. Med låtmotorn alltid i slutet av breaket."));
    glitchLage.attach (s, "glitchlage");
    glitchLage.setTooltip (U ("Vilket stök. BLANDAT väljer själv varje gång. STUTTER hackar slaget i 64-delar, ROLL rullar hatten, BAKLÄNGES växer från svagt till starkt, FILL är en trumfill, HÅL tystar allt utom kicken och NEDVÄXLING drar ner melodierna."));
    glitchKnob.setAccent (sodium);
    for (auto* c : std::initializer_list<juce::Component*> { &foljBox, &foljTakt, &arpBox, &slideKnob, &glitchKnob, &glitchLage }) addAndMakeVisible (*c);

    // RITA (XL 2): vad musen gör i stegen
    {
        juce::TextButton* rb[] = { &ritaSlag, &ritaUpp, &ritaAvst };
        for (int i = 0; i < 3; ++i)
        {
            rb[i]->setClickingTogglesState (true);
            rb[i]->setRadioGroupId (4711);
            rb[i]->setColour (juce::TextButton::buttonOnColourId, sodiumDk);
            rb[i]->setToggleState (proc.ritaLage.load() == i, juce::dontSendNotification);
            rb[i]->onClick = [this, i] { proc.ritaLage.store (i); repaint(); };
            addAndMakeVisible (*rb[i]);
        }
        ritaSlag.setButtonText (U ("SLAG"));
        ritaUpp.setButtonText (U ("UPPREPA"));
        ritaAvst.setButtonText (U ("AVSTÅND"));
        ritaSlag.setTooltip (U ("SLAG: rita stegen som vanligt. Klick = på/av, dra = velocity, scroll = tonhöjd."));
        ritaUpp.setTooltip (U ("UPPREPA: varje steg kan slå 1–8 gånger. Klicka högt i rutan för många slag, lågt för få. Dra över flera steg. Scroll = ett slag mer eller mindre. Högerklick = ett slag igen."));
        ritaAvst.setTooltip (U ("AVSTÅND: hur glappet mellan slagen ser ut. Klick = nästa, skift-klick = förra, högerklick = STEG. STEG delar steget jämnt, 1/64 till 1/16 är fasta avstånd, GLAPP saktar in som en studs och RUSA tätnar mot slutet."));
    }

    tidRemsa = std::make_unique<TidRemsa> (proc);
    tidRemsa->setTooltip (U ("TID: dra staplarna upp för en längre 16-del, ner för en kortare. Takten håller ändå sin längd, bara gunget inuti ändras. Dubbelklick = rak."));
    tidPaBtn.attach (s, "tidpa");
    tidPaBtn.setColour (juce::TextButton::buttonOnColourId, sodiumDk);
    tidPaBtn.setTooltip (U ("TID PÅ/AV: av = alla 16-delar lika långa."));
    tidSlump.setTooltip (U ("SLUMP: de flesta 16-delar raka, några korta eller långa. Ettan i takten rörs aldrig."));
    tidSlump.onClick = [this] { proc.slumpaTid(); tidRemsa->repaint(); };
    tidRak.setTooltip (U ("RAKT: alla 16-delar lika långa igen."));
    tidRak.onClick = [this] { proc.rakTid(); tidRemsa->repaint(); };
    krypKnob.attach (s, "kryp", "KRYP");
    krypKnob.setAccent (cold);
    krypKnob.slider.setTooltip (U ("KRYP: TID och spårens timing kryper långsamt över takterna, som slitna potentiometrar. Aldrig kicken. HEM börjar om från noll."));
    krypHem.setTooltip (U ("HEM: allt som krupit går tillbaka och börjar krypa om från den här takten."));
    krypHem.onClick = [this] { proc.krypHem(); };
    for (auto* c : std::initializer_list<juce::Component*> { tidRemsa.get(), &tidPaBtn, &tidSlump, &tidRak, &krypKnob, &krypHem }) addAndMakeVisible (*c);
    for (auto* c : std::initializer_list<juce::Component*> { &euklBox, &euSlagKnob, &euRotKnob }) addAndMakeVisible (*c);
#endif

    addChildComponent (about);
    selectLane (selected);
#if GLAPP_XL
    setBank (0);
#endif

    setSize (kGlappW, kGlappH);
    startTimerHz (30);
}

GlappPanel::~GlappPanel()
{
    stopTimer();
    juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}

void GlappPanel::selectLane (int t)
{
    selected = t;
    auto& s = proc.apvts;
    takt.attach (s, tid (t, "takt"));
    orbit.attach (s, tid (t, "orbit"));
    orbTakt.attach (s, tid (t, "orbtakt"));
    hand.attach (s, tid (t, "hand"));
    handTakt.attach (s, tid (t, "handtakt"));
    ackord.attach (s, tid (t, "ackord"));
    note.attach (s, tid (t, "not"), "NOT");
    kanal.attach (s, tid (t, "kanal"), "KANAL");
    niva.attach (s, tid (t, "niva"), U ("NIVÅ"));
    chans.attach (s, tid (t, "chans"), "CHANS");
    gate.attach (s, tid (t, "gate"), U ("NOTLÄNGD"));
    iton.attach (s, tid (t, "iton"));
#if GLAPP_XL
    arpBox.attach (s, tid (t, "arp"));
    arpBox.setTooltip (U ("Arpeggio: ackordets toner en i taget i stället för alla samtidigt. Sätt ett ACKORD på spåret först."));
    slideKnob.attach (s, tid (t, "slide"), "SLIDE");
    slideKnob.slider.setTooltip (U ("Chans att noten glider in i nästa: noten hänger kvar över nästa slag. SYRA, GRUND och andra 303-maskiner glider då, precis som en acidbas."));
    slideKnob.setAccent (ArmColours::lane (t));
    euklBox.attach (s, tid (t, "eukl"));
    euklBox.setTooltip (U ("EUKLID: slagen sprids så jämnt det går över spårets längd. ERSÄTT = bara de euklidiska slagen, PLUS = ditt mönster och de euklidiska, MASK = bara de slag i ditt mönster som också är euklidiska. Ram och prick = slag från EUKLID."));
    euSlagKnob.attach (s, tid (t, "euslag"), "SLAG");
    euSlagKnob.slider.setTooltip (U ("Hur många slag EUKLID sprider ut över spårets längd."));
    euRotKnob.attach (s, tid (t, "eurot"), "ROTERA");
    euRotKnob.slider.setTooltip (U ("Vrider de euklidiska slagen ett steg i taget. Automatisera för mönster som vandrar."));
    for (auto* k : { &euSlagKnob, &euRotKnob }) k->setAccent (ArmColours::lane (t));
    repaint (tidArea);
#endif
    takt.setTooltip (U ("Stegets längd. Trioler (T) skaver mot raka spår."));
    orbit.setTooltip (U ("Rörelse över tid. STEG +/− vrider mönstret ett steg, GLID låter släppet andas fram och tillbaka."));
    orbTakt.setTooltip (U ("Hur ofta orbit flyttar, i takter."));
    hand.setTooltip (U ("Vad som händer på sista slaget i frasen: TYST, HICKA (kastas sent), RATCHET (trippelslag), HOPP (slaget hoppas över) eller STUDS (en skiftnyckel som studsar nerför en trappa: fem slag, allt tätare och svagare)."));
    handTakt.setTooltip (U ("Frasens längd i takter. Händelsen sker i sista takten."));
    ackord.setTooltip (U ("Spela flera toner per träff. Bäst på ACKORD-spåret till en synt."));
    for (auto* k : { &note, &kanal, &niva, &chans, &gate }) k->setAccent (ArmColours::lane (t));
    for (int i = 0; i < (int) lanes.size(); ++i) lanes[(size_t) i]->setSelected (i == t);
    repaint (shopArea);
}

void GlappPanel::showPresetMenu()
{
    juce::PopupMenu m;
    const int cur = proc.currentPreset.load();
    for (int s = 0; s < NSTYLES; ++s)
    {
        juce::PopupMenu sub;
        const int a = s * PRESETS_PER_STYLE, b = a + PRESETS_PER_STYLE;
        for (int i = a; i < b; ++i)
            sub.addItem (i + 1, U (presetName (i).c_str()), true, i == cur);
        m.addSubMenu (U (styleNames()[(size_t) s].c_str()), sub, true, nullptr, cur >= a && cur < b);
    }
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&presetBtn),
                     [this] (int r) { if (r > 0) proc.loadPreset (r - 1); });
}

void GlappPanel::timerCallback()
{
    if (const int ns = proc.navStatus.load(); ns != navShown) { navShown = ns; repaint (grooveArea); }
#if GLAPP_XL
    if (tidRemsa != nullptr && proc.uiPlaying.load()) tidRemsa->repaint();
#endif
    proc.readConfig (view);
    view.bpm = proc.uiBpm.load();
    view.barPpq = proc.uiBarPpq.load();
    const double ppq = proc.uiPpq.load();
    const bool playing = proc.uiPlaying.load();
    for (int t = 0; t < NT; ++t)
        lanes[(size_t) t]->setView (view, ppq, playing, proc.uiHits[(size_t) t].load());
    urverk->setView (view, ppq, playing);
#if GLAPP_XL
    viewPpq = ppq;
    viewPlaying = playing;
    repaint (songArea);
#endif

    const auto lbl = proc.presetLabel();
    if (presetBtn.getButtonText() != lbl) presetBtn.setButtonText (lbl);
    undoBtn.setEnabled (proc.canUndo());
}

void GlappPanel::paint (juce::Graphics& g)
{
    g.fillAll (ground);

    // hårlinje under toppraden, i stället för varningsranden
    g.setColour (mh::Form::hair());
    g.fillRect (0, topArea.getBottom(), getWidth(), 1);

    drawPanel (g, urArea, "URVERKET", U ("hur spåren glider isär"));
    drawPanel (g, grooveArea, "GROOVE");
    if (navShown > 0)
    {
        g.setColour (navShown == 2 ? juce::Colour (0xff5fd36a) : juce::Colour (0xff7a6a3a));
        g.fillEllipse ((float) navBtn.getX() - 12.f, (float) navBtn.getBounds().getCentreY() - 3.5f, 7.f, 7.f);
    }
    drawPanel (g, ljudArea, "LJUD", U ("tunga samplingar"));
    label (g, { kit.getX(), kit.getY() - 13, 110, 12 }, "KIT");
    label (g, { tonart.getX(), tonart.getY() - 13, 58, 12 }, U ("TONART"));
    label (g, { skala.getX(), skala.getY() - 13, 94, 12 }, U ("SKALA"));
    {
        const int rl = proc.ritaLage.load();
        const char* hint = rl == 1 ? "UPPREPA: klick högt = många slag, lågt = få · dra över steg · scroll = ±1 · högerklick = ett slag"
                         : rl == 2 ? "AVSTÅND: klick = nästa · skift-klick = förra · scroll = byt · högerklick = STEG"
                                   : "klick = på/av · dra = velocity · scroll = tonhöjd · shift = spöknot · högerklick = rensa steg";
        drawPanel (g, shopArea, U ("VERKSTAD  ·  ") + U (trackName (selected)), U (hint));
    }

    label (g, { stil.getX(), stil.getY() - 13, 120, 12 }, "STIL");
    label (g, { presetBtn.getX(), presetBtn.getY() - 13, 120, 12 }, "PRESET");
    for (auto* c : std::initializer_list<juce::Component*> { &takt, &orbit, &orbTakt, &hand, &handTakt, &ackord })
    {
        static const char* names[] = { "TAKT", "ORBIT", "ORBIT VAR (TAKTER)", "HÄNDELSE", "FRAS (TAKTER)", "ACKORD" };
        const int i = (int) (c == &takt ? 0 : c == &orbit ? 1 : c == &orbTakt ? 2 : c == &hand ? 3 : c == &handTakt ? 4 : 5);
        label (g, { c->getX(), c->getY() - 13, c->getWidth() + 40, 12 }, U (names[i]));
    }
    label (g, { ilMode.getX(), ilMode.getY() - 13, 140, 12 }, U ("INTERLOCK LÄGE"));
#if GLAPP_XL
    paintTimeline (g);
    g.setColour (mh::Form::hair());
    g.fillRect (riffArea.withHeight (1));
    label (g, { foljBox.getX(), foljBox.getY() - 12, 120, 11 }, U ("FÖLJD"));
    label (g, { foljTakt.getX(), foljTakt.getY() - 12, 80, 11 }, U ("TAKTER"));
    label (g, { arpBox.getX(), arpBox.getY() - 12, 140, 11 }, "ARP  ·  " + U (trackName (selected)));
    label (g, { glitchLage.getX(), glitchLage.getY() - 12, 120, 11 }, U ("GLITCH LÄGE"));
    label (g, { ritaSlag.getX(), ritaSlag.getY() - 12, 160, 11 }, U ("RITA I STEGEN"));
    label (g, { euklBox.getX(), euklBox.getY() - 12, 160, 11 }, U ("EUKLID") + "  ·  " + U (trackName (selected)));
    g.setColour (mh::Form::hair());
    g.fillRect (tidArea.withHeight (1));
#endif
}

#if GLAPP_XL
void GlappPanel::setBank (int b)
{
    bank = juce::jlimit (0, 1, b);
    for (int t = 0; t < NT; ++t) lanes[(size_t) t]->setVisible (t / 8 == bank);
    bankA.setToggleState (bank == 0, juce::dontSendNotification);
    bankB.setToggleState (bank == 1, juce::dontSendNotification);
    selectLane (bank * 8 + (selected % 8));
    resized();
}

// Låtens tidslinje: delarna i formen, var vi är nu och vilket varv.
void GlappPanel::paintTimeline (juce::Graphics& g)
{
    g.setColour (mh::Form::hair());
    g.fillRect (songArea.withHeight (1));
    auto r = timeArea.toFloat();
    if (r.getWidth() < 20.0f) return;
    const auto& e = view;
    const int f = juce::jlimit (0, Engine::numForms() - 1, e.song.form);
    const auto F = Engine::form (f);
    const int total = Engine::formBars (f);
    const bool on = e.song.on;
    static const juce::uint32 fasCol[] = { 0xff3a4148, 0xff5a4a32, 0xffc8641a, 0xff2f4f57, 0xff8a6a24, 0xff3a4148 };
    float x = r.getX();
    for (int i = 0; i < F.n; ++i)
    {
        const float w = r.getWidth() * (float) F.d[i].bars / (float) total;
        auto seg = juce::Rectangle<float> (x, r.getY(), w, r.getHeight()).reduced (1.0f, 0.0f);
        g.setColour (juce::Colour (fasCol[F.d[i].fas]).withMultipliedAlpha (on ? 1.0f : 0.35f));
        g.fillRect (seg);
        g.setColour (on ? mh::Form::ink() : mh::Form::ink3());
        g.setFont (mh::Form::text (9.0f, true, 0.1f));
        if (w > 30.0f) g.drawText (U (Engine::fasName (F.d[i].fas)), seg.toNearestInt().reduced (4, 0), juce::Justification::centredLeft, false);
        x += w;
    }
    if (! on) return;
    const int64_t bar = e.barOf (viewPpq);
    const auto p = e.songPos (bar);
    const double inForm = std::fmod ((double) std::max<int64_t> (0, bar) + (viewPpq / e.barPpq - std::floor (viewPpq / e.barPpq)), (double) total);
    const float hx = r.getX() + r.getWidth() * (float) (inForm / total);
    g.setColour (mh::Form::ink());
    g.fillRect (juce::Rectangle<float> (hx - 1.0f, r.getY() - 3.0f, 2.0f, r.getHeight() + 6.0f));
    // text till höger om remsan: takt, varv
    g.setColour (mh::Form::ink2());
    g.setFont (mh::Form::mono (9.5f));
    const juce::String info = U ("TAKT ") + juce::String ((int) (bar % total) + 1) + "/" + juce::String (total)
                            + (p.cycle > 0 ? U ("  VARV ") + juce::String ((int) p.cycle + 1) : juce::String());
    g.drawText (info, juce::Rectangle<float> (r.getX(), r.getBottom() + 1.0f, r.getWidth(), 11.0f).toNearestInt(), juce::Justification::centredRight, false);
}
#endif

void GlappPanel::resized()
{
    // 1120 x 680 (förut 1240 x 790)
    auto r = getLocalBounds().reduced (12);
    about.setBounds (getLocalBounds());

    // toppen
    topArea = r.removeFromTop (60);
    {
        auto t = topArea;
        logo->setBounds (t.removeFromLeft (168).withTrimmedTop (4));
        t.removeFromLeft (8);
        auto pr = t.removeFromLeft (296).withTrimmedTop (18).withHeight (30);
        prevBtn.setBounds (pr.removeFromLeft (28));
        pr.removeFromLeft (4);
        nextBtn.setBounds (pr.removeFromRight (28));
        pr.removeFromRight (4);
        presetBtn.setBounds (pr);
        t.removeFromLeft (12);
        stil.setBounds (t.removeFromLeft (118).withTrimmedTop (18).withHeight (30));
        t.removeFromLeft (12);
        auto db = t.removeFromLeft (196).withTrimmedTop (10).withHeight (42);
        bigDice.setBounds (db.removeFromLeft (42).reduced (2));
        db.removeFromLeft (6);
        diceAllBtn.setBounds (db);
        t.removeFromLeft (10);
        auto ob = t.removeFromLeft (108);
        orbitBtn.setBounds (ob.withTrimmedTop (10).withHeight (21));
        undoBtn.setBounds (ob.withTrimmedTop (34).withHeight (19));
        t.removeFromLeft (8);
        tempo.setBounds (t.removeFromRight (58));
        auto tg = t.removeFromRight (90);
        spela.setBounds (tg.withTrimmedTop (10).withHeight (21));
        prov.setBounds (tg.withTrimmedTop (34).withHeight (19));
    }
    r.removeFromTop (8);

    // verkstaden längst ner
    shopArea = r.removeFromBottom (104);
#if GLAPP_XL
    r.removeFromBottom (4);
    songArea = r.removeFromBottom (40);
    {
        auto a = songArea.withTrimmedTop (4);
        songBtn.setBounds (a.removeFromLeft (92).withSizeKeepingCentre (92, 24));
        a.removeFromLeft (8);
        formBox.setBounds (a.removeFromLeft (104).withSizeKeepingCentre (104, 24));
        a.removeFromLeft (8);
        energi.setBounds (a.removeFromLeft (52));
        variation.setBounds (a.removeFromLeft (60));
        a.removeFromLeft (12);
        shufKnob.setBounds (a.removeFromLeft (56));
        shufBox.setBounds (a.removeFromLeft (92).withSizeKeepingCentre (92, 24));
        a.removeFromLeft (10);
        auto bk = a.removeFromRight (176).withSizeKeepingCentre (176, 24);
        bankA.setBounds (bk.removeFromLeft (86));
        bk.removeFromLeft (4);
        bankB.setBounds (bk);
        a.removeFromRight (8);
        kanalPer.setBounds (a.removeFromRight (118).withSizeKeepingCentre (118, 24));
        a.removeFromRight (12);
        timeArea = a.withSizeKeepingCentre (a.getWidth(), 16).translated (0, -4);
    }
#endif
    {
        auto s = shopArea.reduced (12, 6).withTrimmedTop (22);
        auto combos = s.removeFromLeft (606);
        for (auto* c : { &takt, &orbit, &orbTakt, &hand, &handTakt, &ackord })
        {
            c->setBounds (combos.removeFromLeft (96).withTrimmedTop (18).withHeight (26));
            combos.removeFromLeft (6);
        }
        s.removeFromLeft (14);
        rensa.setBounds (s.removeFromRight (70).withTrimmedTop (18).withHeight (26));
        s.removeFromRight (6);
        {
            auto rc = s.removeFromRight (78);
            riffBtn.setBounds (rc.withTrimmedTop (4).withHeight (26));
            iton.setBounds (rc.withTrimmedTop (36).withHeight (20));
        }
        s.removeFromRight (6);
        const int kw = s.getWidth() / 5;
        for (auto* k : { &note, &kanal, &niva, &chans, &gate }) k->setBounds (s.removeFromLeft (kw).withSizeKeepingCentre (juce::jmin (64, kw), s.getHeight()));
    }
    r.removeFromBottom (8);

    // höger kolumn: URVERKET, LJUD, GROOVE
    rightArea = r.removeFromRight (292);
    grooveArea = rightArea.removeFromBottom (132);
    rightArea.removeFromBottom (8);
    ljudArea = rightArea.removeFromBottom (136);
    rightArea.removeFromBottom (8);
    urArea = rightArea;
    urverk->setBounds (urArea.reduced (8).withTrimmedTop (18));
    {
        auto l = ljudArea.reduced (10, 6).withTrimmedTop (20);
        {
            auto row = l.removeFromTop (34).withTrimmedTop (12).withHeight (22);
            kit.setBounds (row.removeFromLeft (112));
            row.removeFromLeft (6);
            tonart.setBounds (row.removeFromLeft (58));
            row.removeFromLeft (6);
            skala.setBounds (row.removeFromLeft (94));
        }
        l.removeFromTop (4);
        const int w = l.getWidth() / 4;
        for (auto* k : { &provNiva, &muller, &tryck, &morker }) k->setBounds (l.removeFromLeft (w).withSizeKeepingCentre (juce::jmin (62, w), l.getHeight()));
    }
    {
        navBtn.setBounds (grooveArea.getRight() - 54, grooveArea.getY() + 5, 46, 17);
        motorBtn.setBounds (navBtn.getX() - 76, grooveArea.getY() + 5, 56, 17);
        auto g = grooveArea.reduced (10, 6).withTrimmedTop (20);
        auto knobs = g.removeFromLeft (174);
        for (auto* k : { &slap, &human, &tomrum }) k->setBounds (knobs.removeFromLeft (58).withSizeKeepingCentre (58, g.getHeight()));
        g.removeFromLeft (6);
        folj.setBounds (g.removeFromTop (22));
        g.removeFromTop (4);
        interlock.setBounds (g.removeFromTop (22));
        g.removeFromTop (16);
        ilMode.setBounds (g.removeFromTop (22));
    }

    // spåren
    r.removeFromRight (10);
#if GLAPP_XL
    riffArea = r.removeFromBottom (44);
    {
        auto a = riffArea.withTrimmedTop (16);
        auto row = [] (juce::Rectangle<int>& x, int w) { return x.removeFromLeft (w).withHeight (22); };
        foljBox.setBounds (row (a, 124));
        a.removeFromLeft (6);
        foljTakt.setBounds (row (a, 58));
        a.removeFromLeft (24);
        arpBox.setBounds (row (a, 100));
        a.removeFromLeft (6);
        slideKnob.setBounds (riffArea.getX() + (a.getX() - riffArea.getX()), riffArea.getY() + 2, 48, 40);
        a.removeFromLeft (48);
        a.removeFromLeft (24);
        glitchKnob.setBounds (a.getX(), riffArea.getY() + 2, 48, 40);
        a.removeFromLeft (54);
        glitchLage.setBounds (row (a, 118));
        // RITA längst till höger
        auto rr = a.removeFromRight (juce::jmin (a.getWidth(), 210)).withHeight (22);
        const int bw = rr.getWidth() / 3;
        ritaSlag.setBounds (rr.removeFromLeft (bw - 2));
        rr.removeFromLeft (2);
        ritaUpp.setBounds (rr.removeFromLeft (bw));
        rr.removeFromLeft (2);
        ritaAvst.setBounds (rr);
    }
    r.removeFromBottom (4);
    tidArea = r.removeFromBottom (56);
    {
        auto a = tidArea.withTrimmedTop (4);
        tidPaBtn.setBounds (a.removeFromLeft (64).withSizeKeepingCentre (64, 24));
        a.removeFromLeft (8);
        auto kr = a.removeFromRight (100);
        krypKnob.setBounds (kr.removeFromLeft (52));
        krypHem.setBounds (kr.withSizeKeepingCentre (44, 22));
        a.removeFromRight (12);
        // EUKLID för valt spår (XL 2)
        {
            auto eu = a.removeFromRight (184);
            euRotKnob.setBounds (eu.removeFromRight (46));
            euSlagKnob.setBounds (eu.removeFromRight (46));
            eu.removeFromRight (4);
            euklBox.setBounds (eu.withTrimmedTop (16).withHeight (22));
        }
        a.removeFromRight (12);
        tidRak.setBounds (a.removeFromRight (56).withSizeKeepingCentre (56, 22));
        a.removeFromRight (4);
        tidSlump.setBounds (a.removeFromRight (64).withSizeKeepingCentre (64, 22));
        a.removeFromRight (10);
        tidRemsa->setBounds (a.reduced (0, 1));
    }
    r.removeFromBottom (4);
#endif
    laneArea = r;
#if GLAPP_XL
    const int h = r.getHeight() / 8;
    for (int t = 0; t < NT; ++t)
        if (t / 8 == bank) lanes[(size_t) t]->setBounds (r.removeFromTop (h).reduced (0, 1));
#else
    const int h = r.getHeight() / NT;
    for (auto& l : lanes) l->setBounds (r.removeFromTop (h).reduced (0, 1));
#endif
}

//==============================================================================
// Ramen runt panelen: SV | EN-knappen bygger om panelen på valt språk.
GlappEditor::GlappEditor (GlappProcessor& p) : AudioProcessorEditor (&p), proc (p)
{
    sprak::laddaOm();
    byggPanel();
    sprakKnapp.accent = sodium;
    sprakKnapp.onClick = [this]
    {
        sprak::sattEngelska (! sprak::engelska());
        juce::Component::SafePointer<GlappEditor> self (this);
        juce::MessageManager::callAsync ([self] { if (self != nullptr) self->byggPanel(); });
    };
    addAndMakeVisible (sprakKnapp);
    addAndMakeVisible(rackPanel);
#if GLAPP_XL
    addChildComponent (licensRuta);
    licensRuta.setVisible (! licens::upplast().load());
#endif
    setResizable(true,true);setResizeLimits(560,412,1680,1236);
    getConstrainer()->setFixedAspectRatio(1120./824);
    setSize (896,659);
}

GlappEditor::~GlappEditor() = default;

void GlappEditor::byggPanel()
{
    panel.reset();
    panel = std::make_unique<GlappPanel> (proc);
    sprak::oversattAllt (*panel);
    addAndMakeVisible (*panel);
    sprakKnapp.toFront (false);
    sprakKnapp.repaint();
    rackPanel.toFront(false);
#if GLAPP_XL
    licensRuta.texter();
    licensRuta.toFront (false);
#endif
    resized();
}

void GlappEditor::resized()
{
    auto scale=juce::AffineTransform::scale(getWidth()/1120.f);
    if(panel){panel->setTransform(scale);panel->setBounds(0,40,1120,kGlappH);}
    rackPanel.setTransform(scale);rackPanel.setBounds(0,0,1120,rackPanel.height(kGlappH+40));
    sprakKnapp.setTransform(scale);
    // under kugghjulen i loggan, där det är tomt
    sprakKnapp.setBounds (12 + 142, 54 + 52, 38, 14);
#if GLAPP_XL
    licensRuta.setBounds (getLocalBounds());
    licensRuta.toFront (false);
#endif
}
