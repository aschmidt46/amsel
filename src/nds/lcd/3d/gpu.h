#pragma once
#include "../../bus_types.h"
#include "gpu_types.h"
#include <vector>
#include <stack>
#include "plf_queue.h"
#include <atomic>

namespace nds{
    class SharedBus;
    struct PIXEL_T;
    // ACHTUNG, aktuell setze ich GXFIFO IRQ nur einmal, nicht durchgehend (bleibt gesetzt, bis Bedingung falsch)
    // Idee: gpu_geometry.cpp und gpu_rendering.cpp, Threading später
    struct GPUSlotAllocation{
        Byte* ptr = nullptr;
        int allocatedTo = 0;
    };

    typedef uint32_t OutCode;
    constexpr OutCode OUT_INSIDE = 0;
    constexpr OutCode OUT_LEFT = 1;
    constexpr OutCode OUT_RIGHT = 2;
    constexpr OutCode OUT_BOTTOM = 4;
    constexpr OutCode OUT_TOP = 8;
    constexpr OutCode OUT_NEAR = 16;
    constexpr OutCode OUT_FAR = 32;

    class GPU{

        size_t& getSP();
        std::array<mat4x4, 32>& getStack();

        struct { // alle stacks haben ZUSÄTZLICH noch eine "current" matrix
            size_t projectionSP = 0;
            size_t coordinateSP = 0; // auch für vector
            size_t textureSP = 0;
            std::array<mat4x4, 32> projection = {};
            std::array<mat4x4, 32> coordinate = {}; // aka position
            std::array<mat4x4, 32> directional = {}; // aka vector
            std::array<mat4x4, 32> texture = {};

            mat4x4 currentProjection = mat4x4::identity();
            mat4x4 currentCoordinate = mat4x4::identity();
            mat4x4 currentDirection = mat4x4::identity();
            mat4x4 currentTexture = mat4x4::identity();

            mat4x4* current = &currentProjection;
        } matrixStack;

        // Zustand Geometrie engine
        struct {
            bool manualTranslucentPolygonYSorting = false; 
            bool depthBufferingUseW = false; // sonst z
            int mtxMode = 0;
            POLYGON_ATTR_T nextPolygonAttr = {.raw=0};
            POLYGON_ATTR_T polygonAttr = {.raw=0};
            int primitiveType = 0;
            vec4 p; // letzter Vertex
            union{
                struct{
                    HalfWord red : 5;
                    HalfWord green : 5;
                    HalfWord blue : 5;
                    HalfWord _unused : 1;
                } state;
                HalfWord raw;
            } colour; // direkt
            int16_t nextS = 0;
            int16_t nextT = 0;
            TEXIMAGE_PARAM_T currentTexParam = {.raw = 0};
            Word paletteBaseAddress = 0;
            int32_t Nx = 0; // mit 9 bit frac
            int32_t Ny = 0;
            int32_t Nz = 0;
            std::array<Light, 4> lights;
            ReflectionColors reflection;
        } geometry;

        inline uint16_t circularIncrement(const uint16_t cur, const Polygon &p, int inc) const{
            return (cur + inc + p.numVertices) % p.numVertices;
        }
        inline void maybeAdvanceEdgeWalk(const std::vector<Vertex> &vram, Polygon &p, const int currentY){
            while(currentY >= vram[p.vertices[p.nextL]].screenY && p.curL != p.bottom){
                p.curL = p.nextL;
                p.nextL = circularIncrement(p.curL, p, -1);
            }

            while(currentY >= vram[p.vertices[p.nextR]].screenY && p.curR != p.bottom){
                p.curR = p.nextR;
                p.nextR = circularIncrement(p.curR, p, 1);
            }
        }

        uint32_t getColour(const Polygon &p, const std::array<int32_t, 10> &attribs);
        uint32_t blendColour(const Polygon &p, const uint32_t c, const std::array<int32_t, 10> &attribs);
        uint32_t fetchTexel(const Polygon &p, int32_t s, int32_t t);

        // Zustand rendering engine
        struct {
            std::array<int32_t, 10> attributesL;
            std::array<int32_t, 10> attributesR;
            std::array<int32_t, 10> attributesPixel;
            bool manualTranslucentPolygonYSorting = false; 
            bool depthBufferingUseW = false; // sonst z/w
            std::array<PixelAttribute,256> attributeBuffer{};
        } render;

        union {
            struct{
                Word x1 : 8;
                Word y1 : 8;
                Word x2 : 8;
                Word y2 : 8;
            } state;
            Word raw = 0;
        } viewport;
        int viewportTop = 0;
        int viewportBottom = 191;

        SharedBus* bus = nullptr;

        // sind bereits transformiert
        std::vector<Vertex> vertexRam;
        std::vector<Polygon> polyRam;
        int vertexIndex = 0;
        Polygon currentPolygon = {};
        std::array<Vertex, 10> currentPolyVertices = {};
        std::array<uint16_t, 10> currentPolyIndices = {};
        size_t triangleCounter = 0;
        void addVertex(const Vertex &v);
        bool polygonInViewport(const Polygon &p);
        static OutCode computeOutCode(const int32_t x, const int32_t y, const int32_t z, const int32_t w);
        int clipPolygon(std::array<Vertex, 10> &out);
        int clipPlanes(const int planeDim, const std::array<Vertex, 10> &in, std::array<Vertex, 10> &out, int numVertices);
        void pushPolygon();
        std::vector<Vertex> vertexRamRender;
        std::vector<Polygon> polyRamRender;

        std::array<Byte, 128> shininess = {};
        std::array<Byte, 0x10> edgeColor = {};
        std::array<Byte, 0x20> fogTable = {};
        std::array<Byte, 0x40> toonTable = {};
        Byte alphaTestRef = 0;
        CLEAR_COLOR_T clearColor = {.raw = 0};
        HalfWord clearDepth = 0;
        HalfWord clrImageOffset = 0;
        FOG_COLOR_T fogColor = {.raw = 0};
        HalfWord fogOffset = 0;
        std::array<int32_t, 32> fogDepthBoundary{};
        HalfWord disp1DotDepth = 0;
        std::array<Byte, 0x10> posResult = {};
        std::array<Byte, 6> vecResult = {};
        mat4x4 clipMtxResult;
        void recalculateClipMtx();
        mat4x4 vecMtxResult;

        // Hilfe für Cmds, adresse startet bei 0x04000400
        std::array<GXCMD, 0x200> addrToCmd = {};
        // Cmd index -> Anzahl Parameter
        std::array<size_t, 0x100> cmdToNumParams = {};
        std::array<void (GPU::*)(const FIFOCommand&), 0x100> cmdToFunction = {};



        plf::queue<FIFOCommand, plf::performance> commandFifo;
        size_t commandFifoSize = 0;
        Word gxFifo = 0;
        int paramsRemaining = -1;
        int paramIndex = 0;
        int regParamsRemaining = -1;
        int paramRegIndex = 0;
        FIFOCommand buildingCommand{};
        FIFOCommand buildingRegCommand{};
        
        
        void updateIF();
        void fillMaps();
        
        GXSTAT_T GXSTAT = {.raw = 0};
        DISP3DCNT_T DISP3DCNT = {.raw = 0};
        
        public:
        bool disableTextures = false;
        inline size_t getCmdFifoSize() const{
            return commandFifoSize;
        };
        inline bool gxFifoForcesIF21(){
            return (GXSTAT.state.commandFifoIRQ == 1 && commandFifoSize < 128) || (GXSTAT.state.commandFifoIRQ == 2 && commandFifo.empty());
        };
        std::array<std::atomic<uint32_t>, 256 * 192> framebuffer = {};
        std::array<std::atomic<int32_t>, 256 * 192> depthBuffer = {0x00FFFFFF};
        bool haltGeometry = false;
        GPU(SharedBus* bus) : bus(bus){
            commandFifo.reserve(256);
            vertexRam.reserve(6144);
            vertexRamRender.reserve(6144);
            cmdToFunction.fill(&GPU::NOP);
            fillMaps();
        }
        ~GPU(){
        }
        std::array<GPUSlotAllocation, 4> textureRearPlane = {{{nullptr, 0}}}; // Jeweils 128KB
        std::array<GPUSlotAllocation, 6> texturePalette = {{{nullptr, 0}}}; // Jeweils 16KB
        void swapBuffers();
        
        void writeRegister(Word addr, Byte val);
        Byte readRegister(Word addr);
        void writeGXFIFO(Word val);
        void writeCommandRegister(Word addr, Word val);

        void renderScanline(const int y);
        void recalculateFogDepthBoundary();
        int32_t getFogDensity(int32_t depth);

        void clockGeometry();
        std::pair<int16_t, int16_t> transformST(const Word mode, const int16_t s, const int16_t t);
        void transformVertex(Vertex &v);
        void vertexViewportTransform(Vertex &v);
        void NOP(const FIFOCommand &cmd);
        void MTX_MODE(const FIFOCommand &cmd);
        void MTX_PUSH(const FIFOCommand &cmd);
        void MTX_POP(const FIFOCommand &cmd);
        void MTX_STORE(const FIFOCommand &cmd);
        void MTX_RESTORE(const FIFOCommand &cmd);
        void MTX_IDENTITY(const FIFOCommand &cmd);
        void MTX_LOAD_4x4(const FIFOCommand &cmd);
        void MTX_LOAD_4x3(const FIFOCommand &cmd);
        void MTX_MULT_4x4(const FIFOCommand &cmd);
        void MTX_MULT_4x3(const FIFOCommand &cmd);
        void MTX_MULT_3x3(const FIFOCommand &cmd);
        void MTX_SCALE(const FIFOCommand &cmd);
        void MTX_TRANS(const FIFOCommand &cmd);
        void COLOR(const FIFOCommand &cmd);
        void NORMAL(const FIFOCommand &cmd);
        void TEXCOORD(const FIFOCommand &cmd);
        void VTX_16(const FIFOCommand &cmd);
        void VTX_10(const FIFOCommand &cmd);
        void VTX_XY(const FIFOCommand &cmd);
        void VTX_XZ(const FIFOCommand &cmd);
        void VTX_YZ(const FIFOCommand &cmd);
        void VTX_DIFF(const FIFOCommand &cmd);
        void POLYGON_ATTR(const FIFOCommand &cmd);
        void TEXIMAGE_PARAM(const FIFOCommand &cmd);
        void PLTT_BASE(const FIFOCommand &cmd);
        void DIF_AMB(const FIFOCommand &cmd);
        void SPE_EMI(const FIFOCommand &cmd);
        void LIGHT_VECTOR(const FIFOCommand &cmd);
        void LIGHT_COLOR(const FIFOCommand &cmd);
        void SHININESS(const FIFOCommand &cmd);
        void BEGIN_VTXS(const FIFOCommand &cmd);
        void END_VTXS(const FIFOCommand &cmd);
        void SWAP_BUFFERS(const FIFOCommand &cmd);
        void VIEWPORT(const FIFOCommand &cmd);
        void BOX_TEST(const FIFOCommand &cmd);
        void POS_TEST(const FIFOCommand &cmd);
        void VEC_TEST(const FIFOCommand &cmd);
    };
}
