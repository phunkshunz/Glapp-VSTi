#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
namespace lab {
struct Spec { const char* name; float lo,hi,init; const char* items; };
inline constexpr Spec spec[] = {
    {"KLOCKA",0.0f,1.0f,0.0f,"Klassisk|Fri"},
    {"AXEL",0.0f,1.0f,0.0f,""},
    {"SPEL",0.0f,1.0f,0.0f,""},
    {"TRÖGHET",0.0f,1.0f,0.0f,""},
    {"ANSLAG",-1.0f,1.0f,0.0f,""},
    {"ACCENT",0.0f,1.0f,0.0f,""},
    {"DNA TID",0.0f,1.0f,0.0f,""},
    {"DNA VEL",0.0f,1.0f,0.0f,""},
    {"ANKARE",0.0f,1.0f,0.0f,"Kick|Ingen"},
    {"NAV",0.0f,3.0f,0.0f,"A|B|C|D"},
    {"SPÅR 1 ms",-60.0f,60.0f,0.0f,""},
    {"SPÅR 2 ms",-60.0f,60.0f,0.0f,""},
    {"SPÅR 3 ms",-60.0f,60.0f,0.0f,""},
    {"SPÅR 4 ms",-60.0f,60.0f,0.0f,""},
    {"SPÅR 5 ms",-60.0f,60.0f,0.0f,""},
    {"SPÅR 6 ms",-60.0f,60.0f,0.0f,""},
    {"SPÅR 7 ms",-60.0f,60.0f,0.0f,""},
    {"SPÅR 8 ms",-60.0f,60.0f,0.0f,""},
    {"SPÅR 9 ms",-60.f,60.f,0.f,""},
    {"SPÅR 10 ms",-60.f,60.f,0.f,""},
    {"SPÅR 11 ms",-60.f,60.f,0.f,""},
    {"SPÅR 12 ms",-60.f,60.f,0.f,""},
    {"SPÅR 13 ms",-60.f,60.f,0.f,""},
    {"SPÅR 14 ms",-60.f,60.f,0.f,""},
    {"SPÅR 15 ms",-60.f,60.f,0.f,""},
    {"SPÅR 16 ms",-60.f,60.f,0.f,""},
    {"DNA 1",-0.5f,0.5f,0.0f,""},
    {"DNA 2",-0.5f,0.5f,0.0f,""},
    {"DNA 3",-0.5f,0.5f,0.0f,""},
    {"DNA 4",-0.5f,0.5f,0.0f,""},
    {"DNA 5",-0.5f,0.5f,0.0f,""},
    {"DNA 6",-0.5f,0.5f,0.0f,""},
    {"DNA 7",-0.5f,0.5f,0.0f,""},
    {"DNA 8",-0.5f,0.5f,0.0f,""},
    {"DNA 9",-0.5f,0.5f,0.0f,""},
    {"DNA 10",-0.5f,0.5f,0.0f,""},
    {"DNA 11",-0.5f,0.5f,0.0f,""},
    {"DNA 12",-0.5f,0.5f,0.0f,""},
    {"DNA 13",-0.5f,0.5f,0.0f,""},
    {"DNA 14",-0.5f,0.5f,0.0f,""},
    {"DNA 15",-0.5f,0.5f,0.0f,""},
    {"DNA 16",-0.5f,0.5f,0.0f,""},
    {"VEL 1",-1.0f,1.0f,0.0f,""},
    {"VEL 2",-1.0f,1.0f,0.0f,""},
    {"VEL 3",-1.0f,1.0f,0.0f,""},
    {"VEL 4",-1.0f,1.0f,0.0f,""},
    {"VEL 5",-1.0f,1.0f,0.0f,""},
    {"VEL 6",-1.0f,1.0f,0.0f,""},
    {"VEL 7",-1.0f,1.0f,0.0f,""},
    {"VEL 8",-1.0f,1.0f,0.0f,""},
    {"VEL 9",-1.0f,1.0f,0.0f,""},
    {"VEL 10",-1.0f,1.0f,0.0f,""},
    {"VEL 11",-1.0f,1.0f,0.0f,""},
    {"VEL 12",-1.0f,1.0f,0.0f,""},
    {"VEL 13",-1.0f,1.0f,0.0f,""},
    {"VEL 14",-1.0f,1.0f,0.0f,""},
    {"VEL 15",-1.0f,1.0f,0.0f,""},
    {"VEL 16",-1.0f,1.0f,0.0f,""},
    {"FÄRG",0.f,1.f,.43f,""}
};
inline juce::String id(int i) { return "lab"+juce::String(i); }
inline void add(juce::AudioProcessorValueTreeState::ParameterLayout& layout)
{
    using namespace juce;
    int i=0;
    for (auto s: spec) {
        ParameterID key{id(i++),2};
        auto label = String::fromUTF8(s.name);
        if (*s.items) layout.add(std::make_unique<AudioParameterChoice>(key,label,StringArray::fromTokens(String::fromUTF8(s.items),"|",""),0));
        else layout.add(std::make_unique<AudioParameterFloat>(key,label,s.lo,s.hi,s.init));
    }
}
struct Rack {
    std::atomic<float>* p[std::size(spec)] {};
    std::atomic<float> meter[16] {},velocity[16] {};
    std::atomic<bool> panic{false};
    void bind(juce::AudioProcessorValueTreeState& a) {
        for(int i=0;i<(int)std::size(spec);++i) p[i]=a.getRawParameterValue(id(i));
    }
    float operator[](int i) const { return p[i]->load(std::memory_order_relaxed); }
};
}
