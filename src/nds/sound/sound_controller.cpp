#include "sound_controller.h"

#include <string>
#ifdef BUILD_DESKTOP
#include "imgui.h"
#include "implot.h"
#endif

using namespace nds;

void nds::SoundController::onWrite(Word addr, Byte val)
{
    if(addr < 0x04000500){ // Channel Register
        const Word channel = (addr >> 4) & 0xF;
        const Word reg = addr & 0xF;
        channels[channel].onWrite(reg, val);
    }
    else if(addr == 0x04000500){
        control.state.masterVol = val & 0b1111111;
    }
    else if(addr == 0x04000501){
                                                            // bit 14 unused
        control.raw = (control.raw & 0x00FF) | (HalfWord(val << 8) & ~(1u << 6));
    }
    else if(addr == 0x04000504){
        bias = (bias & 0xFF00) | val;
    }
    else if(addr == 0x04000505){
        bias = (bias & 0xFF) | ((HalfWord(val) & 3) << 8);
    }
}

Byte nds::SoundController::onRead(Word addr)
{
    if(addr < 0x04000500){ // Channel Register
        const Word channel = (addr >> 4) & 0xF;
        const Word reg = addr & 0xF;
        return channels[channel].onRead(reg);
    }

    if(addr == 0x04000500){
        return control.state.masterVol;
    }
    if(addr == 0x04000501){
        return control.raw >> 8;
    }
    if(addr == 0x04000504){
        return bias;
    }
    if(addr == 0x04000505){
        return bias >> 8;
    }

    return 0;
}

std::pair<double, double> nds::SoundController::getSample()
{
    double sl = 0.0;
    double sr = 0.0;
    for(int i = 0; i < 16; i++){
        sl += channels[i].getSampleL() * channels[i].getVolume();
        sr += channels[i].getSampleR() * channels[i].getVolume();
    }
    sl /= 16.0;
    sr /= 16.0;
    return {sl,sr};
}

void nds::SoundController::displaySoundChannels()
{
    #ifdef BUILD_DESKTOP
    ImGui::Begin("Sound Channels");
    if(ImGui::SliderInt("Number of Samples", &debugSamples, 10, 400)){
    }

    for(int i = 0; i < 16; i++){
        if(channels[i].xBuffer.size() != (size_t)debugSamples)
            channels[i].setNumDebugSamples(debugSamples);
    }

    for(int i = 0; i < 16; i++){
        std::string channelCheckbox = "##ChannelChb"+std::to_string(i);
        ImGui::Checkbox(channelCheckbox.c_str(), &channels[i].debugUnmute);
        ImGui::SameLine();
        channels[i].displayOscilloscope();
    }
    ImGui::End();
    #endif
}
