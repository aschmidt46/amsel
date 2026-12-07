#pragma once
#include "../bus_types.h"

namespace nds{

    class LCD;

    union DISPCAPCNT_T{
        struct{
            Word eva : 5;
            Word _unused0 : 3;
            Word evb : 5;
            Word _unused1 : 3;
            Word vramWriteBlock : 2;
            Word vramWriteOffset : 2;
            Word captureSize : 2;
            Word _unused2 : 2;
            Word sourceA : 1;
            Word sourceB : 1;
            Word vramReadOffset : 2;
            Word _unused3 : 1;
            Word captureSource : 2;
            Word captureEnable : 1;
        } state;
        Word raw;
    };

    constexpr Word dspcapMask = ~((7u << 5) | (7u << 13) | (3u << 22) | (1u << 28));

    class VideoCapture{
        DISPCAPCNT_T control{.raw = 0};
        LCD* lcd = nullptr;

        bool startCapture = false;

        HalfWord getPixelA(Word scanline, Word pixel);
        HalfWord getPixelB(Word scanline, Word pixel);

        void writeBack(HalfWord col, Word scanline, Word pixel);

        public:
        VideoCapture(){};
        VideoCapture(LCD* lcd) : lcd(lcd){};

        void onWrite(Word addr, Byte val);
        Byte onRead(Word addr);

        void capture(const Word scanline);
    };
}
