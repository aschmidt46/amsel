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

    std::vector<uint8_t> getSaveData() override {return std::vector<uint8_t>();};
    ControlOptions* getControlOptions() override{return &controls;};
};