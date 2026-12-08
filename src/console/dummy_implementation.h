#include "console.h"


class DummyImplementation : public Console{
    private:
    // Ist eigentlich UI Zustand, naja
    bool halt = false;
    static std::vector<SystemOption> options;
    static ControlOptions controls;
    public:
    std::string getConsoleName() override{return "";};
    DummyImplementation() = default;
    DummyImplementation(const char* path){(void)path;};
    ~DummyImplementation() = default;
    void load(const char* path) override{(void)path;};
    void clock() override{};
    void clockUntilSampleReady() override{};
    const uint8_t* accessFramebuffer(const size_t screen) override{return nullptr;};
    bool frameIsReady() override{return true;};
    bool audioSampleReady() override{return false;};
    std::pair<double, double> getSample() override{return {};};
    bool isLoaded() override{return false;};
    // Kann nicht 0 sein, weil Textur der Größe 0 in OpenGL nicht legal ist
    float getX() override{return 16.0f;};
    float getY() override{return 16.0f;};
    void setKey(int controller, AmselControlAction key, int action) override{(void)controller; (void)key; (void)action;};

    bool canSave() override {return false;};
    std::vector<uint8_t> getSaveData() override {return std::vector<uint8_t>();};

    std::vector<std::string> getRequiredFiles() override{return {};};
    void loadSpecialFile(std::string name, std::vector<uint8_t> content) override{(void)name; (void)content;};

    std::vector<SystemOption>* getSystemOptions() override{return &options;};
    ControlOptions* getControlOptions() override{return &controls;};
    void initializeControls() override{};
    void renderCustomMenuDesktop() override{};


    void addClock() override{};
    void setHalt(bool val) override{halt = val;};
    bool isHalted() override{return halt;};
    void produceDisassembly(bool val) override{(void)val;};
    int addressBytes() override{return 0;};
    std::pair<std::string, std::vector<int>> getCurrentDisassembly() override{return {};};
    std::pair<std::string, std::vector<int>> getOldDisassembly() override{return {};};
    std::vector<uint64_t> addBreakpoint(uint64_t bp) override{(void)bp; return {};};
    std::vector<uint64_t> removeBreakpoint(uint64_t bp) override{(void)bp; return {};};
    std::vector<std::string> addBreakpointOP(std::string bp) override{(void)bp; return {};};
    std::vector<std::string> removeBreakpointOP(std::string bp) override{(void)bp; return {};};
    std::string getText(uint64_t addr) override{(void)addr; return "";};
    std::string getOpcodeName(size_t index) override{(void)index; return "";};
    uint8_t readCpuBus(uint64_t addr) override{(void)addr; return 0;};

    void displayRegisters() override{};
};