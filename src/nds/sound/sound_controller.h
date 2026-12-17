#pragma once
#include "../bus_types.h"
#include <array>

#include "sound_channel.h"

namespace nds{

    union SOUNDCNT_T{
        struct{
            HalfWord masterVol : 7;
            HalfWord _unused0 : 1;
            HalfWord leftOutFrom : 2;
            HalfWord rightOutFrom : 2;
            HalfWord outputCh1ToMixer : 1;
            HalfWord outputCh3ToMixer : 1;
            HalfWord _unused1 : 1;
            HalfWord masterEnable : 1;
        } state;
        HalfWord raw;
    };

    class SoundController{
        SOUNDCNT_T control{.raw = 0};
        HalfWord bias = 0x200;
        int debugSamples = defaultBufferSize;

        std::array<SoundChannel, 16> channels{};

        public:
        SoundController(SharedBus* bus){
            for(int i = 0; i < 16; i++){
                channels[i] = SoundChannel(i, bus);
            }
        };
        void onWrite(Word addr, Byte val);
        Byte onRead(Word addr);

        inline void clockChannel(const int channel){
            channels[channel].clock();
        };

        std::pair<double, double> getSample();

        void displaySoundChannels();
    };
}
