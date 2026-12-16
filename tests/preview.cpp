#include "../src/PluginProcessor.h"
#include <cassert>
using namespace juce;
struct ClockHost : AudioPlayHead {
    int64_t frame=0;
    Optional<PositionInfo> getPosition() const override {
        PositionInfo pos; pos.setIsPlaying(true);pos.setBpm(128);
        pos.setPpqPosition(frame/22500.0);return pos;
    }
};
int main(){
    ScopedJuceInitialiser_GUI gui;
    for(int version=0;version<2;++version){
        ClockHost host;GlappProcessor processor;
        processor.setPlayHead(&host);
        processor.setRateAndBufferSizeDetails(48000,256);
        processor.prepareToPlay(48000,256);processor.setCurrentProgram(3);
        auto set=[&](String key,float val){
            auto* p=processor.apvts.getParameter(key);
            p->setValueNotifyingHost(p->convertTo0to1(val));
        };
        set("prov",1);set("provniva",.7f);
        if(version){
            set("lab0",1);set("lab1",.35f);set("lab2",.2f);set("lab3",.41f);set("lab4",.52f);set("lab5",.18f);
            for(int t=1;t<16;++t)set(lab::id(10+t),t==1?21.f:t==2?-4.f:t%2?11.55f:-2.8f);
        }
        MidiMessageSequence seq;
        seq.addEvent(MidiMessage::tempoMetaEvent(468750));
        AudioBuffer<float> data(2,256);
        FILE* file=fopen(version?"groove.raw":"classic.raw","wb");assert(file);
        int ons=0;float peak=0;
        while(host.frame<360000){
            MidiBuffer midi;processor.processBlock(data,midi);
            for(auto event:midi){
                auto m=event.getMessage(); if(m.isNoteOn())++ons;
                seq.addEvent(m.withTimeStamp((host.frame+event.samplePosition)*960/22500.0));
            }
            for(int i=0;i<256 && i+host.frame<360000;++i)for(int ch=0;ch<2;++ch){
                float v=data.getSample(ch,i); assert(std::isfinite(v));peak=std::max(peak,std::abs(v));fwrite(&v,4,1,file);
            }
            host.frame+=256;
        }
        fclose(file);
        MidiBuffer off;processor.processBlockBypassed(data,off);
        for(auto event:off)seq.addEvent(event.getMessage().withTimeStamp(15360));
        MidiFile mf;mf.setTicksPerQuarterNote(960);mf.addTrack(seq);
        MemoryOutputStream bytes;bool written=mf.writeTo(bytes);assert(written);
        auto dest=File::getCurrentWorkingDirectory().getChildFile(version?"groove.mid":"classic.mid");
        bool saved=dest.replaceWithData(bytes.getData(),bytes.getDataSize());assert(saved);
        printf("XL %d, notes %d peak %.3f\n",version,ons,peak);assert(peak>0 && ons>0);
    }
}
