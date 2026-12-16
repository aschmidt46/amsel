#pragma once
#include "../bus_types.h"
#include <vector>

namespace nds{

    union SOUNDXCNT_T{
        struct{
            Word volMul : 7;
            Word _unused0 : 1;
            Word volDiv : 2;
            Word _unused1 : 5;
            Word hold : 1;
            Word panning : 7;
            Word _unused2 : 1;
            Word waveDuty : 3;
            Word repeatMode : 2;
            Word format : 2;
            Word startStatus : 1;
        } state;
        Word raw;
    };
    constexpr Word sndxcntMask = ~((1u << 7) | (31u << 10) | (1u << 23));

    class SharedBus;

    constexpr int defaultBufferSize = 200;


    class SoundChannel{
        std::vector<double> ringBuffer = std::vector<double>(defaultBufferSize,0);
        std::vector<double> xBuffer = std::vector<double>(defaultBufferSize,0);
        size_t bufferIndex = 0;
        
        
        int index = 0;
        SOUNDXCNT_T control{.raw = 0};
        Word sourceAddr = 0;
        HalfWord timer = 0;
        HalfWord loopStart = 0; // in words
        SharedBus* bus = nullptr;
        Word noiseX = 0x7FFF;
        
        // "The number of samples for N words is 4*N PCM8 samples, 2*N PCM16 samples, or 8*(N-1) ADPCM samples (the first word containing the ADPCM header). The Sound Length is not used in PSG mode."
        Word length = 0;
        
        Word currentAddr = 0;
        
        int64_t remainingLength = 0;
        
        bool oddADPCMSample = false;
        bool loopSaved = false;
        bool loopFirstADPCMSample = false;
        int32_t lastADPCM = 0;
        int32_t lastTableIndex = 0;
        int32_t adpcmLoop = 0;
        int32_t tableIndexLoop = 0;
        float sample = 0.0f;
        float getADPCMSample();
        void reschedule();
        inline float getVolumeDiv() const{
            switch(control.state.volDiv){
                case 0: return 1.0f;
                case 1: return 2.0f;
                case 2: return 4.0f;
                default: return 16.0f;
            }
        }
        
        void nextNoise();
        void nextPulse();
        
        void setSample(const double next);
        
        
        public:
        bool debugUnmute = true;
        // Nicht ausversehen doppelt schedulen
        bool scheduled = false;
        SoundChannel(){};
        SoundChannel(int index, SharedBus* bptr) : index(index), bus(bptr){
            for(int i = 0; i < defaultBufferSize; i++){
                xBuffer[i] = i;
            }
        };

        void onWrite(Word reg, Byte val);
        Byte onRead(Word reg);

        void clock();
        float getVolume();
        inline float getSampleL() const{
            return sample * (1.0f - (float(control.state.panning) / 128.0f));
        }
        inline float getSampleR() const{
            return sample * (float(control.state.panning) / 128.0f);
        }

        void displayOscilloscope();
        void setNumDebugSamples(int num);
    };
}
