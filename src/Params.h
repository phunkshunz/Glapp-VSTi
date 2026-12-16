#pragma once
#include "Lab.h"
#include "Tung.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include "Model.h"
#include "Engine.h"

namespace gl
{
inline juce::String tid (int t, const char* key) { return "t" + juce::String (t) + "_" + key; }

inline juce::StringArray toSA (const std::vector<std::string>& v)
{
    juce::StringArray a;
    for (auto& s : v) a.add (juce::String::fromUTF8 (s.c_str()));
    return a;
}

inline juce::String noteName (int n) { return juce::MidiMessage::getMidiNoteName (n, true, true, 3); }

// Standardnoter: C1 och uppåt = pad 1-8 i BETONG, kanal 1. Lägg GLAPP framför BETONG och kör.
inline int defaultNote (int t) { return 36 + t; }

inline juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout L;
    const auto U = [] (const char* s) { return String::fromUTF8 (s); };

    auto ms = [] (float v, int) { return String (v, 1) + " ms"; };
    auto pct = [] (float v, int) { return String (roundToInt (v * 100.0f)) + " %"; };

    for (int t = 0; t < NT; ++t)
    {
        const String pre = String::fromUTF8 (trackName (t)) + " ";
        L.add (std::make_unique<AudioParameterBool> (ParameterID { tid (t, "tyst"), 1 }, pre + "TYST", false));
        L.add (std::make_unique<AudioParameterBool> (ParameterID { tid (t, "frys"), 1 }, pre + "FRYS", false));
        L.add (std::make_unique<AudioParameterInt> (ParameterID { tid (t, "langd"), 1 }, pre + U ("LÄNGD"), 1, MAXS, 16));
        L.add (std::make_unique<AudioParameterChoice> (ParameterID { tid (t, "takt"), 1 }, pre + "TAKT", toSA (divNames()), (int) D16));
        L.add (std::make_unique<AudioParameterInt> (ParameterID { tid (t, "not"), 1 }, pre + "NOT", 0, 127, defaultNote (t),
                                                    AudioParameterIntAttributes().withStringFromValueFunction ([] (int v, int) { return noteName (v); })));
        L.add (std::make_unique<AudioParameterInt> (ParameterID { tid (t, "kanal"), 1 }, pre + "KANAL", 1, 16, 1));
        L.add (std::make_unique<AudioParameterFloat> (ParameterID { tid (t, "niva"), 1 }, pre + U ("NIVÅ"), NormalisableRange<float> (0.0f, 1.5f, 0.01f), 1.0f,
                                                      AudioParameterFloatAttributes().withStringFromValueFunction (pct)));
        L.add (std::make_unique<AudioParameterFloat> (ParameterID { tid (t, "drag"), 1 }, pre + "DRAG", NormalisableRange<float> (0.0f, 60.0f, 0.1f), 0.0f,
                                                      AudioParameterFloatAttributes().withStringFromValueFunction (ms)));
        L.add (std::make_unique<AudioParameterFloat> (ParameterID { tid (t, "trog"), 1 }, pre + U ("TRÖGHET"), NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.0f,
                                                      AudioParameterFloatAttributes().withStringFromValueFunction (pct)));
        L.add (std::make_unique<AudioParameterFloat> (ParameterID { tid (t, "jitter"), 1 }, pre + "JITTER", NormalisableRange<float> (0.0f, 5.0f, 0.1f), 0.0f,
                                                      AudioParameterFloatAttributes().withStringFromValueFunction (ms)));
        L.add (std::make_unique<AudioParameterFloat> (ParameterID { tid (t, "chans"), 1 }, pre + "CHANS", NormalisableRange<float> (0.0f, 1.0f, 0.01f), 1.0f,
                                                      AudioParameterFloatAttributes().withStringFromValueFunction (pct)));
        L.add (std::make_unique<AudioParameterFloat> (ParameterID { tid (t, "gate"), 1 }, pre + U ("NOTLÄNGD"), NormalisableRange<float> (0.05f, 1.0f, 0.01f), 0.3f,
                                                      AudioParameterFloatAttributes().withStringFromValueFunction (pct)));
        L.add (std::make_unique<AudioParameterChoice> (ParameterID { tid (t, "orbit"), 1 }, pre + "ORBIT", toSA (orbitNames()), 0));
        L.add (std::make_unique<AudioParameterChoice> (ParameterID { tid (t, "orbtakt"), 1 }, pre + "ORBIT TAKTER", toSA (barsNames()), 2));
        L.add (std::make_unique<AudioParameterChoice> (ParameterID { tid (t, "hand"), 1 }, pre + U ("HÄNDELSE"), toSA (eventNames()), 0));
        L.add (std::make_unique<AudioParameterChoice> (ParameterID { tid (t, "handtakt"), 1 }, pre + U ("HÄNDELSE TAKT"), toSA (barsNames()), 3));
        L.add (std::make_unique<AudioParameterChoice> (ParameterID { tid (t, "ackord"), 1 }, pre + "ACKORD", toSA (chordNames()), 0));
        L.add (std::make_unique<AudioParameterBool> (ParameterID { tid (t, "iton"), 1 }, pre + "I TONART", roleOf (t) == RBas || roleOf (t) == RAckord));
#if GLAPP_XL
        L.add (std::make_unique<AudioParameterChoice> (ParameterID { tid (t, "arp"), 1 }, pre + "ARP", toSA (arpNames()), 0));
        L.add (std::make_unique<AudioParameterFloat> (ParameterID { tid (t, "slide"), 1 }, pre + "SLIDE", NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.0f,
                                                      AudioParameterFloatAttributes().withStringFromValueFunction (pct)));
        // XL 2: EUKLID per spår
        L.add (std::make_unique<AudioParameterChoice> (ParameterID { tid (t, "eukl"), 1 }, pre + "EUKLID", toSA (euklNames()), 0));
        L.add (std::make_unique<AudioParameterInt> (ParameterID { tid (t, "euslag"), 1 }, pre + "EUKLID SLAG", 0, MAXS, 5));
        L.add (std::make_unique<AudioParameterInt> (ParameterID { tid (t, "eurot"), 1 }, pre + "EUKLID ROTERA", 0, MAXS - 1, 0));
#endif
    }
    // TONART och SKALA: NOT + FRI = som förut
    L.add (std::make_unique<AudioParameterChoice> (ParameterID { "tonart", 1 }, "TONART", toSA (keyNames()), 0));
    L.add (std::make_unique<AudioParameterChoice> (ParameterID { "skala", 1 }, "SKALA", toSA (scaleNames()), 0));

    L.add (std::make_unique<AudioParameterFloat> (ParameterID { "slap", 1 }, U ("SLÄP"), NormalisableRange<float> (0.0f, 2.0f, 0.01f), 1.0f,
                                                  AudioParameterFloatAttributes().withStringFromValueFunction (pct)));
    L.add (std::make_unique<AudioParameterFloat> (ParameterID { "human", 1 }, "HUMAN", NormalisableRange<float> (0.0f, 2.0f, 0.01f), 1.0f,
                                                  AudioParameterFloatAttributes().withStringFromValueFunction (pct)));
    L.add (std::make_unique<AudioParameterFloat> (ParameterID { "tomrum", 1 }, "TOMRUM", NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.0f,
                                                  AudioParameterFloatAttributes().withStringFromValueFunction (pct)));
    L.add (std::make_unique<AudioParameterBool> (ParameterID { "foljtempo", 1 }, U ("FÖLJ TEMPO"), true));
    L.add (std::make_unique<AudioParameterBool> (ParameterID { "interlock", 1 }, "INTERLOCK", true));
    L.add (std::make_unique<AudioParameterChoice> (ParameterID { "ilmode", 1 }, U ("INTERLOCK LÄGE"), StringArray { U ("SPÖKE"), "FLYTTA", "TYST" }, 0));
    L.add (std::make_unique<AudioParameterChoice> (ParameterID { "stil", 1 }, "STIL", toSA (styleNames()), 0));
    // LJUD: GLAPP spelar själv med tunga, mörka samplingar (sex kit). Av = bara MIDI ut, som förut.
    L.add (std::make_unique<AudioParameterBool> (ParameterID { "prov", 1 }, "LJUD", true));
    {
        StringArray kits;
        for (int k = 0; k < gl::kNumTungKits; ++k) kits.add (String::fromUTF8 (gl::kTungKits[k].name));
        L.add (std::make_unique<AudioParameterChoice> (ParameterID { "kit", 1 }, "KIT", kits, 0));
    }
    L.add (std::make_unique<AudioParameterFloat> (ParameterID { "muller", 1 }, "MULLER", NormalisableRange<float> (0.0f, 1.0f), 0.35f, AudioParameterFloatAttributes().withStringFromValueFunction (pct)));
    L.add (std::make_unique<AudioParameterFloat> (ParameterID { "tryck", 1 }, "TRYCK", NormalisableRange<float> (0.0f, 1.0f), 0.5f, AudioParameterFloatAttributes().withStringFromValueFunction (pct)));
    L.add (std::make_unique<AudioParameterFloat> (ParameterID { "morker", 1 }, U ("MÖRKER"), NormalisableRange<float> (0.0f, 1.0f), 0.35f, AudioParameterFloatAttributes().withStringFromValueFunction (pct)));
    L.add (std::make_unique<AudioParameterFloat> (ParameterID { "provniva", 1 }, U ("PROVLJUD NIVÅ"), NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.7f,
                                                  AudioParameterFloatAttributes().withStringFromValueFunction (pct)));
    L.add (std::make_unique<AudioParameterBool> (ParameterID { "spela", 1 }, "SPELA", false));
    L.add (std::make_unique<AudioParameterFloat> (ParameterID { "tempo", 1 }, "TEMPO", NormalisableRange<float> (60.0f, 180.0f, 0.1f), 122.0f,
                                                  AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (v, 1) + " BPM"; })));
    // NAV: lyssna på BETONG (swing, släp och var kicken slår)
    L.add (std::make_unique<AudioParameterBool> (ParameterID { "nav", 1 }, "NAV", false));
    L.add (std::make_unique<AudioParameterBool> (ParameterID { "motor", 1 }, "Motor", true));   // 3.5: följ motorn i BETONG (kräver NAV)
#if GLAPP_XL
    // GLAPP XL: egen låtmotor och en MIDI-kanal per spår
    L.add (std::make_unique<AudioParameterBool> (ParameterID { "lmotor", 1 }, U ("LÅTMOTOR"), true));
    L.add (std::make_unique<AudioParameterChoice> (ParameterID { "lform", 1 }, "FORM", toSA (Engine::formNames()), 0));
    L.add (std::make_unique<AudioParameterFloat> (ParameterID { "energi", 1 }, "ENERGI", NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.75f,
                                                  AudioParameterFloatAttributes().withStringFromValueFunction (pct)));
    L.add (std::make_unique<AudioParameterFloat> (ParameterID { "variation", 1 }, "VARIATION", NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.5f,
                                                  AudioParameterFloatAttributes().withStringFromValueFunction (pct)));
    L.add (std::make_unique<AudioParameterBool> (ParameterID { "kanalper", 1 }, U ("KANAL PER SPÅR"), false));
    L.add (std::make_unique<AudioParameterChoice> (ParameterID { "folj", 1 }, U ("FÖLJD"), toSA (progNames()), 0));
    L.add (std::make_unique<AudioParameterChoice> (ParameterID { "foljtakt", 1 }, U ("FÖLJD TAKTER"), toSA (barsNames()), 1));
    L.add (std::make_unique<AudioParameterFloat> (ParameterID { "glitch", 1 }, "GLITCH", NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.3f,
                                                  AudioParameterFloatAttributes().withStringFromValueFunction (pct)));
    L.add (std::make_unique<AudioParameterChoice> (ParameterID { "glitchlage", 1 }, U ("GLITCH LÄGE"), toSA (glitchNames()), 0));
    // TID + KRYP (samma motor som KUGGE)
    for (int i = 0; i < 16; ++i)
        L.add (std::make_unique<AudioParameterFloat> (ParameterID { "tidsteg" + String (i), 1 }, "TID " + String (i + 1), NormalisableRange<float> (0.0f, 1.0f), 0.5f,
                                                      AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (std::exp2 ((v - 0.5f) * 2.0f), 2) + "x"; })));
    L.add (std::make_unique<AudioParameterBool> (ParameterID { "tidpa", 1 }, U ("TID PÅ"), false));
    // XL 2: SHUFFLE
    L.add (std::make_unique<AudioParameterChoice> (ParameterID { "shuffle", 1 }, "SHUFFLE", toSA (shufNames()), 0));
    L.add (std::make_unique<AudioParameterFloat> (ParameterID { "shufmangd", 1 }, U ("SHUFFLE MÄNGD"), NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.5f,
                                                  AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (50.0f + 25.0f * v)) + " %"; })));
    L.add (std::make_unique<AudioParameterFloat> (ParameterID { "kryp", 1 }, "KRYP", NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.0f,
                                                  AudioParameterFloatAttributes().withStringFromValueFunction (pct)));
#endif
    lab::add(L);
    return L;
}
} // namespace gl
