#pragma once

#include "PluginProcessor.h"
#include "RackPanel.h"
#if GLAPP_XL
 #include "Licens.h"
 #include "TidRemsa.h"
#endif
#include "Gui.h"
#include "About.h"

class StepGrid;

// Fönstrets storlek. XL är högre för låtmotorns remsa och TID-raden.
constexpr int kGlappW = 1120;
constexpr int kGlappH = GLAPP_XL ? 784 : 680;
class LaneRow;
class Urverket;

// Själva panelen. Byggs om när språket byts.
class GlappPanel : public juce::Component, private juce::Timer
{
public:
    explicit GlappPanel (GlappProcessor&);
    ~GlappPanel() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void selectLane (int t);
    void showPresetMenu();

    GlappProcessor& proc;
    ArmLnF lnf;
    juce::TooltipWindow tips { this, 600 };

    gl::Engine view;   // en egen kopia av motorn, bara för att rita

    // toppen
    std::unique_ptr<juce::Component> logo;
    juce::TextButton prevBtn { juce::String::fromUTF8 ("◀") }, nextBtn { juce::String::fromUTF8 ("▶") }, presetBtn;
    ParamCombo stil;
    juce::TextButton diceAllBtn { juce::String::fromUTF8 ("DICE  ·  MUTERA") }, orbitBtn { "ORBIT EVOLVE" }, undoBtn { juce::String::fromUTF8 ("ÅNGRA") };
    DiceButton bigDice;
    ParamToggle spela { "SPELA" }, prov { "LJUD" };
    Knob tempo;

    // spåren
    std::vector<std::unique_ptr<LaneRow>> lanes;
    int selected = 3;

    // höger: urverket och groove
    std::unique_ptr<Urverket> urverk;
    Knob slap, human, tomrum, provNiva;
    // LJUD: kit och MÖRKERSTEGET
    ParamCombo kit, tonart, skala;
    Knob muller, tryck, morker;
    juce::Rectangle<int> ljudArea;
    ParamToggle folj { juce::String::fromUTF8 ("FÖLJ TEMPO") }, interlock { "INTERLOCK" }, navBtn { "NAV" }, motorBtn { "MOTOR" };
    int navShown = -1;
    ParamCombo ilMode;

    // verkstaden för valt spår
    ParamCombo takt, orbit, orbTakt, hand, handTakt, ackord;
    Knob note, kanal, niva, chans, gate;
    juce::TextButton rensa { "RENSA" }, riffBtn { "RIFF" };
    ParamToggle iton { "I TONART" };

    juce::Rectangle<int> topArea, laneArea, rightArea, shopArea, grooveArea, urArea;
#if GLAPP_XL
    // GLAPP XL: låtmotorn, kanal per spår och två spårbankar (1-8 / 9-16)
    ParamToggle songBtn { juce::String::fromUTF8 ("LÅTMOTOR") }, kanalPer { juce::String::fromUTF8 ("KANAL PER SPÅR") };
    ParamCombo formBox, shufBox;
    MiniKnob shufKnob;   // XL 2: SHUFFLE
    MiniKnob energi, variation;
    juce::TextButton bankA { juce::String::fromUTF8 ("SPÅR 1–8") }, bankB { juce::String::fromUTF8 ("SPÅR 9–16") };
    juce::Rectangle<int> songArea, timeArea, riffArea;
    // RIFF & STÖK: ackordföljd, arpeggio och slide på valt spår, glitch
    ParamCombo foljBox, foljTakt, arpBox, glitchLage;
    MiniKnob slideKnob, glitchKnob;
    // RITA (XL 2): SLAG, UPPREPA eller AVSTÅND i stegen
    juce::TextButton ritaSlag { "SLAG" }, ritaUpp { "UPPREPA" }, ritaAvst { juce::String::fromUTF8 ("AVSTÅND") };
    int bank = 0;
    void setBank (int b);
    // TID + KRYP (samma motor som KUGGE)
    std::unique_ptr<TidRemsa> tidRemsa;
    ParamToggle tidPaBtn { juce::String::fromUTF8 ("TID PÅ") };
    juce::TextButton tidSlump { "SLUMP" }, tidRak { "RAKT" }, krypHem { "HEM" };
    MiniKnob krypKnob;
    // EUKLID för valt spår (XL 2)
    ParamCombo euklBox;
    MiniKnob euSlagKnob, euRotKnob;
    juce::Rectangle<int> tidArea;
    void paintTimeline (juce::Graphics&);
    double viewPpq = 0.0;
    bool viewPlaying = false;
#endif
#if GLAPP_XL
    AboutOverlay about { "GLAPP XL", utf8 ("16 spår, egen låtmotor, mikrosläp och fasdrift") + " · XL 2.0" };
#else
    AboutOverlay about { "GLAPP", utf8 ("MIDI-maskin för mikrosläp och fasdrift") + " · v2.1" };
#endif

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GlappPanel)
};

//==============================================================================
class GlappEditor : public juce::AudioProcessorEditor
{
public:
    explicit GlappEditor (GlappProcessor&);
    ~GlappEditor() override;
    void resized() override;
    void paint (juce::Graphics& g) override { g.fillAll (ArmColours::ground); }

private:
    void byggPanel();

    GlappProcessor& proc;
    std::unique_ptr<GlappPanel> panel;
    sprak::Knapp sprakKnapp;
    ArmLnF rackLook;
    lab::RackPanel rackPanel{proc};
#if GLAPP_XL
    licens::Ruta licensRuta;   // ber om bundlenyckeln tills XL är upplåst
#endif

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GlappEditor)
};
