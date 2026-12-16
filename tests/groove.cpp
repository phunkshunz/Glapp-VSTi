#include "Engine.h"
#include <cassert>
using namespace gl;
int main(){
    Pattern p; Engine e; e.pat=&p;
    e.mech.enabled=true; e.mech.shift[1]=-30;
    e.g.followTempo=false; e.g.interlock=false;
    for(int i=0;i<2;++i){
        e.tr[i].role=i; e.tr[i].div=D16;
        Step s; s.vel=100;
        for(int j=0;j<16;++j) p.set(i,j,s);
    }
    std::vector<NoteEv> a,b;
    e.collect(0,1,a);
    assert(a.size()>=8 && a[0].ppq==0);
    for(auto x:a) if(x.track==1 && x.ppq>0) assert(std::abs(x.offsetMs+30)<1e-6);
    e.mech.shaft=.9;e.mech.weight=.8;e.mech.play=.7;e.mech.accent=.4;e.mech.dynamics=.6;
    e.mech.dna[0]=-.5;e.mech.timing=1;
    for(double bpm:{72.,130.,210.}){
        e.bpm=bpm; a.clear(); b.clear();
        e.collect(0,16,a);
        for(int i=0;i<1024;++i)e.collect(i/64.,(i+1)/64.,b);
        assert(a.size()==b.size());
        for(size_t i=0;i<a.size();++i){
            assert(a[i].ppq==b[i].ppq && a[i].vel==b[i].vel);
            if(a[i].track==0) assert(a[i].offsetMs==0);
        }
    }
}
