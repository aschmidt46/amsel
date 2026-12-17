#pragma once
#include "console.h"
#include "../gba/gba.h"

struct GfxDebuggerState{
    unsigned int coordX = 0;
    unsigned int coordY = 0;
};

class GbaImplementation : public Console{
    private:
    bool showGraphicsDebugger = false;
    GfxDebuggerState debuggerState = {};
    std::shared_ptr<gba::GBA> gba;
    void setAddressOf(int i, int to);
    // void setAddressOf(int i, int to);
    static std::vector<SystemOption> options;
    static ControlOptions controls;
    public:
    std::string getConsoleName() override;
    GbaImplementation() = delete;
    GbaImplementation(const char* path);
    GbaImplementation(std::vector<uint8_t> &rom);
    ~GbaImplementation();
    void load(const char* path) override;
    void clock() override;
    void clockUntilSampleReady() override;
    const uint8_t* accessFramebuffer(const size_t screen) override;
    bool frameIsReady() override;
    bool audioSampleReady() override;
    std::pair<double, double> getSample() override;
    bool isLoaded() override;
    float getX() override;
    float getY() override;
    void setKey(int controller, AmselControlAction key, int action) override;

    bool canSave() override;
    std::vector<uint8_t> getSaveData() override;

    std::vector<std::string> getRequiredFiles() override;
    void loadSpecialFile(std::string name, std::vector<uint8_t> content) override;
    std::vector<SystemOption>* getSystemOptions() override;
    ControlOptions* getControlOptions() override;
    void initializeControls() override;
    void renderCustomMenuDesktop() override;


    void addClock() override;
    void setHalt(bool val) override;
    bool isHalted() override;
    void produceDisassembly(bool val) override;
    int addressBytes() override;
    std::pair<std::string, std::vector<int>> getCurrentDisassembly() override;
    std::pair<std::string, std::vector<int>> getOldDisassembly() override;
    std::vector<uint64_t> addBreakpoint(uint64_t bp) override;
    std::vector<uint64_t> removeBreakpoint(uint64_t bp) override;
    std::vector<std::string> addBreakpointOP(std::string bp) override;
    std::vector<std::string> removeBreakpointOP(std::string bp) override;
    std::string getText(uint64_t addr) override;
    std::string getOpcodeName(size_t index) override;
    uint8_t readCpuBus(uint64_t addr) override;

    void displayRegisters() override;
};
