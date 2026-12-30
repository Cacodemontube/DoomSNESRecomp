#include "doom_launcher_sounds.h"
#include "doom_launcher_volume.h"
#include <cstdio>
#include <cstdlib>
#include <string>

#define CHECK(x) do { if(!(x)) { std::fprintf(stderr,"lobby sound line %d: %s\n",__LINE__,#x); std::exit(1); } } while(0)
using Sounds=DoomLauncherSounds;
int main(int argc,char **argv) {
    CHECK(argc==2);
    DoomLauncherVolume music, effects;
    CHECK(music.percent()==100 && effects.percent()==100);
    music.load("25");
    effects.load("60");
    music.load("broken");
    CHECK(music.percent()==25 && effects.percent()==60);
    music.prime();
    effects.prime();
    CHECK(music.advance(music.target())==.25f);
    CHECK(std::abs(effects.advance(effects.target())-.60f)<.00001f);
    music.set(-5);
    effects.load("99999999999999");
    CHECK(music.percent()==0 && effects.percent()==100);
    float previous=.25f;
    for(int frame=0;frame<512;++frame) {
        float gain=music.advance(music.target());
        CHECK(gain>=0 && gain<=previous && previous-gain<.0021f);
        previous=gain;
    }
    CHECK(previous==0);
    effects.set(35);
    effects.prime();

    Sounds sounds;
    std::string dir=argv[1];
    CHECK(sounds.load(Sounds::ChatSend,dir+"/CHATSEND.wav"));
    CHECK(sounds.load(Sounds::ChatReceive,dir+"/CHATRECEIVE.wav"));
    CHECK(sounds.load(Sounds::Select,dir+"/SELECT.wav"));
    CHECK(sounds.samples[Sounds::ChatSend]!=sounds.samples[Sounds::ChatReceive]);
    auto &room=sounds.lobby;
    CHECK(!room.incoming(71,false,false,false));
    room.finish(71);
    CHECK(!room.incoming(71,false,false,false));
    CHECK(!room.incoming(70,false,false,false));
    CHECK(!room.incoming(72,true,false,false));
    CHECK(!room.incoming(73,false,true,false));
    CHECK(!room.incoming(74,false,false,true));
    CHECK(room.incoming(75,false,false,false));
    room.finish(75);
    CHECK(!room.incoming(75,false,false,false));
    room.finish(UINT32_MAX);
    CHECK(room.incoming(0,false,false,false));
    room={};room.finish(0);
    CHECK(room.incoming(1,false,false,false));
    for(unsigned cue:{Sounds::ChatSend,Sounds::ChatReceive}) {
        sounds.play(cue);
        CHECK(sounds.pending());
        float output[512],peak=0;
        size_t frame=0;
        auto &pcm=sounds.samples[cue];
        while(sounds.pending()) {
            sounds.render(output,256);
            for(unsigned i=0;i<512;i++) {
                float expected=frame+i<pcm.size()?pcm[frame+i]*.8f:0;
                CHECK(std::isfinite(output[i]) && std::abs(output[i]-expected)<.00001f);
                CHECK(std::abs(output[i]*effects.advance(effects.target())-expected*.35f)<.00001f);
                peak=std::max(peak,std::abs(output[i]));
            }
            frame+=512;
            CHECK(frame<=pcm.size()+512);
        }
        CHECK(peak>.005f && frame>=pcm.size());
    }
    sounds.play(Sounds::ChatSend);
    sounds.play(Sounds::ChatReceive);
    sounds.play(Sounds::Select);
    float output[512];sounds.render(output,256);
    CHECK(sounds.voices[1].sound==Sounds::Select);
    CHECK(sounds.voices[2].sound==Sounds::ChatSend);
    CHECK(sounds.voices[3].sound==Sounds::ChatReceive);
    sounds.enabled=false;sounds.render(output,256);
    CHECK(!sounds.pending());
    sounds.play(Sounds::ChatReceive);
    CHECK(!sounds.pending());
    for(float sample:output)CHECK(sample==0);
    std::puts("Lobby chat history, filters, mute, overlapping effects and both WAVs passed.");
}
