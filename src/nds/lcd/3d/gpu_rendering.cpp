#include "gpu.h"
#include "../2d/ppu_registers.h"
#include "framework/global.h"
#include <iostream>

using namespace nds;

constexpr inline int64_t applyLinFactor(int64_t amin, int64_t amax, int64_t f){
        return amin + (((amax - amin) * f) >> 16);
};

constexpr inline void interpolateAttribs(const std::array<int32_t, 10> &vCur, const std::array<int32_t, 10> &vNext, const int factor, std::array<int32_t, 10> &result){
    for(int i = 3; i < 9; i++){
        result[i] = applyLinFactor(vCur[i], vNext[i], factor);
    }
}

constexpr inline void interpolateZW(const std::array<int32_t, 10> &vCur, const std::array<int32_t, 10> &vNext, const int factor, std::array<int32_t, 10> &result){
    result[9] = applyLinFactor(vCur[9], vNext[9], factor);
}

constexpr inline Word blendAlpha(const Word c, const Word o){
    // eigentlich in 5 bit, ich will aber nicht nochmal konvertieren
    const Word nr = (c) & 0xFF;
    const Word ng = (c >> 8) & 0xFF;
    const Word nb = (c >> 16) & 0xFF;
    const Word pa = (c >> 24) & 0xFF;

    const Word ored = (o) & 0xFF;
    const Word og = (o >> 8) & 0xFF;
    const Word ob = (o >> 16) & 0xFF;
    const Word oa = (o >> 24) & 0xFF;

    const Word r = ((nr * (pa + 1)) + ored*(255-pa)) >> 8;
    const Word g = ((ng * (pa + 1)) + og*(255-pa)) >> 8;
    const Word b = ((nb * (pa + 1)) + ob*(255-pa)) >> 8;
    const Word a = std::max(pa, oa);
    return r | (g << 8) | (b << 16) | (a << 24);
}

void nds::GPU::renderScanline(const int y)
{
    for(int x = 0; x < 256; x++){
        depthBuffer[x + y * 256] = clearDepth * 0x200;
        framebuffer[x + y * 256] = (clearColor.state.red << 3) | (clearColor.state.green << 11) | (clearColor.state.blue << 19) | (clearColor.state.alpha << 27);
        render.attributeBuffer[x].stencil = false;
        render.attributeBuffer[x].fogEnable = clearColor.state.fog;
        render.attributeBuffer[x].polygonID = clearColor.state.polyID;
    }

    for(auto &p : polyRamRender){
        if(y >= p.topY && y < p.bottomY){
            maybeAdvanceEdgeWalk(vertexRamRender, p, y);
            const Vertex& curL = vertexRamRender[p.vertices[p.curL]];
            const Vertex& nextL = vertexRamRender[p.vertices[p.nextL]];
            const Vertex& curR = vertexRamRender[p.vertices[p.curR]];
            const Vertex& nextR = vertexRamRender[p.vertices[p.nextR]];
            int xL = curL.screenX;
            int xR = curR.screenX;

            const int dyL = nextL.screenY - curL.screenY;
            const int dyR = nextR.screenY - curR.screenY;
            const int64_t yFactorL = dyL == 0 ? 0 : ((y - curL.screenY) << 16) / dyL; // screen space
            const int64_t divL = (0x10000-yFactorL) * nextL.w() + yFactorL * curL.w();
            const int64_t factorPL = divL > 0 ? (yFactorL * curL.w() << 16) / divL : 0;
            const int64_t yFactorR = dyR == 0 ? 0 : ((y - curR.screenY) << 16) / dyR;
            const int64_t divR = (0x10000-yFactorR) * nextR.w() + yFactorR * curR.w();
            const int64_t factorPR = divR > 0 ? (yFactorR * curR.w() << 16) / divR : 0;
    
            if(curL.screenY != nextL.screenY){
                xL = int64_t(curL.screenX) + int64_t(y - curL.screenY) * int64_t(nextL.screenX - curL.screenX) / int64_t(nextL.screenY - curL.screenY);
            }

            if(curR.screenY != nextR.screenY){
                xR = int64_t(curR.screenX) + int64_t(y - curR.screenY) * int64_t(nextR.screenX - curR.screenX) / int64_t(nextR.screenY - curR.screenY);
            }

            int inc = xR >= xL ? 1 : -1;

            int xLClamp = std::clamp(xL, -1, 257);
            int xRClamp = std::clamp(xR, -1, 257);

            interpolateAttribs(curL.attributes, nextL.attributes, factorPL, render.attributesL);
            interpolateAttribs(curR.attributes, nextR.attributes, factorPR, render.attributesR);

            if(!render.depthBufferingUseW){
                interpolateZW(curL.attributes, nextL.attributes, yFactorL, render.attributesL);
                interpolateZW(curR.attributes, nextR.attributes, yFactorR, render.attributesR);
            }

            for(int x = xLClamp; x != xRClamp + inc; x+= inc){
                if(x >= 0 && x < 256){
                    const int dx = xR - xL;
                    const int64_t xFactor = dx == 0 ? 0 : ((x - xL) << 16) / dx;
                    const int64_t d = (0x10000-xFactor) * render.attributesR[3] + xFactor * render.attributesL[3];
                    const int64_t factorP = d > 0 ? (xFactor * render.attributesL[3] << 16) / d : 0;

                    interpolateAttribs(render.attributesL, render.attributesR, factorP, render.attributesPixel);
                    if(!render.depthBufferingUseW){
                        interpolateZW(render.attributesL, render.attributesR, xFactor, render.attributesPixel);
                    }

                    if(p.attr.state.depthTestIsEqual){
                        int64_t diff = std::abs((render.depthBufferingUseW ? render.attributesPixel[3] : render.attributesPixel[9]) - depthBuffer[x + y * 256]);
                        if(diff > 0x200) continue; // "equal"
                    }
                    else{
                        if(depthBuffer[x + y * 256] < (render.depthBufferingUseW ? render.attributesPixel[3] : render.attributesPixel[9])) continue; // depth test (less)
                    }

                    uint32_t c = getColour(p, render.attributesPixel);
                    c = blendColour(p, c, render.attributesPixel);

                    if((c >> 24) == 0) continue;

                    // Schatten Polygone immer blenden?
                    if(p.attr.state.polygonMode == 3 || (DISP3DCNT.state.enableAlphaBlending && (c >> 24) < 0xFF && (framebuffer[x + y * 256] >> 24) > 0)){ // alpha blending
                        const Word o = framebuffer[x + y * 256];
                        c = blendAlpha(c, o);

                        render.attributeBuffer[x].fogEnable = render.attributeBuffer[x].fogEnable && p.attr.state.fogEnable;
                    }
                    else{
                        render.attributeBuffer[x].fogEnable = p.attr.state.fogEnable;
                    }

                    if(p.attr.state.polygonMode == 3 && p.attr.state.polygonID == 0){ // shadow mask
                        render.attributeBuffer[x].stencil = true;
                    }
                    else{
                        if(p.attr.state.polygonMode == 3 && (render.attributeBuffer[x].stencil || render.attributeBuffer[x].polygonID == p.attr.state.polygonID)) continue; // nur bei stencil=0 Schatten rendern
                        framebuffer[x + y * 256] = c;
                        render.attributeBuffer[x].fogEnable = p.attr.state.fogEnable;
                        render.attributeBuffer[x].polygonID = p.attr.state.polygonID;
                        // if(((c >> 24) == 0xFF) || p.attr.state.depthTranslucentSetNew){
                            if(render.depthBufferingUseW)
                                depthBuffer[x + y * 256] = render.attributesPixel[3];
                            else
                                depthBuffer[x + y * 256] = render.attributesPixel[9];
                        // }
                    }

                }
            }
        }
    }

    if(DISP3DCNT.state.fogMasterEnable){
        for(size_t x = 0; x < 256; x++){
            if(render.attributeBuffer[x].fogEnable){
                int32_t density = getFogDensity(depthBuffer[x + y * 256]);
                const Word col = framebuffer[x + y * 256];
                Word red = col & 0xFF;
                Word green = (col >> 8) & 0xFF;
                Word blue = (col >> 16) & 0xFF;
                Word alpha = (col >> 24) & 0xFF;
                red = ((fogColor.state.red << 3) * density + red * (128 - density)) >> 7;
                green = ((fogColor.state.green << 3) * density + green * (128 - density)) >> 7;
                blue = ((fogColor.state.blue << 3) * density + blue * (128 - density)) >> 7;
                alpha = ((fogColor.state.alpha << 3) * density + alpha * (128 - density)) >> 7;
                framebuffer[x + y * 256] = red | (green << 8) | (blue << 16) | (alpha << 24);
            }
        }
    }
}

int32_t nds::GPU::getFogDensity(int32_t depth)
{
    int j1 = 0, j2 = 0;
    for(int i = 0; i < 32; i++){
        if(fogDepthBoundary[i] > depth){
            // depth ist zwischen fogDepthBoundary[i-1] und fogDepthBoundary[i]
            j1 = i - 1;
            j2 = i;
            break;
        }
    }

    // depth >= fogDEpthBoundary[31] -> fogDensity[31]
    if(j1 == 0 && j2 == 0){
        return fogTable[31] & 0x7F;
    }
    // depth <= fogDEpthBoundary[0] -> fogDensity[0]
    else if(j1 < 0){
        return fogTable[0] & 0x7F;
    }
    // linear interpoliert zwischen j1 und j2
    else{
        const Word diff = (fogDepthBoundary[j2] - fogDepthBoundary[j1]);
        const float interpFactor = diff == 0 ? 0 : (float(depth) - fogDepthBoundary[j1]) / float(diff);
        const Word min = fogTable[j1] & 0x7F;
        const Word max = fogTable[j2] & 0x7F;
        return (min) + ((max - min) * interpFactor);
    }
}

void nds::GPU::recalculateFogDepthBoundary()
{
    const Word fogStep = (0x400 * 0x200) >> DISP3DCNT.state.fogDepthShift;
    for(int i = 0; i < 32; i++){
        fogDepthBoundary[i] = (fogOffset & 0x7FFF) * 0x200 + fogStep*(i+1);
    }
}

constexpr static uint32_t mix(const int index0, const int index1, const int weight0, const int weight1, const std::array<uint32_t,4> &cols){
    uint32_t r0 = cols[index0] & 0xFF;
    uint32_t g0 = (cols[index0] >> 8) & 0xFF;
    uint32_t b0 = (cols[index0] >> 16) & 0xFF;
    uint32_t a0 = (cols[index0] >> 24) & 0xFF;

    uint32_t r1 = cols[index1] & 0xFF;
    uint32_t g1 = (cols[index1] >> 8) & 0xFF;
    uint32_t b1 = (cols[index1] >> 16) & 0xFF;
    uint32_t a1 = (cols[index1] >> 24) & 0xFF;

    const int div = weight0 + weight1;

    uint8_t rr = (weight0 * r0 + weight1 * r1) / div;
    uint8_t rg = (weight0 * g0 + weight1 * g1) / div;
    uint8_t rb = (weight0 * b0 + weight1 * b1) / div;
    uint8_t ra = (weight0 * a0 + weight1 * a1) / div;

    return rr | (Word(rg) << 8) | (Word(rb) << 16) | (Word(ra) << 24);
}

constexpr static uint32_t compressedTexel(const std::array<uint32_t, 4> &cols, const uint32_t texel, const uint32_t mode){
    if(mode == 2){
        return cols[texel];
    }
    else if(mode == 0){
        if(texel < 3) return cols[texel];
        return 0; // transparent
    }
    else if(mode == 1){
        if(texel < 2) return cols[texel];
        else if(texel == 2){
            return mix(0,1,1,1, cols);
        }
        return 0; // transparent
    }
    else if(mode == 3){
        if(texel < 2) return cols[texel];
        else if(texel == 2){
            return mix(0,1,5,3, cols);
        }
        else return mix(0,1,3,5, cols);
    }
    return 0;
}

constexpr static uint32_t make32bitColour(const HalfWord colour, const uint8_t alpha){
    const uint8_t r = (colour & 0b11111) << 3;
    const uint8_t g = ((colour >> 5) & 0b11111) << 3;
    const uint8_t b = ((colour >> 10) & 0b11111) << 3;
    return r | (g << 8) | (b << 16) | (alpha << 24);
}

uint32_t nds::GPU::getColour(const Polygon &p, const std::array<int32_t, 10> &attribs)
{
    auto texelS = (attribs[7] >> 4);
    auto texelT = (attribs[8] >> 4);
    const auto sizeS = 8 << p.texParam.state.textureSSize;
    const auto sizeT = 8 << p.texParam.state.textureTSize;
    if(!p.texParam.state.repeatInS) texelS = std::clamp(texelS, 0, sizeS-1);
    if(!p.texParam.state.repeatInT) texelT = std::clamp(texelT, 0, sizeT-1);

    if(p.texParam.state.repeatInS){
        if(p.texParam.state.flipInS && (texelS & sizeS)){
            texelS = sizeS - 1 - (texelS & (sizeS - 1));
        }
        else{
            texelS &= sizeS - 1;
        }
    }

    if(p.texParam.state.repeatInT){
        if(p.texParam.state.flipInT && (texelT & sizeT)){
            texelT = sizeT - 1 - (texelT & (sizeT - 1));
        }
        else{
            texelT &= sizeT - 1;
        }
    }


    if(p.texParam.state.textureFormat == 0 || disableTextures){ // keine Textur
        return attribs[4] | (attribs[5] << 8) | (attribs[6] << 16) | ((p.attr.state.alpha << 3) << 24);
    }
    else if(p.texParam.state.textureFormat == 1){ // 3 bit alpha, 5 bit palette
        const Word texelIndex = texelS + texelT * (8 << p.texParam.state.textureSSize);
        const Word texelBytes = texelIndex;
        const Word texelAddr = (p.texParam.state.textureVramOffsetDiv8 << 3) + texelBytes;
        const Word textureSlot = texelAddr / 0x20000;
        if(textureRearPlane[textureSlot].ptr == nullptr || textureSlot >= 4) return 0;
        const Word textureOffset = texelAddr % 0x20000;
        const Word tx = *(textureRearPlane[textureSlot].ptr + textureOffset);
        const Word paletteIndex = (tx & 0b11111) + p.paletteBaseAddress * 8; // in Halbwort-Einheiten
        const Word preAlpha = (tx >> 5);
        const Word alpha = ((preAlpha * 4) + (preAlpha / 2)) << 3;
        // if(paletteIndex == 0 && p.texParam.state.colour0transparent) return 0;
        const Word paletteSlot = paletteIndex / 0x2000; // 16KiB (0x4000, 0x2000 Halbwörter)
        if(texturePalette[paletteSlot].ptr == nullptr || paletteSlot >= 6) return 0;
        const uint16_t colour = *(((uint16_t*)(texturePalette[paletteSlot].ptr) + (paletteIndex % 0x2000)));
        return make32bitColour(colour, alpha);
    }
    else if(p.texParam.state.textureFormat == 2){
        const Word texelIndex = texelS + texelT * (8 << p.texParam.state.textureSSize);
        const Word texelBytes = texelIndex / 4; // 2bbp * 4 = 1 byte
        const Word texelBits = texelIndex % 4;
        const Word texelAddr = (p.texParam.state.textureVramOffsetDiv8 << 3) + texelBytes;
        const Word textureSlot = texelAddr / 0x20000;
        if(textureRearPlane[textureSlot].ptr == nullptr || textureSlot >= 4) return 0;
        const Word textureOffset = texelAddr % 0x20000;
        const Word paletteIndex = (*(textureRearPlane[textureSlot].ptr + textureOffset) >> (texelBits * 2)) & 0b11;
        const Word palWithBase = paletteIndex + p.paletteBaseAddress * 4;
        if(paletteIndex == 0 && p.texParam.state.colour0transparent) return 0;
        const Word paletteSlot = palWithBase / 0x2000;
        if(texturePalette[paletteSlot].ptr == nullptr || paletteSlot >= 6) return 0;
        const uint16_t colour = *(((uint16_t*)(texturePalette[paletteSlot].ptr) + (palWithBase % 0x2000)));
        return make32bitColour(colour, 0xFF);
    }
    else if(p.texParam.state.textureFormat == 3){
        const Word texelIndex = texelS + texelT * (8 << p.texParam.state.textureSSize);
        const Word texelBytes = texelIndex / 2; // 4bbp * 2 = 1 byte
        const Word texelBits = texelIndex % 2;
        const Word texelAddr = (p.texParam.state.textureVramOffsetDiv8 << 3) + texelBytes;
        const Word textureSlot = texelAddr / 0x20000;
        if(textureRearPlane[textureSlot].ptr == nullptr || textureSlot >= 4) return 0;
        const Word textureOffset = texelAddr % 0x20000;
        const Word paletteIndex = (*(textureRearPlane[textureSlot].ptr + textureOffset) >> (texelBits * 4)) & 0xF;
        const Word palWithBase = paletteIndex + p.paletteBaseAddress * 8;
        if(paletteIndex == 0 && p.texParam.state.colour0transparent) return 0;
        const Word paletteSlot = palWithBase / 0x2000;
        if(texturePalette[paletteSlot].ptr == nullptr || paletteSlot >= 6) return 0;
        const uint16_t colour = *(((uint16_t*)(texturePalette[paletteSlot].ptr) + (palWithBase % 0x2000)));
        return make32bitColour(colour, 0xFF);
    }
    else if(p.texParam.state.textureFormat == 4){
        const Word texelIndex = texelS + texelT * (8 << p.texParam.state.textureSSize);
        const Word texelBytes = texelIndex;
        const Word texelAddr = (p.texParam.state.textureVramOffsetDiv8 << 3) + texelBytes;
        const Word textureSlot = texelAddr / 0x20000;
        if(textureRearPlane[textureSlot].ptr == nullptr || textureSlot >= 4) return 0;
        const Word textureOffset = texelAddr % 0x20000;
        const Word paletteIndex = *(textureRearPlane[textureSlot].ptr + textureOffset);
        const Word palWithBase = paletteIndex + p.paletteBaseAddress * 8;
        if(paletteIndex == 0 && p.texParam.state.colour0transparent) return 0;
        const Word paletteSlot = palWithBase / 0x2000;
        if(texturePalette[paletteSlot].ptr == nullptr || paletteSlot >= 6) return 0;
        const uint16_t colour = *(((uint16_t*)(texturePalette[paletteSlot].ptr) + (palWithBase % 0x2000)));
        return make32bitColour(colour, 0xFF);
    }
    else if(p.texParam.state.textureFormat == 5){
        const Word block = (texelS / 4) + (texelT / 4) * ((8 << p.texParam.state.textureSSize) / 4); // 4x4 block
        const Word blockAddr = (p.texParam.state.textureVramOffsetDiv8 << 3) + block * 4;
        const Word texelAddr = blockAddr + (texelT & 0b11);
        const Word textureSlot = texelAddr / 0x20000;
        if(textureRearPlane[textureSlot].ptr == nullptr || (textureSlot != 0 && textureSlot != 2)) return 0;
        const Word textureOffset = texelAddr % 0x20000;
        const Word texelVal = (*(textureRearPlane[textureSlot].ptr + textureOffset) >> (2 * (texelS & 0b11))) & 0b11;
        
        Word palAddr = (blockAddr % 0x20000) / 2;
        if(textureSlot == 2) palAddr += 0x10000; // Bei Slot 2 ist es im hinteren Teil
        if(textureRearPlane[1].ptr == nullptr) return 0;
        const HalfWord palIndexData = *(HalfWord*)(textureRearPlane[1].ptr + palAddr);
        const Word mode = palIndexData >> 14;
        const Word palOffset = ((palIndexData << 2) & 0xFFFF) + p.paletteBaseAddress * 16;

        const Word paletteSlot = palOffset / 0x4000;
        if(texturePalette[paletteSlot].ptr == nullptr || paletteSlot >= 6) return 0;

        const HalfWord* paletteStart = ((uint16_t*)((texturePalette[paletteSlot].ptr) + (palOffset % 0x4000))); // Achtung, palOffset ist in BYTES

        const std::array<uint32_t, 4> colours{make32bitColour(*(paletteStart), 0xFF), make32bitColour(*(paletteStart + 1), 0xFF), make32bitColour(*(paletteStart + 2), 0xFF), make32bitColour(*(paletteStart + 3), 0xFF)};
        return compressedTexel(colours, texelVal, mode);
    }
    else if(p.texParam.state.textureFormat == 6){
        const Word texelIndex = texelS + texelT * (8 << p.texParam.state.textureSSize);
        const Word texelBytes = texelIndex;
        const Word texelAddr = (p.texParam.state.textureVramOffsetDiv8 << 3) + texelBytes;
        const Word textureSlot = texelAddr / 0x20000;
        if(textureRearPlane[textureSlot].ptr == nullptr || textureSlot >= 4) return 0;
        const Word textureOffset = texelAddr % 0x20000;
        const Word tx = *(textureRearPlane[textureSlot].ptr + textureOffset);
        const Word paletteIndex = (tx & 0b111) + p.paletteBaseAddress * 8;
        const Word alpha = (tx >> 3) << 3;
        // if(paletteIndex == 0 && p.texParam.state.colour0transparent) return 0;
        const Word paletteSlot = paletteIndex / 0x2000;
        if(texturePalette[paletteSlot].ptr == nullptr || paletteSlot >= 6) return 0;
        const uint16_t colour = *(((uint16_t*)(texturePalette[paletteSlot].ptr) + (paletteIndex % 0x2000)));
        return make32bitColour(colour, alpha);
    }
    else if(p.texParam.state.textureFormat == 7){
        const Word texelIndex = texelS + texelT * (8 << p.texParam.state.textureSSize);
        const Word texelAddr = (p.texParam.state.textureVramOffsetDiv8 << 3) + 2 * texelIndex;
        const Word textureSlot = texelAddr / 0x20000;
        if(textureRearPlane[textureSlot].ptr == nullptr || textureSlot >= 4) return 0;
        const Word textureOffset = texelAddr % 0x20000;
        const HalfWord colour = *((uint16_t*)(textureRearPlane[textureSlot].ptr + textureOffset));
        return make32bitColour(colour, 0xFF * (colour >> 15));
    }
    return 0;
}

uint32_t nds::GPU::blendColour(const Polygon &p, const uint32_t c, const std::array<int32_t, 10> &attribs)
{
    uint32_t r = (c >> 2) & 0x3F;
    uint32_t g = (c >> 10) & 0x3F;
    uint32_t b = (c >> 18) & 0x3F;
    uint32_t a = (c >> 26) & 0x3F;
    if(p.attr.state.polygonMode == 0){
        r = ((r+1)*((attribs[4] >> 2)+1)-1) >> 6;
        g = ((g+1)*((attribs[5] >> 2)+1)-1) >> 6;
        b = ((b+1)*((attribs[6] >> 2)+1)-1) >> 6;
        a = ((a+1)*(((p.attr.state.alpha) << 1)+1)-1) >> 6;
    }
    else if(p.attr.state.polygonMode == 1 || p.attr.state.polygonMode == 3){
        if(a == 0) { r = attribs[4] >> 2; } else if(a == 31) { r = r; } else { r = (r * a + (attribs[4] >> 2)*(63 - a)) >> 6; }
        if(a == 0) { g = attribs[5] >> 2; } else if(a == 31) { g = g; } else { g = (g * a + (attribs[5] >> 2)*(63 - a)) >> 6; }
        if(a == 0) { b = attribs[6] >> 2; } else if(a == 31) { b = b; } else { b = (b * a + (attribs[6] >> 2)*(63 - a)) >> 6; }
        a = p.attr.state.alpha << 1;
    }
    else if(p.attr.state.polygonMode == 2){
            HalfWord rs = *(HalfWord*)(toonTable.data() + 2*(attribs[4] >> 3));
            HalfWord gs = rs;
            HalfWord bs = rs;
            rs &= 31;
            rs <<= 1;
            gs = (gs >> 5) & 31;
            gs <<= 1;
            bs = (bs >> 10) & 31;
            bs <<= 1;
            r = ((r + 1)*(rs+1)-1) >> 6;
            g = ((g + 1)*(gs+1)-1) >> 6;
            b = ((b + 1)*(bs+1)-1) >> 6;
            a = ((a+1)*((p.attr.state.alpha << 1)+1)-1) >> 6;
            if(DISP3DCNT.state.polygonAttrShading){
                r = std::min(r+rs, 63u);
                g = std::min(g+gs, 63u);
                b = std::min(b+bs, 63u);
            }
    }
    return (r << 2) | (g << 10) | (b << 18) | (a << 26);
}

uint32_t nds::GPU::fetchTexel(const Polygon &p, int32_t s, int32_t t)
{
    return 0;
}
