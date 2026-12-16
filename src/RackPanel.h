#pragma once
#include "PluginProcessor.h"
namespace lab {
using namespace juce;
class RackPanel final : public Component, private Timer, public FileDragAndDropTarget {
    using AP=AudioProcessorValueTreeState;
    struct Cell : Component {
        Label title;
        Slider slider;
        ComboBox box;
        std::unique_ptr<AP::SliderAttachment> sa;
        std::unique_ptr<AP::ComboBoxAttachment> ca;
        Cell(AP& ap, String key, String name,String items={}){
            title.setText(name,dontSendNotification);
            title.setJustificationType(Justification::centred);
            title.setColour(Label::textColourId,Colour(0xffd9d6cf));
            addAndMakeVisible(title);
            if(items.isNotEmpty()){
                box.addItemList(StringArray::fromTokens(items,"|",""),1);
                box.setColour(ComboBox::backgroundColourId,Colour(0xff232527));
                addAndMakeVisible(box);
                ca=std::make_unique<AP::ComboBoxAttachment>(ap,key,box);
            } else {
                slider.setSliderStyle(Slider::RotaryHorizontalVerticalDrag);
                slider.setTextBoxStyle(Slider::TextBoxBelow,false,90,19);
                slider.setColour(Slider::rotarySliderFillColourId,Colour(0xffff8a1f));
                slider.setColour(Slider::rotarySliderOutlineColourId,Colour(0xff34383b));
                slider.setColour(Slider::textBoxOutlineColourId,Colours::transparentBlack);
                addAndMakeVisible(slider);
                sa=std::make_unique<AP::SliderAttachment>(ap,key,slider);
                slider.setNumDecimalPlacesToDisplay(2);
            }
        }
        void resized() override{
            auto r=getLocalBounds().reduced(5,2);
            title.setBounds(r.removeFromTop(20));
            slider.setBounds(r); box.setBounds(r.withSizeKeepingCentre(r.getWidth(),30));
        }
        void paint(Graphics& g) override{
            g.setColour(Colour(0xff232527));g.fillRoundedRectangle(getLocalBounds().toFloat(),5);
        }
    };
    GlappProcessor& proc;
    OwnedArray<Cell> cells;
    TextButton toggle{"MEKANIK  /  XL"}, panic{"PANIK"}, compare{"A / B"}, reset{"RESET"}, action{"MIDI"}, copy{"KOPIERA"}, paste{"KLISTRA"},freeze{"FRYS"};
    Slider drive;
    std::unique_ptr<AP::SliderAttachment> driveLink;
    ComboBox banks, page, pad;
    Label info;
    std::vector<float> memory;
    Colour orange{0xffff8a1f}, ink{0xff121314};
    bool expanded=false, bSide=false;
    int tab=0;
    void put(int i,float v){
        auto* p=proc.apvts.getParameter(id(i));
        p->beginChangeGesture();p->setValueNotifyingHost(p->convertTo0to1(jlimit(spec[i].lo,spec[i].hi,v)));p->endChangeGesture();
    }
    void addCell(int i){
        auto s=spec[i];
        cells.add(new Cell(proc.apvts,id(i),String::fromUTF8(s.name),String::fromUTF8(s.items)));
    }
    void refresh(){
        cells.clear();
        tab=jmax(0,page.getSelectedItemIndex());

        if(tab<2){
            for(int i=0;i<10;++i)addCell(i);
            for(int i=0;i<8;++i)addCell(10+8*tab+i);
        }else for(int i=26;i<58;++i)addCell(i);
        copy.setVisible(false);paste.setVisible(false);pad.setVisible(false);

        for(auto* c:cells)addAndMakeVisible(c);
        resized();repaint();
    }
    void profile(int index){
        if(index<0)return;

        static constexpr float bank[][7]={
            {0,0,0,0,0,0,0},{.21f,.31f,.24f,.2f,.21f,4,-2},{.56f,.2f,.3f,.28f,.1f,6,-3},
            {.11f,.19f,.6f,.37f,.2f,20,7},{.22f,.33f,.1f,.42f,.29f,-4,-14},
            {.59f,.69f,.67f,.75f,.6f,19,4},{.24f,.28f,.68f,.38f,.31f,8,2},
            {.35f,.2f,.41f,.52f,.18f,21,-4},{.15f,.23f,.16f,.21f,.23f,8,-3},
            {.92f,.97f,.92f,.87f,.88f,35,-27}};
        auto& row=bank[index]; put(0,index?1:0);
        for(int i=1;i<=5;++i)put(i,row[i-1]);
        for(int t=1;t<16;++t)put(10+t,t==1?row[5]:t==2?row[6]:(t%2?row[5]*.55f:row[6]*.7f));

        info.setText(banks.getText(),dontSendNotification);
    }
    void timerCallback() override{

        if(!freeze.getToggleState())for(int t=0;t<16;++t){
            int count=proc.uiHits[t].load();
            if(count!=seen[t]){
                seen[t]=count;head[t]=(head[t]+1)%32;
                trail[t][head[t]]=proc.rack.meter[t].load(); level[t][head[t]]=proc.rack.velocity[t].load();
            }
        }

        if(expanded)repaint();
    }
public:
    explicit RackPanel(GlappProcessor& p):proc(p){
        for(auto* c:std::initializer_list<Component*>{&toggle,&panic,&compare,&reset,&action,&copy,&paste,&banks,&page,&pad,&info,&freeze})addAndMakeVisible(c);
        for(auto* c:{&toggle,&panic,&compare,&reset,&action,&copy,&paste,&freeze}){
            c->setColour(TextButton::buttonColourId,Colour(0xff232527));
            c->setColour(TextButton::buttonOnColourId,Colour(0xffff8a1f));
        }
        toggle.setColour(TextButton::buttonColourId,Colour(0xff994617));
        panic.setColour(TextButton::buttonColourId,Colour(0xff733631));
        panic.onClick=[this]{proc.rack.panic.store(true);};
        info.setColour(Label::textColourId,Colour(0xffd9d6cf));
        banks.setTextWhenNothingSelected("PROFIL");
        banks.onChange=[this]{profile(banks.getSelectedItemIndex());};
        toggle.onClick=[this]{
            expanded=!expanded;
            if(expanded)refresh();
            toggle.setButtonText(expanded?String::fromUTF8("STÄNG"):"MEKANIK  /  XL");
            getParentComponent()->resized();
            toFront(false);
        };
        compare.onClick=[this]{
            for(int i=0;i<(int)memory.size();++i){
                float old=proc.rack[i];if(i!=9)put(i,memory[(size_t)i]);memory[(size_t)i]=old;
            }
            bSide=!bSide;compare.setButtonText(bSide?String::fromUTF8("B  →  A"):String::fromUTF8("A  →  B"));
        };
        for(auto s:spec)memory.push_back(s.init);
        reset.onClick=[this]{
            for(int i=0;i<(int)std::size(spec);++i)if(i!=9)put(i,spec[i].init);
            banks.setSelectedId(0,dontSendNotification);
        };

        banks.addItemList({"KVARTS","KUGG","REMDRIFT",String::fromUTF8("SLÄP"),"STRESS","BAKFULL","VARVET",String::fromUTF8("KÄLLAREN"),String::fromUTF8("RUMÄNIEN"),"HAVERI"},1);
        page.addItemList({String::fromUTF8("01   SPÅR 1–8"),String::fromUTF8("02   SPÅR 9–16"),"03   GROOVE DNA"},1);
        addAndMakeVisible(drive);
        drive.setSliderStyle(Slider::LinearHorizontal);
        drive.setTextBoxStyle(Slider::TextBoxRight,false,48,20);
        drive.setColour(Slider::trackColourId,orange);
        driveLink=std::make_unique<AP::SliderAttachment>(proc.apvts,id(58),drive);
        drive.setNumDecimalPlacesToDisplay(2);
        freeze.setClickingTogglesState(true);
        action.setButtonText("MIDI  /  4 TAKT");
        action.onClick=[this]{
            gl::Engine engine;proc.readConfig(engine);engine.bpm=proc.uiBpm.load();
            engine.barPpq=proc.uiBarPpq.load();
            std::vector<gl::NoteEv> notes;engine.collect(0,4*engine.barPpq,notes);
            MidiMessageSequence seq;
            for(auto& ev:notes){
                seq.addEvent(MidiMessage::noteOn(ev.channel,ev.note,(uint8)ev.vel).withTimeStamp(ev.ppq*960));
                seq.addEvent(MidiMessage::noteOff(ev.channel,ev.note).withTimeStamp((ev.ppq+ev.gatePpq)*960));
            }
            seq.addEvent(MidiMessage::endOfTrack().withTimeStamp(4*engine.barPpq*960));
            MidiFile mf; mf.setTicksPerQuarterNote(960);mf.addTrack(seq);
            auto f=File::getSpecialLocation(File::userMusicDirectory).getNonexistentChildFile("GLAPP XL TEST",".mid");
            if(auto stream=f.createOutputStream()){
                if(mf.writeTo(*stream)){stream.reset();f.revealToUser();}
            }
        };
        info.setText(String::fromUTF8("Dra in MIDI för DNA  /  välj FRI för mekanik"),dontSendNotification);

        page.setSelectedId(1,dontSendNotification);
        page.onChange=[this]{refresh();};
        refresh();startTimerHz(24);
    }
    int height(int full)const{return expanded?full:40;}
    void resized() override {
        auto top=getLocalBounds().removeFromTop(40).reduced(10,6);
        toggle.setBounds(top.removeFromLeft(155));top.removeFromLeft(10);
        banks.setBounds(top.removeFromLeft(160));top.removeFromLeft(8);
        compare.setBounds(top.removeFromLeft(75));top.removeFromLeft(8);
        reset.setBounds(top.removeFromLeft(78));top.removeFromLeft(8);
        panic.setBounds(top.removeFromRight(76));top.removeFromRight(8);
        action.setBounds(top.removeFromRight(116));info.setBounds(top);
        page.setBounds(24,62,208,32);

        drive.setBounds(734,62,185,32);
        freeze.setBounds(940,62,142,32);
        for(int i=0;i<cells.size();++i){
            bool first=tab<2 && i<10;
            int k=tab<2 && !first?i-10:i;
            int w=first?107:134;
            cells[i]->setBounds(24+k%(first?10:8)*w,tab<2?(first?110:260):110+k/8*145,w-6,135);
        }

    }
    void paint(Graphics& g) override{
        g.fillAll(ink);
        g.setColour(orange);g.fillRect(0,39,getWidth(),1);
        if(!expanded)return;
        g.setFont(FontOptions(14.f,Font::bold));

        g.drawText(String::fromUTF8("FÄRG"),668,62,64,32,Justification::centred);
        g.drawText("DRA IN .MID    /    16 STEG    /    TID + ANSLAG",260,62,600,32,Justification::centredLeft);
        if(tab==2)return;
        for(int j=-3;j<=3;++j){
            int x=580+j*140;
            g.setColour(j?Colour(0xff34383b):Colour(0xff96816c));g.drawVerticalLine(x,438,768);
            g.setColour(Colours::lightgrey);g.drawText(String(j*20)+" ms",x-40,410,80,24,Justification::centred);
        }
        for(int t=8*tab;t<8*(tab+1);++t){
            int y=454+(t%8)*41;
            g.setColour(Colour(0xffd9d6cf));g.drawText(String::fromUTF8(gl::trackName(t)),26,y-11,120,22,Justification::centredLeft);
            g.drawText(String(trail[t][head[t]],1),1010,y-11,76,22,Justification::centredRight);
            for(int j=0;j<32;++j){
                int pos=(head[t]+32-j)%32;
                if(level[t][pos]<=0)continue;
                float r=2+level[t][pos]*.046f;
                g.setColour(orange.withAlpha(1.f-j/33.f));
                g.fillEllipse(580+7*jlimit(-60.f,60.f,trail[t][pos])-r,y-r,2*r,2*r);
            }
        }

    }

    int seen[16]{},head[16]{};
    float trail[16][32]{},level[16][32]{};
    void mouseDown(const MouseEvent& e) override {mouseDrag(e);}
    void mouseDrag(const MouseEvent& e) override {
        if(tab==2 || e.y<438 || e.y>=766)return;
        put(0,1); put(10+tab*8+(e.y-438)/41,(e.x-580)/7.f);
    }
    bool isInterestedInFileDrag(const StringArray& f)override{
        return !f.isEmpty() && File(f[0]).hasFileExtension("mid;midi");
    }
    void filesDropped(const StringArray& paths,int,int)override{
        if(!isInterestedInFileDrag(paths))return;
        FileInputStream stream{File(paths[0])};MidiFile mf;
        if(!stream.openedOk() || !mf.readFrom(stream) || mf.getTimeFormat()<=0){
            info.setText(String::fromUTF8("Behöver MIDI med PPQ"),dontSendNotification);return;
        }
        double offsets[16]{},vel[16]{};int counts[16]{};int total=0;
        for(int t=0;t<mf.getNumTracks();++t){
            auto* track=mf.getTrack(t);
            for(int j=0;j<track->getNumEvents();++j){
                auto& m=track->getEventPointer(j)->message;if(!m.isNoteOn())continue;
                double x=m.getTimeStamp()*4/mf.getTimeFormat();
                auto nearest=std::llround(x);
                int cell=(int)(nearest%16); if(cell<0)continue;
                offsets[cell]+=x-nearest;vel[cell]+=m.getVelocity()/90.-1;counts[cell]++;total++;
            }
        }
        if(!total)return;
        proc.pushUndo();
        for(int i=0;i<16;++i){
            put(26+i,(float)(offsets[i]/jmax(1,counts[i])));
            put(42+i,(float)(vel[i]/jmax(1,counts[i])));
        }
        put(0,1);put(6,.5f);put(7,.5f);
        info.setText("DNA  /  "+String(total)+" noter",dontSendNotification);
    }

};
}
