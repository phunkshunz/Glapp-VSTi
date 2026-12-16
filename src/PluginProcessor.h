#pragma once
#include "Lab.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include "Params.h"
#include "Engine.h"
#include "Dice.h"
#include "Tung.h"
#include "Nav.h"

class GlappProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    GlappProcessor();
    ~GlappProcessor() override { stopTimer(); }

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    // bypass: släpp alla toner som ligger på, annars hänger de i synten
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return GLAPP_XL ? "GLAPP XL TEST" : "GLAPP"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return std::numeric_limits<double>::infinity(); } // aldrig sövas av DAW:en (Bitwig)

    int getNumPrograms() override { return gl::NUM_PRESETS; }
    int getCurrentProgram() override { return juce::jmax (0, currentPreset.load()); }
    void setCurrentProgram (int index) override { loadPreset (index); }
    const juce::String getProgramName (int index) override { return juce::String::fromUTF8 (gl::presetName (index).c_str()); }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // ---------------------------------------------------------------- för GUI:t (meddelandetråden)
    juce::AudioProcessorValueTreeState apvts;
    lab::Rack rack;
    gl::Pattern pattern;

    void readConfig (gl::Engine& e) const;          // fyller en motor med aktuella inställningar
    void diceAll();                                  // DICE: alla spår som inte är frysta
    void diceLane (int t);                           // tärningen på ett spår
    void orbitEvolve();                              // nya rörelser, samma mönster
    void riffLane (int t);                           // RIFF: nytt riff i tonarten på ett spår
    void riffAll();                                  // RIFF på BAS, ACKORD och spår i tonart
    void loadPreset (int index);
    void clearLane (int t);
    bool undo();
    bool canUndo() const { return ! undoStack.empty(); }
    void pushUndo();
    void setStep (int t, int i, gl::Step s) { pattern.set (t, i, s); }

    juce::String presetLabel() const;

    std::atomic<double> uiPpq { 0.0 }, uiBpm { 122.0 }, uiBarPpq { 4.0 };
    std::atomic<bool> uiPlaying { false };
#if GLAPP_XL
    // TID + KRYP: HEM = allt som krupit börjar om från takten som spelas nu
    std::atomic<int64_t> krypFran { 0 };
    void slumpaTid();
    void rakTid();
    void krypHem();
#endif
    std::array<std::atomic<int>, gl::NT> uiHits {};
    std::atomic<int> currentPreset { -1 };
    std::atomic<int> ritaLage { 0 };    // XL 2: vad musen ritar i stegen (0 SLAG, 1 UPPREPA, 2 AVSTÅND). Sparas inte.
    std::atomic<int> navStatus { 0 };   // NAV: 0 av, 1 väntar på BETONG, 2 hör BETONG
    std::atomic<bool> uiSong { false };  // XL: låtmotorn är på (för tidslinjen)

private:
    void timerCallback() override;
    std::array<mh::Nav,4> groups;
    mh::Nav& bus() { return groups[(size_t)rack[9]]; }
    std::atomic<bool> navReady { false };
    bool navTried = false;
    std::atomic<float>* pNav = nullptr;
    std::atomic<float>* pMotor = nullptr;
    mh::NavMotor navMotor;
    void foljMotorn (gl::Engine& e, int n);
    std::atomic<float> *pKey = nullptr, *pScale = nullptr;
    std::array<std::atomic<float>*, gl::NT> pArp {}, pSlide {};   // XL
    std::array<std::atomic<float>*, gl::NT> pEukl {}, pEuSlag {}, pEuRot {};   // XL 2: EUKLID
    std::atomic<float> *pProg = nullptr, *pProgBars = nullptr, *pGlitch = nullptr, *pGlitchLage = nullptr;   // XL
    std::array<std::atomic<float>*, 16> pTidSteg {}; std::atomic<float> *pTidPa = nullptr, *pKryp = nullptr;   // XL: TID + KRYP
    std::atomic<float> *pShuf = nullptr, *pShufMangd = nullptr;   // XL 2: SHUFFLE
    std::atomic<float> *pSong = nullptr, *pForm = nullptr, *pEnergi = nullptr, *pVariation = nullptr, *pKanalPer = nullptr;   // XL
    void setParam (const juce::String& id, float value);
    void applyTrack (int t, const gl::TrackGen& g);
    void applyRiff (int t, int style, gl::Rng& r, const gl::Engine& cur);
    juce::ValueTree snapshot();
    void restore (const juce::ValueTree& tree);

    struct RawTrack
    {
        std::atomic<float>* p[18] {};
    };
    std::array<RawTrack, gl::NT> raw;
    std::atomic<float> *pKit = nullptr, *pMuller = nullptr, *pTryck = nullptr, *pMorker = nullptr;
    std::atomic<float> *pSlap, *pHuman, *pTomrum, *pFolj, *pIl, *pIlMode, *pProv, *pProvNiva, *pSpela, *pTempo;
    std::atomic<uint32_t> seed { 1 };

    gl::Engine engine;
    gl::Tung prov;   // TUNGT: samplingarna (förut det syntade provljudet)
    std::vector<gl::NoteEv> events;

    struct PendingOff { int note, channel; int64_t at; };
    std::vector<PendingOff> pending;
    int64_t sampleClock = 0;
    double expectedPpq = -1.0e9;
    bool wasRunning = false;
    double internalPpq = 0.0;
    bool internalWasOn = false;
    double sr = 48000.0;

    std::vector<juce::ValueTree> undoStack;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GlappProcessor)
};
