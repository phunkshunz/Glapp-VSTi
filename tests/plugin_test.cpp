// Test av hela pluginet utan DAW: kör processBlock med en låtsas-DAW,
// kontrollerar MIDI-utgången, state, tärning/ångra och ritar GUI:t till en PNG.
// Byggs med:  cmake -B build -DGLAPP_TESTS=ON && cmake --build build --target GlappTest

#include "../src/PluginProcessor.h"
#include "../src/PluginEditor.h"

using namespace gl;

static int fails = 0;
#define CHECK(x) do { if (! (x)) { std::printf ("FEL: %s (rad %d)\n", #x, __LINE__); ++fails; } } while (0)

struct FakeHost : juce::AudioPlayHead
{
    double ppq = 0.0, bpm = 122.0;
    bool playing = true;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p;
        p.setBpm (bpm);
        p.setPpqPosition (ppq);
        p.setIsPlaying (playing);
        p.setTimeSignature (TimeSignature { 4, 4 });
        return p;
    }
};

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    GlappProcessor proc;
    FakeHost host;
    proc.setPlayHead (&host);
    const double sr = 48000.0;
    const int bs = 512;
    proc.prepareToPlay (sr, bs);

    juce::AudioBuffer<float> buf (2, bs);
    int ons = 0, offs = 0, kicks = 0, kickOffGrid = 0;
    std::map<int, int> open;
    const double pps = host.bpm / 60.0 / sr;
    int64_t sample = 0;

    auto run = [&] (int blocks)
    {
        for (int b = 0; b < blocks; ++b)
        {
            juce::MidiBuffer midi;
            proc.processBlock (buf, midi);
            for (const auto m : midi)
            {
                const auto msg = m.getMessage();
                const int key = msg.getChannel() * 128 + msg.getNoteNumber();
                if (msg.isNoteOn())
                {
                    ++ons; ++open[key];
                    if (msg.getNoteNumber() == 36)
                    {
                        ++kicks;
                        const double ppq = (double) (sample + m.samplePosition) * pps;
                        const double steps = ppq / 0.25;
                        if (std::abs (steps - std::round (steps)) * 0.25 / pps > 1.01) ++kickOffGrid;   // mer än 1 sample fel
                    }
                }
                else if (msg.isNoteOff()) { ++offs; --open[key]; }
            }
            sample += bs;
            host.ppq = (double) sample * pps;
        }
    };

    // 8 takter vid 122 BPM
    const int blocks8 = (int) std::ceil (32.0 / pps / bs);
    run (blocks8);
    std::printf ("8 takter: %d noter, %d kickar\n", ons, kicks);
    CHECK (ons > 50);
   #if GLAPP_XL
    // HAMMARE 01 on b742531, includes extra on-grid hits.
    CHECK (ons==148 && kicks==37);
   #else
    CHECK (kicks >= 28 && kicks <= 34);
   #endif
    CHECK (kickOffGrid == 0);

    // stoppa: alla noter ska släppas
    host.playing = false;
    run (2);
    int stillOpen = 0;
    for (auto& kv : open) stillOpen += kv.second;
    CHECK (stillOpen == 0);
    CHECK (ons == offs);

    // state rundtur
    juce::MemoryBlock state;
    proc.getStateInformation (state);
    const auto before = proc.pattern.trackToString (RPerk1);
    proc.diceAll();
    CHECK (proc.canUndo());
    proc.undo();
    CHECK (proc.pattern.trackToString (RPerk1) == before);
    proc.diceAll();
    proc.setStateInformation (state.getData(), (int) state.getSize());
    CHECK (proc.pattern.trackToString (RPerk1) == before);

    // alla presets laddar
    for (int i = 0; i < NUM_PRESETS; ++i) proc.setCurrentProgram (i);
    CHECK (proc.getCurrentProgram() == NUM_PRESETS - 1);
    proc.setCurrentProgram (3);

#if GLAPP_XL
    // TID + KRYP: lite skevt, så att bilden visar remsan
    {
        const float td[16] = { 0.5f, 0.5f, 0.78f, 0.3f, 0.5f, 0.5f, 0.62f, 0.5f, 0.5f, 0.25f, 0.85f, 0.5f, 0.5f, 0.5f, 0.7f, 0.4f };
        for (int i = 0; i < 16; ++i) if (auto* prm = proc.apvts.getParameter ("tidsteg" + juce::String (i))) prm->setValueNotifyingHost (prm->convertTo0to1 (td[i]));
        if (auto* prm = proc.apvts.getParameter ("tidpa")) prm->setValueNotifyingHost (1.0f);
        if (auto* prm = proc.apvts.getParameter ("kryp")) prm->setValueNotifyingHost (0.35f);
    }
#endif
    for(auto pair:std::initializer_list<std::pair<int,float>>{{0,1},{1,.35f},{2,.4f},{4,.45f},{25,-28.f}}){
        auto* v=proc.apvts.getParameter(lab::id(pair.first));v->setValueNotifyingHost(v->convertTo0to1(pair.second));
    }
    if(auto* v=proc.apvts.getParameter("prov"))v->setValueNotifyingHost(1);
    // GUI till PNG
    host.playing = true;
    run (40);
    {
        std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
        auto* ge = dynamic_cast<GlappEditor*> (ed.get());
        CHECK (ge != nullptr);
        ed->setBounds (0, 0, ed->getWidth(), ed->getHeight());
        juce::MessageManager::getInstance()->runDispatchLoopUntil (200);
        if(argc>3 && atoi(argv[3])>0){
            for(auto* child:ed->getChildren())if(auto* rp=dynamic_cast<lab::RackPanel*>(child)){
                for(auto* c:rp->getChildren())if(auto* b=dynamic_cast<juce::TextButton*>(c);b && b->getButtonText().contains("MEKANIK")){b->onClick();break;}
                for(auto* c:rp->getChildren())if(auto* cb=dynamic_cast<juce::ComboBox*>(c);cb && cb->getNumItems()==3){
                    cb->setSelectedId(atoi(argv[3]),juce::sendNotificationSync);break;
                }
                break;
            }
        }
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        const juce::File out (argc > 1 ? juce::String (argv[1]) : juce::String ("glapp.png"));
        out.deleteFile();
        juce::FileOutputStream os (out);
        juce::PNGImageFormat().writeImageToStream (img, os);
        std::printf ("GUI ritat till %s (%dx%d)\n", out.getFullPathName().toRawUTF8(), img.getWidth(), img.getHeight());
    }
#if GLAPP_XL
    // XL 2: UPPREPA-läget med några upprepade steg, och tillstånd som överlever spara/ladda
    {
        int gi = 0;
        for (int t : { 2, 3, 5 })
            for (int i = 0; i < 16; ++i)
            {
                auto st = proc.pattern.get (t, i);
                if (st.vel > 0) { st.rep = 2 + (gi % 6); st.gap = gi % gl::NGAP; proc.setStep (t, i, st); ++gi; }
            }
        juce::MemoryBlock mb;
        proc.getStateInformation (mb);
        GlappProcessor p2;
        p2.setStateInformation (mb.getData(), (int) mb.getSize());
        CHECK(p2.rack[25]==-28.f && p2.rack[0]==1);
        bool same = true;
        for (int t = 0; t < gl::NT; ++t)
            for (int i = 0; i < gl::MAXS; ++i)
            {
                const auto a = proc.pattern.get (t, i), b = p2.pattern.get (t, i);
                same = same && a.vel == b.vel && a.pitch == b.pitch && a.rep == b.rep && a.gap == b.gap;
            }
        CHECK (same);
        // EUKLID på PERK 2: 7 slag, roterat 2
        if (auto* prm = proc.apvts.getParameter ("t4_eukl")) prm->setValueNotifyingHost (prm->convertTo0to1 (1.0f));
        if (auto* prm = proc.apvts.getParameter ("t4_euslag")) prm->setValueNotifyingHost (prm->convertTo0to1 (7.0f));
        if (auto* prm = proc.apvts.getParameter ("t4_eurot")) prm->setValueNotifyingHost (prm->convertTo0to1 (2.0f));
        if (auto* prm = proc.apvts.getParameter ("shuffle")) prm->setValueNotifyingHost (prm->convertTo0to1 (1.0f));
        if (auto* prm = proc.apvts.getParameter ("shufmangd")) prm->setValueNotifyingHost (0.6f);
        run (10);
        proc.ritaLage.store (1);
        std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
        ed->setBounds (0, 0, ed->getWidth(), ed->getHeight());
        juce::MessageManager::getInstance()->runDispatchLoopUntil (200);
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        const juce::File out (argc > 2 ? juce::String (argv[2]) : juce::String ("glapp_upprepa.png"));
        out.deleteFile();
        juce::FileOutputStream os (out);
        juce::PNGImageFormat().writeImageToStream (img, os);
        std::printf ("UPPREPA: %d steg upprepas, spara/ladda %s, GUI ritat till %s\n", gi, same ? "lika" : "OLIKA", out.getFullPathName().toRawUTF8());
        proc.ritaLage.store (0);
    }
#endif

    std::printf (fails == 0 ? "ALLT OK\n" : "%d FEL\n", fails);
    return fails == 0 ? 0 : 1;
}
