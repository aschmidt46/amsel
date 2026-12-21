#include "ppu.h"
#include "framework/stringlib.h"
#include "gba/arm/bus_types.h"
#include "ppu_registers.h"
#include <algorithm>
#include <iostream>
#include <array>
#include <utility>
#include "../lcd.h"

using namespace nds;

template<typename T, size_t N> // Insertion Sort für EIN Element in bereits sortiertes Array
void insertIntoSorted(std::array<T, N> &sorted, const T &element, size_t &oldSize){
    sorted[oldSize] = element;
    size_t i = oldSize;
    oldSize++;
    while(i > 0 && sorted[i] < sorted[i-1]){
        std::swap(sorted[i], sorted[i-1]);
        i--;
    }
}

WINDOW_ACTIVES_T PPU::getActives(int window){
    HalfWord currentWindowHW = 0;
    if(window < 2)
        currentWindowHW = WININ.raw;
    else
        currentWindowHW = WINOUT.raw;

    size_t offset = 0;
    if(window % 2 != 0)
        offset = 8;
    
    currentWindowHW >>= offset;

    return WINDOW_ACTIVES_T{
        .enableBG0 = (currentWindowHW & 1) > 0,
        .enableBG1 = (currentWindowHW & 2) > 0,
        .enableBG2 = (currentWindowHW & 4) > 0,
        .enableBG3 = (currentWindowHW & 8) > 0,
        .enableObj = (currentWindowHW & 16) > 0,
        .enableSpecialFX = (currentWindowHW & 32) > 0
    };
}

WINDOW_ACTIVES_T PPU::getActives()
{
    WINDOW_ACTIVES_T actives = WINDOW_ACTIVES_T{.enableBG0 = true, .enableBG1 = true, .enableBG2 = true, .enableBG3 = true, .enableObj = true, .enableSpecialFX = true};
    
    if(LCDCONTROL.state.displayWin0 || LCDCONTROL.state.displayWin1 || LCDCONTROL.state.displayObjWindow){
        actives = getActives(2); // Win outside
        if(LCDCONTROL.state.displayObjWindow && insideObjectWindow) actives = getActives(3);
        if(LCDCONTROL.state.displayWin1 && insideWindow1()) actives = getActives(1);
        if(LCDCONTROL.state.displayWin0 && insideWindow0()) actives = getActives(0);
    }

    return actives;
}

bool PPU::insideWindow0(){
    if(WINDOW_0_H.state.leftMost > WINDOW_0_H.state.rightMostPlus1
        && (currentCycle < WINDOW_0_H.state.rightMostPlus1 || currentCycle >= WINDOW_0_H.state.leftMost)
        && currentScanline >= WINDOW_0_V.state.topMost && currentScanline < WINDOW_0_V.state.bottomMostPlus1
    ){
        return true;
    }
    return currentCycle >= WINDOW_0_H.state.leftMost && currentCycle < WINDOW_0_H.state.rightMostPlus1
    && currentScanline >= WINDOW_0_V.state.topMost && currentScanline < WINDOW_0_V.state.bottomMostPlus1;
}

bool PPU::insideWindow1(){
    if(WINDOW_1_H.state.leftMost > WINDOW_1_H.state.rightMostPlus1
        && (currentCycle < WINDOW_1_H.state.rightMostPlus1 || currentCycle >= WINDOW_1_H.state.leftMost)
        && currentScanline >= WINDOW_1_V.state.topMost && currentScanline < WINDOW_1_V.state.bottomMostPlus1
    ){
        return true;
    }
    return currentCycle >= WINDOW_1_H.state.leftMost && currentCycle < WINDOW_1_H.state.rightMostPlus1
    && currentScanline >= WINDOW_1_V.state.topMost && currentScanline < WINDOW_1_V.state.bottomMostPlus1;
}

bool PPU::hasTargetA(int index){
    switch(index){
        case 0:
            return SPECIAL_EFFECTS.state.targetA_obj;
        case 1:
            return SPECIAL_EFFECTS.state.targetA_bg0;
        case 2:
            return SPECIAL_EFFECTS.state.targetA_bg1;
        case 3:
            return SPECIAL_EFFECTS.state.targetA_bg2;
        case 4:
            return SPECIAL_EFFECTS.state.targetA_bg3;
        case 5:
            return SPECIAL_EFFECTS.state.targetA_bd;
        default:
            return false;
    }
}

bool PPU::hasTargetB(int index){
    switch(index){
        case 0:
            return SPECIAL_EFFECTS.state.targetB_obj;
        case 1:
            return SPECIAL_EFFECTS.state.targetB_bg0;
        case 2:
            return SPECIAL_EFFECTS.state.targetB_bg1;
        case 3:
            return SPECIAL_EFFECTS.state.targetB_bg2;
        case 4:
            return SPECIAL_EFFECTS.state.targetB_bg3;
        case 5:
            return SPECIAL_EFFECTS.state.targetB_bd;
        default:
            return false;
    }
}

uint32_t *PPU::accessFramebuffer()
{
    return lcd->framebuffer + framebufferOffset*256*192;
}

void PPU::renderScanline()
{
    currentCycle = 0;
    if(currentScanline < 192){
        detectSpritesOnScanline();
        PIXEL_T (PPU::*fun)() = nullptr;
        switch(LCDCONTROL.state.bgMode){
            case 0:
                fun = &PPU::drawPixelMode0;
                break;
            case 1:
                fun = &PPU::drawPixelMode1;
                break;
            case 2:
                fun = &PPU::drawPixelMode2;
                break;
            case 3:
                fun = &PPU::drawPixelMode3;
                break;
            case 4:
                fun = &PPU::drawPixelMode4;
                break;
            case 5:
                fun = &PPU::drawPixelMode5;
                break;
            case 6:
                fun = &PPU::drawPixelMode6; // ------------------------------------------------------------ ACHTUNG
                break;
        }

        // Warten auf 3D thread
        if(LCDCONTROL.state.bg0_use3d && !isB){
            size_t currentCount = lcd->lineCount3D.load();
            while(currentCount <= currentScanline){
                lcd->lineCount3D.wait(currentCount);
                currentCount = lcd->lineCount3D.load();
            }
        }

        const auto bd = getBackdrop();
        for(currentCycle = 0; currentCycle < 256; currentCycle++){

            layerOrderSize = 1;
            layerOrder[0] = bd;
            auto output = (this->*fun)();
            lineBuffer[currentCycle] = output;
            // setPixel(currentCycle, currentScanline + 192 * framebufferOffset, output.red, output.green, output.blue);
            
            if(currentCycle == debugX && currentScanline == debugY){
                debugPixel = output;
            }

            if(mosaicBgXCounter == 0){
                mosaicBgXCurrent += MOSAIC.getBgH();
                mosaicBgXCounter = MOSAIC.getBgH();
            }
            mosaicBgXCounter--;
            if(mosaicObjXCounter == 0){
                mosaicObjXCurrent += MOSAIC.getObjH();
                mosaicObjXCounter = MOSAIC.getObjH();
            }
            mosaicObjXCounter--;
    
            // Affine bg matrix
            for(int i = 0; i < 2; i++){
                BG_REFERENCE_LINE_X[i] += sign_extend_n_32(BG_PA[i], 16);
                BG_REFERENCE_LINE_Y[i] += sign_extend_n_32(BG_PC[i], 16);
            }
        }
        if(LCDCONTROL.state.displayMode == 0){
            for(currentCycle = 0; currentCycle < 256; currentCycle++){
                setPixel(currentCycle, currentScanline + 192 * framebufferOffset, 255, 255, 255);
            }
        }
        else if(LCDCONTROL.state.displayMode == 2){
            for(currentCycle = 0; currentCycle < 256; currentCycle++){
                auto out = drawPixelLCDC();
                setPixel(currentCycle, currentScanline + 192 * framebufferOffset, out.red, out.green, out.blue);
            }
        }
        else{
            for(currentCycle = 0; currentCycle < 256; currentCycle++){
                setPixel(currentCycle, currentScanline + 192 * framebufferOffset, lineBuffer[currentCycle].red, lineBuffer[currentCycle].green, lineBuffer[currentCycle].blue);
            }
        }
    }
}

void PPU::onHBlank()
{
    if(currentScanline < 192){
        // dmx, dmy increment affine bg
        for(int i = 0; i < 2; i++){
            BG_REFERENCE_X[i] += sign_extend_n_32(BG_PB[i], 16);
            BG_REFERENCE_Y[i] += sign_extend_n_32(BG_PD[i], 16);

            BG_REFERENCE_LINE_X[i] = BG_REFERENCE_X[i];
            BG_REFERENCE_LINE_Y[i] = BG_REFERENCE_Y[i];
        }
    }
}

void PPU::onVBlank()
{
    for(int i = 0; i < 2; i++){
        // 20.8 bit signed
        Word refX = 0x0FFFFFFF & ((Word(BG_DXH[i]) << 16) | BG_DXL[i]);
        Word refY = 0x0FFFFFFF & ((Word(BG_DYH[i]) << 16) | BG_DYL[i]);
        
        BG_REFERENCE_X[i] = sign_extend_n_32(refX, 28);
        BG_REFERENCE_Y[i] = sign_extend_n_32(refY, 28);

        BG_REFERENCE_LINE_X[i] = BG_REFERENCE_X[i];
        BG_REFERENCE_LINE_Y[i] = BG_REFERENCE_Y[i];
    }
}

void PPU::increment()
{
    currentCycle = 0;

    mosaicBgXCurrent = 0;
    mosaicBgXCounter = 0;
    mosaicObjXCurrent = 0;
    mosaicObjXCounter = 0;

    currentScanline++;

    if(mosaicBgYCounter == 0){
        mosaicBgYCurrent += MOSAIC.getBgV();
        mosaicBgYCounter = MOSAIC.getBgV();
    }
    mosaicBgYCounter--;
    if(mosaicObjYCounter == 0){
        mosaicObjYCurrent += MOSAIC.getObjV();
        mosaicObjYCounter = MOSAIC.getObjV();
    }
    mosaicObjYCounter--;

    if(currentScanline >= 263){
        currentScanline = 0;

        mosaicBgYCurrent = 0;
        mosaicBgYCounter = 0;
        mosaicObjYCurrent = 0;
        mosaicObjYCounter = 0;
    }
}

Word PPU::getVCount(){
    return currentScanline;
}

// Shape, Size -> sizeX, sizeY in px
constexpr std::array<std::array<std::pair<size_t, size_t>, 4>, 3> spriteShapeSizeTable = {{
    {std::pair{8,8}, std::pair{16,16},std::pair{32,32}, std::pair{64,64}},
    {std::pair{16,8}, std::pair{32,8}, std::pair{32,16}, std::pair{64,32}},
    {std::pair{8,16}, std::pair{8,32}, std::pair{16,32}, std::pair{32,64}}
}};

Word getBitmapObjAddress(bool mapping, bool dimension, bool boundary1D, Word tileNumber){
    if(mapping){
        return tileNumber * (boundary1D ? 256 : 128);
    }
    else{
        const Word maskX = dimension ? 0x1F : 0x0F;
        return (tileNumber & maskX) * 0x10 + (tileNumber & ~maskX) * 0x80;
    }
}

// in Bytes
Word getBitmapStride(bool mapping, bool dimension, Word spriteDim){
    if(mapping){
        return spriteDim * 2;
    }
    else{
        return (dimension ? 512 : 256);
    }
}

namespace nds{
    std::pair<size_t, size_t> getCenter(int x, int y, int sizeX, int sizeY){
        return std::pair<size_t, size_t>{x + (sizeX / 2), y + (sizeY / 2)};
    }
}

void PPU::detectSpritesOnScanline(){
    this->oamAttribsCurrentLineSize = 0;
    const int y = currentScanline;

    // sicher?
    OAMAttribs* oamMap = (OAMAttribs*)this->oamAttribsSync.data();
    // Rückwärtsiteration fixt die Sprite Priorität, nochmal anschauen
    constexpr int oamSize = 128;
    for(int i = oamSize-1; i >= 0; i--){
        OAMAttribs current = oamMap[i];
        auto [sizeX, sizeY] = spriteShapeSizeTable[current.attr0.state.spriteShape][current.attr1.state.spriteSize];
        (void)sizeX;
        int yStart = current.attr0.state.yCoord;
        int extraSize = 0;
        if(current.attr0.state.objectMode == 3){ // affine doppelt so groß
            yStart -= sizeY;
            extraSize = sizeY;
        }
        const int yEnd = current.attr0.state.yCoord + sizeY + extraSize;
        if((yStart <= y && yEnd > y) || (yStart > 192 && (yEnd - 256) > y)){
            //push
            insertIntoSorted(oamAttribsCurrentLine, current, oamAttribsCurrentLineSize);
        }
    }
}

bool PPU::spriteCollidesCurrentPixel(const OAMAttribs &current){
    const int x = currentCycle;
    const int y = currentScanline;

    auto [sizeX, sizeY] = spriteShapeSizeTable[current.attr0.state.spriteShape][current.attr1.state.spriteSize];
    int xStart = current.attr1.state.xCoord;
    int yStart = current.attr0.state.yCoord;
    int extraX = 0;
    int extraY = 0;
    if(current.attr0.state.objectMode == 3){ // affine doppelt so groß
        xStart -= sizeX;
        extraX = sizeX;

        yStart -= sizeY;
        extraY = sizeY;
    }
    const int xEnd = current.attr1.state.xCoord + sizeX + extraX;
    const int yEnd = current.attr0.state.yCoord + sizeY + extraY;
    return
        ((yStart <= y && yEnd > y) || (yStart > 192 && (yEnd - 256) > y))
        && ((xStart <= x && xEnd > x) || (xStart > 256 && (xEnd - 512) > x));
}

void PPU::drawSprites(){
    PIXEL_T result;
    result.priority = 99;
    result.layerIndex = 0;
    bool spriteMappingMode1D = LCDCONTROL.state.ObjCharVRAMMapping;
    insideObjectWindow = false;
    spriteAlphaOverride = false;


    const OAMAttribs* oamMap = this->oamAttribsCurrentLine.data();
    const size_t oamSize = oamAttribsCurrentLineSize;

    for(size_t i = 0; i < oamSize; i++){
        if(spriteCollidesCurrentPixel(oamMap[i])){
            bool currentSpriteHasOverride = false;
            bool useSpriteAsObjWindow = false;
            const OAMAttribs sprite = oamMap[i];
            const Word y = sprite.attr0.state.mosaic > 0 ? mosaicObjYCurrent : currentScanline;

            if(sprite.attr0.state.objectMode == 2){
                // versteckt
                continue;
            }
            if(sprite.attr0.state.gfxMode == 1)
                currentSpriteHasOverride = true;
            else if(sprite.attr0.state.gfxMode == 0)
                currentSpriteHasOverride = false;
            else if(sprite.attr0.state.gfxMode == 2)
                useSpriteAsObjWindow = true;
    
            const bool bpp8 = sprite.attr0.state.colorMode;
            const Word tileOffset =  bpp8 ? 0x40 : 0x20;
            int spriteX = sprite.attr1.state.xCoord;
            if(spriteX > 256)
                spriteX -= 512;
            int spriteY = sprite.attr0.state.yCoord;
            if(spriteY > 192)
                spriteY -= 256;
            auto [sizeX, sizeY] = spriteShapeSizeTable[sprite.attr0.state.spriteShape][sprite.attr1.state.spriteSize];
            const Word sizeXHalf = sizeX / 2 - 1;
            const Word sizeYHalf = sizeY / 2 - 1;

            Word tileSizeX = sizeX / 8;
            const Word tileSizeY = sizeY / 8;
            Word xOffset;
            Word yOffset;

            // Affine sprite oder 2x affine sprite
            if(sprite.attr0.state.objectMode == 1 || sprite.attr0.state.objectMode == 3){
                auto [centerX, centerY] = getCenter(spriteX, spriteY, sizeX, sizeY);
                if(sprite.attr0.state.objectMode == 3){
                    centerX += sizeXHalf;
                    centerY += sizeYHalf;
                }
                const Word affineIndex = sprite.attr1.state.affineIndex;
                const AffineAttribs affineMatrix = *(((AffineAttribs*)this->oamAttribsSync.data()) + affineIndex);

                xOffset = sizeXHalf + ((int(centerX - currentCycle) * affineMatrix.pa + int(centerY - y) * affineMatrix.pb) >> 8);
                yOffset = sizeYHalf + ((int(centerX - currentCycle) * affineMatrix.pc + int(centerY - y) * affineMatrix.pd) >> 8);
                
                // Ist aus irgendeinem Grund gespiegelt
                xOffset = sizeX - xOffset - 1;
                yOffset = sizeY - yOffset - 1;
            }
            else{
                xOffset = currentCycle - spriteX;
                yOffset = y - spriteY;
            }

            // Außerhalb von Sprite, wichtig bei affinen
            if(xOffset >= sizeX || yOffset >= sizeY)
                continue;
    
            const Word baseTileIndex = sprite.attr2.state.baseTileIndex;
    
            const Word paletteBank = sprite.attr2.state.paletteBank; // nur in 4bbp modus
    
            Byte* vRamTiles = lcd->vramSync.data() + lcd->getVramOffset(isB ? 0x600000 : 0x400000); // Offset zu 0x06000000
    
            Word currentTileX = xOffset / 8;
            Word currentTileY = yOffset / 8;

            // Nur nicht affine Sprites!
            const bool flipH = sprite.attr0.state.objectMode == 0 && sprite.attr1.state.getHorizontalFlip();
            const bool flipV = sprite.attr0.state.objectMode == 0 && sprite.attr1.state.getVerticalFlip();

            if(flipH){
                currentTileX = tileSizeX - 1 - currentTileX;
            }
            if(flipV){
                currentTileY = tileSizeY - 1 - currentTileY;
            }
            const Word inTileX = xOffset % 8;
            const Word inTileY = yOffset % 8;
            Word boundary = 0x20; // 32
        
            if(!spriteMappingMode1D){
                tileSizeX = bpp8 ? 16 : 32; // 32 Tiles in Folge, dann kommt die nächste Zeile
            }
            else if(spriteMappingMode1D && LCDCONTROL.state.tileObj1DBoundary == 1) boundary = 64;
            else if(spriteMappingMode1D && LCDCONTROL.state.tileObj1DBoundary == 2) boundary = 128;
            else if(spriteMappingMode1D && LCDCONTROL.state.tileObj1DBoundary == 3) boundary = 256;

            Byte pixel = 0;
            HalfWord colorLow, colorHigh;

            if(sprite.attr0.state.gfxMode == 0b11){ // bitmap obj
                // std::cout << "found bitmap obj\n";
                if(LCDCONTROL.state.bitmapObjMapping && LCDCONTROL.state.bitmapObj2DDimension) continue; // reserved
                const Word tileStartAddr = getBitmapObjAddress(LCDCONTROL.state.bitmapObjMapping, LCDCONTROL.state.bitmapObj2DDimension, LCDCONTROL.state.bitmapObj1DBoundary, sprite.attr2.state.baseTileIndex);
                const Word bitmapX = flipH ? sizeX - xOffset - 1 : xOffset;
                const Word bitmapY = flipV ? sizeY - yOffset - 1 : yOffset;
                const Word stride = getBitmapStride(LCDCONTROL.state.bitmapObjMapping, LCDCONTROL.state.bitmapObj2DDimension, sizeX);
                const Byte* pixelAddr = vRamTiles + tileStartAddr + 2 * bitmapX + bitmapY * stride;
                if(pixelAddr >= lcd->vramSync.data() + lcd->vramSync.size()) continue;
                colorLow = *pixelAddr;
                colorHigh = *(pixelAddr + 1);
                pixel = colorHigh >> 7;
            }
            else{
                const Word tileIndex = currentTileX + currentTileY * tileSizeX;
            
                const Word tileWidthByte = bpp8 ? 8 : 4;
            
                Byte* tileStart = vRamTiles + boundary * baseTileIndex + tileOffset * tileIndex;
            
                const Word verticalFactor = flipV ? -1 : 1;
                const Word horizontalFactor = flipH ? -1 : 1;
            
                const Word verticalWidth = flipV ? 7 * tileWidthByte : 0;
                const Word horizontalWidth = flipH ? (bpp8 ? 7 : 3) : 0;
            
                const Word bitWidthInTile = bpp8 ? inTileX : inTileX / 2;
            
                // 8px x 4 bit = 32 bit = 4 byte, bei 8bbp 8 byte
                const Word pixelIndex = (verticalWidth + verticalFactor * inTileY * tileWidthByte) + (horizontalWidth + horizontalFactor * bitWidthInTile);
                if(tileStart + pixelIndex >= lcd->vramSync.data() + lcd->vramSync.size())
                    continue;
                pixel = *(tileStart + pixelIndex);
                if(!bpp8){
                    if((inTileX & 1) ^ flipH) pixel >>= 4;
                    pixel &= 0xF;
                }
            }
            
            Byte paletteIndex =  bpp8 ? pixel : pixel | (paletteBank << 4);

            if(sprite.attr0.state.gfxMode == 0b11){}
            else if(LCDCONTROL.state.useOBJExtendedPalettes & bpp8 && objExtendedPalette.ptr != nullptr){
                colorLow = objExtendedPalette.ptr[2 * Word(paletteIndex) + sprite.attr2.state.paletteBank * 0x200];
                colorHigh = objExtendedPalette.ptr[2 * Word(paletteIndex) + sprite.attr2.state.paletteBank * 0x200 + 1];
            }
            else{
                colorLow = paletteRamSync[2 * Word(paletteIndex) + 0x200]; // Byte adressiert, palette Bank von Sprites offset um 0x200
                colorHigh = paletteRamSync[2 * Word(paletteIndex) + 0x201];
            }
            HalfWord color = colorLow | (colorHigh << 8);
            Byte red = color & 0b11111;
            Byte green = (color >> 5) & 0b11111;
            Byte blue = (color >> 10) & 0b11111;
            if(sprite.attr2.state.priority <= result.priority){ // Immer, auch bei durchsichtigen Pixeln Mosaic und Prio überschreiben
                // result.priority = sprite.attr2.state.priority;
                result.mosaic = sprite.attr0.state.mosaic > 0;
            }
            if(pixel > 0){
                if(useSpriteAsObjWindow)
                    insideObjectWindow = true;
                else if(sprite.attr2.state.priority <= result.priority){
                    result = {.pixel = pixel, .red = Byte(red << 3), .green = Byte(green << 3), .blue = Byte(blue << 3), .priority = (Byte)sprite.attr2.state.priority, .layerIndex = 0, .mosaic = sprite.attr0.state.mosaic > 0};
                    spriteAlphaOverride = currentSpriteHasOverride;
                }
            }
        }
    }

    if(!latchedObj.mosaic || !result.mosaic || (mosaicObjXCounter == 0)){
        latchedObj = result;
    }
}

// https://www.coranac.com/tonc/text/regbg.htm
// screen entry index für tile-coord paar
Word PPU::seIndexFast(Word tx, Word ty, BGCNT_T bgcnt)
{
    Word n = tx + ty * 32;
    if(tx >= 32)
        n += 0x03E0;
    if(ty >= 32 && (bgcnt.state.screenSize)==3)
        n += 0x0400;
    return n;
}


constexpr std::array<std::pair<Word, Word>, 4> regularBgrSizes = {std::pair{256,256}, std::pair{512,256}, std::pair{256,512}, std::pair{512,512}};
constexpr std::array<std::pair<Word, Word>, 4> affineBgrSizes =  {std::pair{128,128}, std::pair{256,256}, std::pair{512,512}, std::pair{1024,1024}};
constexpr std::array<std::pair<Word, Word>, 4> bitmapBgrSizes =  {std::pair{128,128}, std::pair{256,256}, std::pair{512,256}, std::pair{512,512}};

template <bool isAffine, bool bpp8, bool extended>
void PPU::drawBG(const int index)
{
    const BGCNT_T &CONTROL = BG_CNT[index];
    const int affineIndex = index - 2;
    const bool affineWrapping = CONTROL.state.DisplayAreaOverflowBG2BG3;
    const bool isBitmap = extended && CONTROL.state.colorsPalettes; // 256 color und direct color

    PIXEL_T result;
    result.priority = 99;
    result.layerIndex = index + 1;
    const int pixelX = currentCycle;
    const int pixelY = CONTROL.state.mosaic > 0 ? mosaicBgYCurrent : currentScanline;
//    Memory	0600:0000	0600:4000	0600:8000	0600:C000
// charblock        0	        1	        2	        3
// screenblock	0	…	7	8	…	15	16	…	23	24	…	31

    const Word screenblockSize = isBitmap  ? 0x4000 : 0x800;
    const Word chrblockSize = 0x4000;
    const Word screenBaseBlock = CONTROL.state.screenBaseBlock + (isB || isBitmap ? 0 : (LCDCONTROL.state.screenBase * 32));
    const Word characterBaseBlock = CONTROL.state.CHRBaseBlock + (isB || isBitmap ? 0 : (LCDCONTROL.state.characterBase * 4));
    auto [bgrX, bgrY] = isAffine ? (
            isBitmap ? bitmapBgrSizes[CONTROL.state.screenSize] : affineBgrSizes[CONTROL.state.screenSize]
    ) : regularBgrSizes[CONTROL.state.screenSize];
    bool skipPixel = !lcd->vramIsMapped((isB ? 0x200000 : 0) + (screenBaseBlock * screenblockSize)) || !lcd->vramIsMapped((isB ? 0x200000 : 0) + (characterBaseBlock * chrblockSize));
    Byte* entries = lcd->vramSync.data() + lcd->getVramOffset(isB ? 0x200000 : 0) + (screenBaseBlock * screenblockSize); // BG Vram bei 0x06000000 (A) und 0x06200000 (B)
    Byte* chrEntries = lcd->vramSync.data() + lcd->getVramOffset(isB ? 0x200000 : 0) + (characterBaseBlock * chrblockSize);
    const Word tileWidth = bpp8 ? 0x40 : 0x20;
    const Word tileWidthByte = bpp8 ? 8 : 4;
    Word mapX;
    Word mapY;

    if(isAffine){

        mapX = BG_REFERENCE_LINE_X[affineIndex] >> 8;
        mapY = BG_REFERENCE_LINE_Y[affineIndex] >> 8;

        if(affineWrapping){
            mapX %= bgrX;
            mapY %= bgrY;
        }
        else if(mapX < 0 || mapX >= bgrX || mapY < 0 || mapY >= bgrY){
            if(!CONTROL.state.mosaic || mosaicBgXCounter == 0)
                latchedBg[index] = result;
            return;
        }

    }
    else{
        mapX = pixelX + (this->BG_X_OFFSET[index] & 0x1FF);
        mapY = pixelY + (this->BG_Y_OFFSET[index] & 0x1FF);
        mapX %= bgrX;
        mapY %= bgrY;
    }

    Word tileCoordX = mapX / 8;
    Word tileCoordY = mapY / 8;

    Word sbb = isAffine ? tileCoordX + tileCoordY * (bgrX / 8) : seIndexFast(tileCoordX, tileCoordY, CONTROL);
    Word inTileX = mapX % 8;
    Word inTileY = mapY % 8;
    Word screenIndex = sbb;
    bool entries16Bit = (isAffine && (extended && !CONTROL.state.colorsPalettes)) || !isAffine; // Spezialfall extended mit 16bit bgmap
    const Word screenEntrySize = entries16Bit ? 2 : 1;
    Byte entryLow = entries[screenIndex * screenEntrySize];
    Byte entryHigh = !entries16Bit ? 0 : entries[screenIndex * screenEntrySize + 1];
    ScreenEntry entry;
    entry.raw = entryLow | (HalfWord(entryHigh) << 8);
    Word tileID = !entries16Bit ? entryLow : entry.state.TileID;
    Byte* tileStart = chrEntries + tileWidth * tileID;
    // Flipping:
    bool flipH = !isAffine && entry.state.flipHorizontal;
    bool flipV = !isAffine && entry.state.flipVertical;

    const Word verticalFactor =     flipV ? -1 : 1;
    const Word horizontalFactor =   flipH ? -1 : 1;

    const Word verticalWidth = flipV ? 7 * tileWidthByte : 0;
    const Word horizontalWidth = flipH ? (bpp8 ? 7 : 3) : 0;

    const Word bitWidthInTile = bpp8 ? inTileX : inTileX / 2;

    // 8px x 4 bit = 32 bit = 4 byte, bei 8bbp 8 byte
    const Word pixelIndex = (verticalWidth + verticalFactor * inTileY * tileWidthByte) + (horizontalWidth + horizontalFactor * bitWidthInTile);
    if(!isBitmap){
        if(tileStart + pixelIndex >= lcd->vramSync.data() + lcd->vramSync.size()){
            if(!CONTROL.state.mosaic || mosaicBgXCounter == 0)
                latchedBg[index] = result;
            return;
        }
    }
    Byte pixel = *(tileStart + pixelIndex);
    if(!bpp8){
        if((inTileX & 1) ^ flipH) pixel >>= 4;
        pixel &= 0xF;
    }
    Byte paletteIndex =  bpp8 ? pixel : pixel | (entry.state.paletteBank << 4);
    HalfWord colorLow, colorHigh;
    Word exPaletteIndex = index;
    if(CONTROL.state.DisplayAreaOverflowBG2BG3){
        if(index == 0) exPaletteIndex = 2;
        else if(index == 1) exPaletteIndex = 3;
    }
    if(isBitmap){
        if(CONTROL.state.CHRBaseBlock & 1){ // direct color
            colorLow = entries[(mapY * bgrX + mapX) * 2];
            colorHigh = entries[(mapY * bgrX + mapX) * 2 + 1];
            pixel = colorHigh >> 7; // alpha bit
        }
        else{ // 256 color
            Byte p = entries[mapY * bgrX + mapX];
            pixel = p;
            colorLow = paletteRamSync[2 * Word(p)]; // Byte adressiert
            colorHigh = paletteRamSync[2 * Word(p) + 1];
        }
    }
    else if(LCDCONTROL.state.useBGExtendedPalettes && bpp8 && bgExtendedPalette[exPaletteIndex].ptr != nullptr){
        colorLow = bgExtendedPalette[exPaletteIndex].ptr[2 * Word(paletteIndex) + entry.state.paletteBank * 0x200]; // Byte adressiert
        colorHigh = bgExtendedPalette[exPaletteIndex].ptr[2 * Word(paletteIndex) + entry.state.paletteBank * 0x200 + 1];
    }
    else{
        colorLow = paletteRamSync[2 * Word(paletteIndex)]; // Byte adressiert
        colorHigh = paletteRamSync[2 * Word(paletteIndex) + 1];
    }
    HalfWord color = colorLow | (colorHigh << 8);
    Byte red = color & 0b11111;
    Byte green = (color >> 5) & 0b11111;
    Byte blue = (color >> 10) & 0b11111;
    if(skipPixel) pixel = 0;
    if(pixel > 0)
        result = {.pixel = pixel, .red = Byte(red << 3), .green = Byte(green << 3), .blue = Byte(blue << 3), .priority = (Byte)CONTROL.state.BGPriority, .layerIndex = Byte(index + 1)};

    if(!CONTROL.state.mosaic || mosaicBgXCounter == 0)
        latchedBg[index] = result;
}

PIXEL_T PPU::getBackdrop(){
    HalfWord colorLow = paletteRamSync[0];
    HalfWord colorHigh = paletteRamSync[1];
    HalfWord color = colorLow | (colorHigh << 8);
    Byte red = color & 0b11111;
    Byte green = (color >> 5) & 0b11111;
    Byte blue = (color >> 10) & 0b11111;
    return PIXEL_T{
        .pixel = 0,
        .red = Byte(red << 3),
        .green = Byte(green << 3),
        .blue = Byte(blue << 3),
        .priority = 9,
        .layerIndex = 5
    };
}

PIXEL_T PPU::blend(PIXEL_T &p1, PIXEL_T &p2){
    Word coefA = std::min((unsigned int)ALPHA_BLENDING.state.coefA, 16u);
    Word coefB = std::min((unsigned int)ALPHA_BLENDING.state.coefB, 16u);
    Word shift = 4;
    if(p1.from3D){
        // Formeln aus gbatek addendum
        coefA = (p1.alpha >> 3) + 1;
        coefB = 32 - coefA;
        // nötig, weil 2d blending nur 4 bit koeffizienten nutzt
        shift = 5;
    }
    PIXEL_T res = p1;
    p1.red >>= 3; p1.green >>= 3; p1.blue >>= 3;
    p2.red >>= 3; p2.green >>= 3; p2.blue >>= 3;
    Word red = (Word(p1.red) * coefA + Word(p2.red) * coefB + 8u) >> shift;
    Word green = (Word(p1.green) * coefA + Word(p2.green) * coefB + 8u) >> shift;
    Word blue = (Word(p1.blue) * coefA + Word(p2.blue) * coefB + 8u) >> shift;
    res.red = std::min(red << 3, 255u);
    res.green = std::min(green << 3, 255u);
    res.blue = std::min(blue << 3, 255u);
    return res;
}

PIXEL_T PPU::brighten(const PIXEL_T &p){
    Word coef = std::min((unsigned int)BRIGHTNESS_FADE.state.coef, 16u);
    PIXEL_T res = p;
    res.red >>= 3; res.green >>= 3; res.blue >>= 3;
    res.red += ((31 - res.red) * coef + 8) / 16;
    res.green += ((31 - res.green) * coef + 8) / 16;
    res.blue += ((31 - res.blue) * coef + 8) / 16;
    res.red <<= 3; res.green <<= 3; res.blue <<= 3;
    return res;
}

PIXEL_T PPU::darken(const PIXEL_T &p){
    Word coef = std::min((unsigned int)BRIGHTNESS_FADE.state.coef, 16u);
    PIXEL_T res = p;
    res.red >>= 3; res.green >>= 3; res.blue >>= 3;
    res.red -= (res.red * coef + 7) / 16;
    res.green -= (res.green * coef + 7) / 16;
    res.blue -= (res.blue * coef + 7) / 16;
    res.red <<= 3; res.green <<= 3; res.blue <<= 3;
    return res;
}

PIXEL_T PPU::setColorFromLayerOrder(const WINDOW_ACTIVES_T &actives)
{
    PIXEL_T output_color = layerOrder[layerOrderSize - 1]; // Backdrop ist immer enthalten
    PIXEL_T target_a = layerOrder[layerOrderSize - 1];
    PIXEL_T target_b{.priority = 99, .layerIndex = 99};

    if(layerOrderSize > 1){
        target_b = layerOrder[layerOrderSize - 2];
    }

    mixFinalColor(actives, target_a, target_b, output_color);

    return output_color;
}

void PPU::mixFinalColor(const WINDOW_ACTIVES_T &actives, PIXEL_T &targetA, PIXEL_T &targetB, PIXEL_T &output)
{
    // target a ist transparenter sprite
    if(actives.enableSpecialFX || (spriteAlphaOverride && targetA.layerIndex == 0 && hasTargetB(targetB.layerIndex))){
        if(spriteAlphaOverride && targetA.layerIndex == 0 && hasTargetB(targetB.layerIndex)){
            output = blend(targetA, targetB);
        }
        else if(SPECIAL_EFFECTS.state.specialEffect == 1 && hasTargetA(targetA.layerIndex) && hasTargetB(targetB.layerIndex)){
            output = blend(targetA, targetB);
        }
        else if(SPECIAL_EFFECTS.state.specialEffect == 2 && hasTargetA(targetA.layerIndex)){
            output = brighten(targetA);
        }
        else if(SPECIAL_EFFECTS.state.specialEffect == 3 && hasTargetA(targetA.layerIndex)){
            output = darken(targetA);
        }
    }
}

bool PPU::hasFrame() {
    bool tmp = hasframe;
    hasframe = false;
    return tmp;
}

void PPU::setPixel(int x, int y, uint32_t cr, uint32_t cg, uint32_t cb)
{
    int index = (x + 256 * y);
    uint32_t ucr = cr >> 2;
    uint32_t ucg = cg >> 2;
    uint32_t ucb = cb >> 2;
    if(masterBright.state.mode > 0 && masterBright.state.mode < 3){
        const Word factor = std::min(Word(16), Word(masterBright.state.factor));
        if(masterBright.state.mode == 1){
            ucr += ((63-ucr) * factor) >> 4;
            ucg += ((63-ucg) * factor) >> 4;
            ucb += ((63-ucb) * factor) >> 4;
        }
        else{
            ucr -= (ucr * factor) >> 4;
            ucg -= (ucg * factor) >> 4;
            ucb -= (ucb * factor) >> 4;
        }
    }
    ucr <<= 2; ucg <<= 2; ucb <<= 2;
    #ifndef BUILD_LIBRETRO_CORE
    uint32_t col = (255 << 24) | (cb << 16) | (cg << 8) | (cr);
    uint32_t colFrame = (255 << 24) | (ucb << 16) | (ucg << 8) | (ucr);
    #else
    uint32_t col = (255 << 24) | (cb) | (cg << 8) | (cr << 16);
    uint32_t colFrame = (255 << 24) | (ucb) | (ucg << 8) | (ucr << 16);
    #endif
    lcd->backBuffer[index] = colFrame;
    if(isB){
        lcd->captureLineB[x] = col;
    }
    else{
        lcd->captureLineA[x] = col;
    }
}


// Pixel Reihenfolge: https://raddad772.github.io/2025/01/02/notes-on-GBA-PPU-windows-and-blending.html
PIXEL_T PPU::drawPixelMode0() {

    this->drawSprites(); // Für Obj Window zuerst
    WINDOW_ACTIVES_T actives = getActives();

    for(int i = 3; i >= 1; i--){
        if(displayBG(i) && actives.bgActive(i)){
            if(BG_CNT[i].state.colorsPalettes)
                drawBG<false, true, false>(i);
            else drawBG<false, false, false>(i);
            if(latchedBg[i].priority < 99)
                insertIntoSorted(layerOrder, latchedBg[i], layerOrderSize);
        }
    }

    if(displayBG(0) && actives.bgActive(0)){
        if(!LCDCONTROL.state.bg0_use3d || isB){
            if(BG_CNT[0].state.colorsPalettes)
                drawBG<false, true, false>(0);
            else drawBG<false, false, false>(0);
            if(latchedBg[0].priority < 99)
                insertIntoSorted(layerOrder, latchedBg[0], layerOrderSize);
        }
        else{
            PIXEL_T bg;
            uint32_t c = gpu->framebuffer[currentCycle + currentScanline * 256];
            bg.from3D = true;
            bg.alpha = c >> 24;
            bg.layerIndex = 1;
            bg.red = c;
            bg.green = c >> 8;
            bg.blue = c >> 16;
            bg.pixel = c >> 24;
            bg.priority = BG_CNT[0].state.BGPriority;
            if(bg.priority < 99 && bg.pixel > 0){
                insertIntoSorted(layerOrder, bg, layerOrderSize);
            }
        }
    }

    if(actives.enableObj && LCDCONTROL.state.displayOBJ){
        insertIntoSorted(layerOrder, latchedObj, layerOrderSize); // höchste prio
    }

    return setColorFromLayerOrder(actives);
}

PIXEL_T PPU::drawPixelMode1() {

    this->drawSprites(); // Für Obj Window zuerst
    WINDOW_ACTIVES_T actives = getActives();

    //affine
    if(displayBG(3) && actives.bgActive(3)){
        drawBG<true, true, false>(3);
        if(latchedBg[3].priority < 99)
            insertIntoSorted(layerOrder, latchedBg[3], layerOrderSize);
    }

    for(int i = 2; i >= 1; i--){
        if(displayBG(i) && actives.bgActive(i)){
            if(BG_CNT[i].state.colorsPalettes)
                drawBG<false, true, false>(i);
            else drawBG<false, false, false>(i);
            if(latchedBg[i].priority < 99)
                insertIntoSorted(layerOrder, latchedBg[i], layerOrderSize);
        }
    }

    if(displayBG(0) && actives.bgActive(0)){
        if(!LCDCONTROL.state.bg0_use3d || isB){
            if(BG_CNT[0].state.colorsPalettes)
                drawBG<false, true, false>(0);
            else drawBG<false, false, false>(0);
            if(latchedBg[0].priority < 99)
                insertIntoSorted(layerOrder, latchedBg[0], layerOrderSize);
        }
        else{
            PIXEL_T bg;
            uint32_t c = gpu->framebuffer[currentCycle + currentScanline * 256];
            bg.layerIndex = 1;
            bg.from3D = true;
            bg.alpha = c >> 24;
            bg.red = c;
            bg.green = c >> 8;
            bg.blue = c >> 16;
            bg.pixel = c >> 24;
            bg.priority = BG_CNT[0].state.BGPriority;
            if(bg.priority < 99 && bg.pixel > 0){
                insertIntoSorted(layerOrder, bg, layerOrderSize);
            }
        }
    }

    if(actives.enableObj && LCDCONTROL.state.displayOBJ){
        insertIntoSorted(layerOrder, latchedObj, layerOrderSize); // höchste prio
    }

    return setColorFromLayerOrder(actives);
}

PIXEL_T PPU::drawPixelMode2() {

    this->drawSprites(); // Für Obj Window zuerst
    WINDOW_ACTIVES_T actives = getActives();

    //affine
    if(displayBG(3) && actives.bgActive(3)){
        drawBG<true, true, false>(3);
        if(latchedBg[3].priority < 99)
            insertIntoSorted(layerOrder, latchedBg[3], layerOrderSize);
    }

    if(displayBG(2) && actives.bgActive(2)){
        drawBG<true, true, false>(2);
        if(latchedBg[2].priority < 99)
            insertIntoSorted(layerOrder, latchedBg[2], layerOrderSize);
    }

    // 1 und 0 sind Text
    for(int i = 1; i >= 1; i--){
        if(displayBG(i) && actives.bgActive(i)){
            if(BG_CNT[i].state.colorsPalettes)
                drawBG<false, true, false>(i);
            else drawBG<false, false, false>(i);
            if(latchedBg[i].priority < 99)
                insertIntoSorted(layerOrder, latchedBg[i], layerOrderSize);
        }
    }

    if(displayBG(0) && actives.bgActive(0)){
        if(!LCDCONTROL.state.bg0_use3d || isB){
            if(BG_CNT[0].state.colorsPalettes)
                drawBG<false, true, false>(0);
            else drawBG<false, false, false>(0);
            if(latchedBg[0].priority < 99)
                insertIntoSorted(layerOrder, latchedBg[0], layerOrderSize);
        }
        else{
            PIXEL_T bg;
            uint32_t c = gpu->framebuffer[currentCycle + currentScanline * 256];
            bg.layerIndex = 1;
            bg.from3D = true;
            bg.alpha = c >> 24;
            bg.red = c;
            bg.green = c >> 8;
            bg.blue = c >> 16;
            bg.pixel = c >> 24;
            bg.priority = BG_CNT[0].state.BGPriority;
            if(bg.priority < 99 && bg.pixel > 0){
                insertIntoSorted(layerOrder, bg, layerOrderSize);
            }
        }
    }

    if(actives.enableObj && LCDCONTROL.state.displayOBJ){
        insertIntoSorted(layerOrder, latchedObj, layerOrderSize); // höchste prio
    }

    return setColorFromLayerOrder(actives);
}

PIXEL_T PPU::drawPixelMode3() {
    this->drawSprites(); // Für Obj Window zuerst
    WINDOW_ACTIVES_T actives = getActives();

    //affine ---------------------------------------------------------------------- EXTENDED ??????
    if(displayBG(3) && actives.bgActive(3)){
        drawBG<true, true, true>(3);
        if(latchedBg[3].priority < 99)
            insertIntoSorted(layerOrder, latchedBg[3], layerOrderSize);
    }

    for(int i = 2; i >= 1; i--){
        if(displayBG(i) && actives.bgActive(i)){
            if(BG_CNT[i].state.colorsPalettes)
                drawBG<false, true, false>(i);
            else drawBG<false, false, false>(i);
            if(latchedBg[i].priority < 99)
                insertIntoSorted(layerOrder, latchedBg[i], layerOrderSize);
        }
    }

    if(displayBG(0) && actives.bgActive(0)){
        if(!LCDCONTROL.state.bg0_use3d || isB){
            if(BG_CNT[0].state.colorsPalettes)
                drawBG<false, true, false>(0);
            else drawBG<false, false, false>(0);
            if(latchedBg[0].priority < 99)
                insertIntoSorted(layerOrder, latchedBg[0], layerOrderSize);
        }
        else{
            PIXEL_T bg;
            uint32_t c = gpu->framebuffer[currentCycle + currentScanline * 256];
            bg.layerIndex = 1;
            bg.from3D = true;
            bg.alpha = c >> 24;
            bg.red = c;
            bg.green = c >> 8;
            bg.blue = c >> 16;
            bg.pixel = c >> 24;
            bg.priority = BG_CNT[0].state.BGPriority;
            if(bg.priority < 99 && bg.pixel > 0){
                insertIntoSorted(layerOrder, bg, layerOrderSize);
            }
        }
    }

    if(actives.enableObj && LCDCONTROL.state.displayOBJ){
        insertIntoSorted(layerOrder, latchedObj, layerOrderSize); // höchste prio
    }

    return setColorFromLayerOrder(actives);
}

PIXEL_T PPU::drawPixelMode4() {
    this->drawSprites(); // Für Obj Window zuerst
    WINDOW_ACTIVES_T actives = getActives();

    //affine ---------------------------------------------------------------------- EXTENDED ??????
    if(displayBG(3) && actives.bgActive(3)){
        drawBG<true, true, true>(3);
        if(latchedBg[3].priority < 99)
            insertIntoSorted(layerOrder, latchedBg[3], layerOrderSize);
    }

    if(displayBG(2) && actives.bgActive(2)){
        drawBG<true, true, false>(2);
        if(latchedBg[2].priority < 99)
            insertIntoSorted(layerOrder, latchedBg[2], layerOrderSize);
    }

    for(int i = 1; i >= 1; i--){
        if(displayBG(i) && actives.bgActive(i)){
            if(BG_CNT[i].state.colorsPalettes)
                drawBG<false, true, false>(i);
            else drawBG<false, false, false>(i);
            if(latchedBg[i].priority < 99)
                insertIntoSorted(layerOrder, latchedBg[i], layerOrderSize);
        }
    }

    if(displayBG(0) && actives.bgActive(0)){
        if(!LCDCONTROL.state.bg0_use3d || isB){
            if(BG_CNT[0].state.colorsPalettes)
                drawBG<false, true, false>(0);
            else drawBG<false, false, false>(0);
            if(latchedBg[0].priority < 99)
                insertIntoSorted(layerOrder, latchedBg[0], layerOrderSize);
        }
        else{
            PIXEL_T bg;
            uint32_t c = gpu->framebuffer[currentCycle + currentScanline * 256];
            bg.layerIndex = 1;
            bg.from3D = true;
            bg.alpha = c >> 24;
            bg.red = c;
            bg.green = c >> 8;
            bg.blue = c >> 16;
            bg.pixel = c >> 24;
            bg.priority = BG_CNT[0].state.BGPriority;
            if(bg.priority < 99 && bg.pixel > 0){
                insertIntoSorted(layerOrder, bg, layerOrderSize);
            }
        }
    }

    if(actives.enableObj && LCDCONTROL.state.displayOBJ){
        insertIntoSorted(layerOrder, latchedObj, layerOrderSize); // höchste prio
    }

    return setColorFromLayerOrder(actives);
}

PIXEL_T PPU::drawPixelMode5() {
    this->drawSprites(); // Für Obj Window zuerst
    WINDOW_ACTIVES_T actives = getActives();

    //affine ---------------------------------------------------------------------- EXTENDED ??????
    if(displayBG(3) && actives.bgActive(3)){
        drawBG<true, true, true>(3);
        if(latchedBg[3].priority < 99)
            insertIntoSorted(layerOrder, latchedBg[3], layerOrderSize);
    }

    //affine ---------------------------------------------------------------------- EXTENDED ??????
    if(displayBG(2) && actives.bgActive(2)){
        drawBG<true, true, true>(2);
        if(latchedBg[2].priority < 99)
            insertIntoSorted(layerOrder, latchedBg[2], layerOrderSize);
    }

    // 1 und 0 sind Text
    for(int i = 1; i >= 1; i--){
        if(displayBG(i) && actives.bgActive(i)){
            if(BG_CNT[i].state.colorsPalettes)
                drawBG<false, true, false>(i);
            else drawBG<false, false, false>(i);
            if(latchedBg[i].priority < 99)
                insertIntoSorted(layerOrder, latchedBg[i], layerOrderSize);
        }
    }

    if(displayBG(0) && actives.bgActive(0)){
        if(!LCDCONTROL.state.bg0_use3d || isB){
            if(BG_CNT[0].state.colorsPalettes)
                drawBG<false, true, false>(0);
            else drawBG<false, false, false>(0);
            if(latchedBg[0].priority < 99)
                insertIntoSorted(layerOrder, latchedBg[0], layerOrderSize);
        }
        else{
            PIXEL_T bg;
            uint32_t c = gpu->framebuffer[currentCycle + currentScanline * 256];
            bg.layerIndex = 1;
            bg.from3D = true;
            bg.alpha = c >> 24;
            bg.red = c;
            bg.green = c >> 8;
            bg.blue = c >> 16;
            bg.pixel = c >> 24;
            bg.priority = BG_CNT[0].state.BGPriority;
            if(bg.priority < 99 && bg.pixel > 0){
                insertIntoSorted(layerOrder, bg, layerOrderSize);
            }
        }
    }

    if(actives.enableObj && LCDCONTROL.state.displayOBJ){
        insertIntoSorted(layerOrder, latchedObj, layerOrderSize); // höchste prio
    }

    return setColorFromLayerOrder(actives);
}

PIXEL_T nds::PPU::drawPixelMode6(){
    PIXEL_T bg2 = {.pixel = 1, .red = Byte(0), .green = Byte(255), .blue = Byte(0), .priority = (Byte)BG_CNT[2].state.BGPriority, .layerIndex = 3};

    
    return bg2;
}

PIXEL_T nds::PPU::drawPixelLCDC()
{
    const int pixelY = currentScanline;// + framebufferOffset * 192;
    int index = currentCycle + 256 * pixelY;
    Word vramBase = 0x06800000 + LCDCONTROL.state.vramBlock * 0x20000;
    Byte lower = lcd->readSyncedMemory(vramBase + 2 * index);
    Byte higher = lcd->readSyncedMemory(vramBase + 2 * index + 1);
    HalfWord pixel = HalfWord(lower) | (HalfWord(higher) << 8);
    HalfWord red = pixel & 0b11111;
    HalfWord green = (pixel >> 5) & 0b11111;
    HalfWord blue = (pixel >> 10) & 0b11111;
    PIXEL_T bg2 = {.pixel = 1, .red = Byte(red << 3), .green = Byte(green << 3), .blue = Byte(blue << 3), .priority = (Byte)BG_CNT[2].state.BGPriority, .layerIndex = 3};

    return bg2;
}
