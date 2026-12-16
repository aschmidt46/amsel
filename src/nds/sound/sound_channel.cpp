#include "sound_channel.h"
#include "../bus.h"
#include <limits>
#include <string>

#ifdef BUILD_DESKTOP
#include "implot.h"
#endif

using namespace nds;

// ADPCM
static int32_t indexTable[8] = {-1,-1,-1,-1,2,4,6,8};
static int32_t adpcmTable[89] = {
    0x0007, 0x0008, 0x0009, 0x000A, 0x000B, 0x000C, 0x000D, 0x000E, 0x0010, 0x0011, 0x0013, 0x0015,
    0x0017, 0x0019, 0x001C, 0x001F, 0x0022, 0x0025, 0x0029, 0x002D, 0x0032, 0x0037, 0x003C, 0x0042,
    0x0049, 0x0050, 0x0058, 0x0061, 0x006B, 0x0076, 0x0082, 0x008F, 0x009D, 0x00AD, 0x00BE, 0x00D1,
    0x00E6, 0x00FD, 0x0117, 0x0133, 0x0151, 0x0173, 0x0198, 0x01C1, 0x01EE, 0x0220, 0x0256, 0x0292,
    0x02D4, 0x031C, 0x036C, 0x03C3, 0x0424, 0x048E, 0x0502, 0x0583, 0x0610, 0x06AB, 0x0756, 0x0812,
    0x08E0, 0x09C3, 0x0ABD, 0x0BD0, 0x0CFF, 0x0E4C, 0x0FBA, 0x114C, 0x1307, 0x14EE, 0x1706, 0x1954,
    0x1BDC, 0x1EA5, 0x21B6, 0x2515, 0x28CA, 0x2CDF, 0x315B, 0x364B, 0x3BB9, 0x41B2, 0x4844, 0x4F7E,
    0x5771, 0x602F, 0x69CE, 0x7462, 0x7FFF
};

static std::array<std::array<Word, 8>, 8> pulseTable = {{
    {0, 0, 0, 0, 0, 0, 0, 1},
    {0, 0, 0, 0, 0, 0, 1, 1},
    {0, 0, 0, 0, 0, 1, 1, 1},
    {0, 0, 0, 0, 1, 1, 1, 1},
    {0, 0, 0, 1, 1, 1, 1, 1},
    {0, 0, 1, 1, 1, 1, 1, 1},
    {0, 1, 1, 1, 1, 1, 1, 1},
    {1, 1, 1, 1, 1, 1, 1, 1},
}};

void nds::SoundChannel::onWrite(Word reg, Byte val)
{
    if(reg == 0){
        control.raw = (control.raw & 0xFFFFFF00) | (Word(val) & sndxcntMask);
    }
    else if(reg == 1){
        control.raw = (control.raw & 0xFFFF00FF) | ((Word(val) << 8) & sndxcntMask);
    }
    else if(reg == 2){
        control.raw = (control.raw & 0xFF00FFFF) | ((Word(val) << 16) & sndxcntMask);
    }
    else if(reg == 3){
        bool enabledBefore = control.state.startStatus;
        control.raw = (control.raw & 0x00FFFFFF) | ((Word(val) << 24) & sndxcntMask);
        if(!enabledBefore && control.state.startStatus){
            currentAddr = sourceAddr;
            oddADPCMSample = false;
            loopFirstADPCMSample = false;
            loopSaved = false;
            if(control.state.repeatMode == 0){
                remainingLength = -1; // manual: bis manuell gestoppt
            }
            else{
                remainingLength = length + loopStart;
            }
            reschedule();
        }
    }

    else if(reg == 4){
        sourceAddr = (sourceAddr & 0xFFFFFF00) | Word(val);
        sourceAddr &= ~0b11;
        currentAddr = sourceAddr;
    }
    else if(reg == 5){
        sourceAddr = (sourceAddr & 0xFFFF00FF) | (Word(val) << 8);
        currentAddr = sourceAddr;
    }
    else if(reg == 6){
        sourceAddr = (sourceAddr & 0xFF00FFFF) | (Word(val) << 16);
        currentAddr = sourceAddr;
    }
    else if(reg == 7){
        sourceAddr = (sourceAddr & 0x00FFFFFF) | ((Word(val) << 24) & 0x7FF'FFFF);
        currentAddr = sourceAddr;
    }

    else if(reg == 8){
        timer = (timer & 0xFF00) | HalfWord(val);
    }
    else if(reg == 9){
        timer = (timer & 0x00FF) | (HalfWord(val) << 8);
    }

    else if(reg == 0xA){
        loopStart = (loopStart & 0xFF00) | HalfWord(val);
    }
    else if(reg == 0xB){
        loopStart = (loopStart & 0x00FF) | (HalfWord(val) << 8);
    }

    else if(reg == 0xC){
        length = (length & 0xFFFFFF00) | Word(val);
    }
    else if(reg == 0xD){
        length = (length & 0xFFFF00FF) | (Word(val) << 8);
    }
    else if(reg == 0xE){
        length = (length & 0xFF00FFFF) | ((Word(val) << 16) & 0x3F'FFFF);
    }
}

Byte nds::SoundChannel::onRead(Word reg)
{
    if(reg == 0){
        return control.raw;
    }
    if(reg == 1){
        return control.raw >> 8;
    }
    if(reg == 2){
        return control.raw >> 16;
    }
    if(reg == 3){
        return control.raw >> 24;
    }

    return 0;
}

void nds::SoundChannel::clock()
{
    scheduled = false;
    switch(control.state.format){
        case 0:
            setSample(std::bit_cast<int8_t>(bus->bus7->readByte(currentAddr)) / 128.0f);
            currentAddr += 1;
            break;
        case 1:
            setSample(std::bit_cast<int16_t>(bus->bus7->readHalfWord(currentAddr)) / float(0x8000));
            currentAddr += 2;
            break;
        case 2:
            if(loopFirstADPCMSample){
                setSample(lastADPCM / float(0x8000));
                loopFirstADPCMSample = false;
            }
            else{
                setSample(getADPCMSample());
                if(oddADPCMSample) currentAddr++;
            }
            break;
        default:
            break;
    }
    // sample *= control.state.volMul / 128.0f;

    if(remainingLength > 0 && control.state.repeatMode != 0){
        switch(control.state.format){
            case 0:
            case 1:
                if(currentAddr % 4 == 0) remainingLength--;
                break;
            case 2:
                if((currentAddr % 4 == 0) && oddADPCMSample) remainingLength--;
                break;
            default:
                remainingLength--;
                break;
        }
    }

    oddADPCMSample = !oddADPCMSample;

    if(remainingLength == 0 && control.state.repeatMode == 1){
        remainingLength = length;
        currentAddr = sourceAddr + 4 * loopStart;
        lastTableIndex = tableIndexLoop;
        lastADPCM = adpcmLoop;
        oddADPCMSample = false;
        loopFirstADPCMSample = true;
    }

    if(control.state.startStatus && remainingLength != 0){
        reschedule();
    }
    else if(remainingLength == 0){
        control.state.startStatus = 0;
    }
}

void nds::SoundChannel::reschedule()
{
    if(!scheduled){
        scheduled = true;
        bus->scheduler->scheduleEvent({.timePoint = (0x10000u - timer) * 2, .type = NDSEVENT_ClockSoundChannel, .args = {.index = index}});
    }
}

void nds::SoundChannel::nextNoise()
{
    // X=X SHR 1, IF carry THEN Out=LOW, X=X XOR 6000h ELSE Out=HIGH
    const bool carry = (noiseX & 1) == ((noiseX >> 1) & 1);
    // noiseX = (noiseX & ~0x8000u) | (HalfWord(noiseX) << 15);
    noiseX >>= 1;
    if(carry){
        noiseX = noiseX ^ 0x6000;
        // noiseX = (noiseX & ~128u) | (HalfWord(noiseX) << 7);
    }
    setSample(carry ? 0.0f : 1.0f);
}

void nds::SoundChannel::nextPulse()
{
}

void nds::SoundChannel::setSample(const double next)
{
    if(debugUnmute) sample = next;

    if(ringBuffer.size() > 0){
        if(bufferIndex >= ringBuffer.size()){
            bufferIndex = 0;
        }
        ringBuffer[bufferIndex] = sample;
        bufferIndex++;
    }
}

float nds::SoundChannel::getADPCMSample()
{
    if(currentAddr == sourceAddr && !oddADPCMSample){
        lastADPCM = std::bit_cast<int16_t>(bus->bus7->readHalfWord(currentAddr));
        lastTableIndex = std::min(bus->bus7->readByte(currentAddr + 2) & 0x7F, 88);
        // currentAddr += 3; // extra byte kommt in clock() und durch oddADPCMSample == true
        // oddADPCMSample = true;
        return lastADPCM / float(0x8000);
    }
    else if(currentAddr < sourceAddr + 4){
        return lastADPCM / float(0x8000);
    }
    else{
        Byte data4bit = (bus->bus7->readByte(currentAddr) >> (oddADPCMSample ? 4 : 0)) & 0xF;
        int32_t diff = adpcmTable[lastTableIndex] / 8;
        if(data4bit & 1) diff += adpcmTable[lastTableIndex] / 4;
        if(data4bit & 2) diff += adpcmTable[lastTableIndex] / 2;
        if(data4bit & 4) diff += adpcmTable[lastTableIndex] / 1;

        if(data4bit & 8) lastADPCM = std::max(lastADPCM-diff, -0x7FFF);
        else lastADPCM = std::min(lastADPCM+diff, 0x7FFF);

        lastTableIndex = std::clamp(lastTableIndex + indexTable[data4bit & 7], 0, 88);

        if(remainingLength == length && ((currentAddr % 4 == 0) && !oddADPCMSample) && !loopSaved){
            adpcmLoop = lastADPCM;
            tableIndexLoop = lastTableIndex;
            loopSaved = true;
        }

        return lastADPCM / float(0x8000);
    }
}

float nds::SoundChannel::getVolume()
{
    // Auf floats nicht optimal
    return ((control.state.volMul / 128.0f) / getVolumeDiv()) * control.state.startStatus;
}

void nds::SoundChannel::displayOscilloscope()
{
    #ifdef BUILD_DESKTOP
    std::string channelName = "Channel "+std::to_string(index);
    if (ImPlot::BeginPlot(channelName.c_str(), ImVec2(-1,0), ImPlotFlags_NoLegend | ImPlotFlags_NoInputs)) {
        ImPlot::SetupAxes("sample", "amplitude");
        ImPlot::SetupAxisLimits(ImAxis_Y1, -1.0, +1.0, ImPlotCond_Always);
        ImPlot::SetupAxisLimits(ImAxis_X1, 0, xBuffer.size()-1, ImPlotCond_Always);
        ImPlot::PlotLine("Samples", xBuffer.data(), ringBuffer.data(), ringBuffer.size());
        ImPlot::EndPlot();
    }
    #endif
}

void nds::SoundChannel::setNumDebugSamples(int num)
{
    ringBuffer.resize(num);
    xBuffer.resize(num);
    for(int i = 0; i < num; i++){
        xBuffer[i] = i;
    }
}
