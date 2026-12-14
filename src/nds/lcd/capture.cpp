#include "capture.h"
#include "lcd.h"
#include "2d/ppu.h"
#include "3d/gpu.h"
#include <iostream>

using namespace nds;

const static std::array<std::pair<Word, Word>, 4> captureSize = {{
    {128,128}, {256,64}, {256,128}, {256,192}
}};

HalfWord nds::VideoCapture::getPixelA(Word scanline, Word pixel)
{
    Word bpp8 = 0;
    if(control.state.sourceA){
        bpp8 = lcd->engine3D.framebuffer[scanline * 256 + pixel];
    }
    else{
        auto p = (scanline >= 192 && lcd->engineB.framebufferOffset) ? lcd->engineB.lineBuffer[pixel] : lcd->engineA.lineBuffer[pixel];
        bpp8 = (0xFF << 24) | (Word(p.blue) << 16) | (Word(p.green) << 8) | Word(p.red);
    }
    // 8 bits pro farbe -> 5 bit plus alpha bit
    return ((bpp8 >> 3) & 31u) | ((bpp8 >> 6) & (31u << 5)) | (((bpp8 >> 9) & (31u << 10))) | (((bpp8 >> 24) > 0) << 15);
}

HalfWord nds::VideoCapture::getPixelB(Word scanline, Word pixel)
{
    if(control.state.sourceB){
        std::cout << "VIDEO CAPTURE FIFO NOT IMPLEMENTED\n";
        return 0;
    }
    else{
        const int pixelY = scanline + lcd->engineA.framebufferOffset * 192;
        int index = pixel + 256 * pixelY;
        Word vramBase = 0x06800000;
        if(lcd->engineA.LCDCONTROL.state.displayMode != 2){
            vramBase += 0x8000 * control.state.vramReadOffset;
        }
        Byte lower = lcd->readSyncedMemory(vramBase + 2 * index);
        Byte higher = lcd->readSyncedMemory(vramBase + 2 * index + 1);
        return lower | (HalfWord(higher) << 8);
    }
}

void nds::VideoCapture::writeBack(HalfWord col, Word scanline, Word pixel)
{
    // ... + 0x06000000
    Word offset = 0x800000 + 0x20000 * control.state.vramWriteBlock + control.state.vramWriteOffset * 0x8000; // A,B,C,D in LCDC (MST 0)
    offset += (scanline * 256 + pixel) * 2;

    if(!lcd->vramIsMapped(offset)) return;

    offset = lcd->getVramOffset(offset);
    lcd->vramSync[offset] = col;
    lcd->vramSync[offset + 1] = col >> 8;
    // cpu seitig
    lcd->vram[offset] = col;
    lcd->vram[offset + 1] = col >> 8;
}

void nds::VideoCapture::onWrite(Word addr, Byte val)
{
    if(addr == 0x04000064){
        control.raw = (control.raw & 0xFFFFFF00) | (val & dspcapMask);
    }
    else if(addr == 0x04000065){
        control.raw = (control.raw & 0xFFFF00FF) | ((Word(val) << 8) & dspcapMask);
    }
    else if(addr == 0x04000066){
        control.raw = (control.raw & 0xFF00FFFF) | ((Word(val) << 16) & dspcapMask);
    }
    else if(addr == 0x04000067){
        control.raw = (control.raw & 0x00FFFFFF) | ((Word(val) << 24) & dspcapMask);
    }
}

Byte nds::VideoCapture::onRead(Word addr)
{
    if(addr == 0x04000064){
        return control.raw;
    }
    if(addr == 0x04000065){
        return control.raw >> 8;
    }
    if(addr == 0x04000066){
        return control.raw >> 16;
    }
    if(addr == 0x04000067){
        return control.raw >> 24;
    }
    return 0;
}

static Word blendCap(Word ai, Word bi, Word aa, Word ba, Word eva, Word evb){
    return (
        ((ai * aa * eva) + (bi * ba * evb)) >> 4
    ) & 31u;
}

void nds::VideoCapture::capture(const Word scanline)
{
    if(scanline == 0 && control.state.captureEnable){
        startCapture = true;
    }

    const std::pair<Word, Word> &capSize = captureSize[control.state.captureSize];

    if(startCapture && scanline < capSize.second){
        for(Word i = 0; i < capSize.first; i++){
            HalfWord a = 0;
            HalfWord b = 0;
            if(control.state.captureSource != 1){
                a = getPixelA(scanline, i);
            }
            if(control.state.captureSource >= 1){
                b = getPixelB(scanline, i);
            }

            if(control.state.captureSource == 0){
                writeBack(a, scanline, i);
            }
            else if(control.state.captureSource == 1){
                writeBack(b, scanline, i);
            }
            else{
                Word ar = a & 31u;
                Word ag = (a >> 5) & 31u;
                Word ab = (a >> 10) & 31u;
                Word aa = a >> 15;
                Word br = b & 31u;
                Word bg = (b >> 5) & 31u;
                Word bb = (b >> 10) & 31u;
                Word ba = b >> 15;

                Word r = blendCap(ar, br, aa, ba, control.state.eva, control.state.evb);
                Word g = blendCap(ag, bg, aa, ba, control.state.eva, control.state.evb);
                Word b = blendCap(ab, bb, aa, ba, control.state.eva, control.state.evb);
                Word a = (aa && (control.state.eva > 0)) || (ba && (control.state.evb > 0));
                writeBack(r | (g << 5) | (b << 10) | (a << 15), scanline, i);
            }

        }
    }

    if(startCapture && scanline == 192){
        startCapture = false;
        control.state.captureEnable = 0;
    }
}
