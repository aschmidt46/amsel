#pragma once
#include <string>
#include <variant>
#include <vector>
#include <cstdint>
#include <memory>
#include <optional>
#include "framework/control.h"
#ifdef BUILD_WEB    
#include <emscripten.h>
#include <emscripten/bind.h>
using namespace emscripten;
#endif

enum LocalizedString : size_t;

struct ControlOptions{
    size_t numControllers = 0;
    size_t numButtons = 0;
    std::vector< // Controller Primär- und Sekundärbelegung (Sekundär ist nur für Gamepad)
        std::vector<std::pair<int, int>> // Belegung muss GLFW enums entsprechen
    > controllers;
    std::vector<AmselControlAction> mapping; // Mapping von internem Index auf Amsel index
    std::vector<int> joysticks = {0};
};

struct RequiredFile{
    LocalizedString name;
    std::string id;
    std::string extensions;
    std::string path;
};

struct Toggle{
    LocalizedString name;
    std::string id;
    bool value;
};

struct CustomMenu{
    LocalizedString name;
    bool visible = false;
};

struct DropDown{
    std::string id;
    LocalizedString name;
    std::vector<LocalizedString> options;
    int index = 0;
};

struct ScreenSetting{
    float scaling = 1.0f;
    float xOffset = 0.0f;
    float yOffset = 0.0f;
};

struct ScreenConfiguration{
    LocalizedString name;
    float totalWidthMul = 1.0f;
    float totalHeightMul = 1.0f;
    std::vector<ScreenSetting> screens = {ScreenSetting{}}; // pro Bildschirm
};

struct Rect{
    float left = 0.0f;
    float top = 0.0f;
    float right = 0.0f;
    float bottom = 0.0f;
};

std::pair<AmselControlAction, int> calculateAmselAction(ControlOptions* controls, unsigned int key, bool isGamepadKey);

using SystemOption = std::variant<RequiredFile, Toggle, CustomMenu, DropDown>;

class Console{
    protected:
    std::string loadedGame = "";

    // Macht das ganze einfacher, weil ich einen Callback weniger in JS brauche
    float volume = 1.0f;

    ScreenConfiguration screenConf;

    void loadMappings();
    
    public:
    // Pflicht-Schnittstelle
    virtual std::string getConsoleName() = 0;
    Console() = default;
    Console(const char* path);
    virtual ~Console() = default;

    virtual void load(const char* path) = 0;
    virtual void clock() = 0;
    virtual void clockUntilSampleReady() = 0;
    virtual const uint8_t* accessFramebuffer(const size_t screen) = 0;
    virtual bool frameIsReady() = 0;
    virtual bool audioSampleReady() = 0;
    // Stereo sample
    virtual std::pair<double, double> getSample() = 0;
    virtual bool isLoaded() = 0;
    // Feste Bildschirmbreite
    virtual float getX() = 0;
    // Feste Bildschirmhöhe
    virtual float getY() = 0;
    virtual void setKey(int controller, AmselControlAction key, int action) = 0;
    virtual std::vector<uint8_t> getSaveData() = 0;
    virtual ControlOptions* getControlOptions() = 0;
    
    

    // Optionale Schnittstelle

    // Bios usw.
    virtual std::vector<std::string> getRequiredFiles(){ return {}; };
    virtual void loadSpecialFile(std::string name, std::vector<uint8_t> content){};
    virtual std::vector<SystemOption>* getSystemOptions(){ return {}; };
    virtual void initializeControls(){};
    virtual void renderCustomMenuDesktop(){};
    virtual void onSettingsChange(int i){};
    virtual bool canSave(){ return false; };
    virtual ScreenConfiguration getScreenConfig() const;
    // position, screen
    virtual std::optional<std::pair<Rect, int>> getTouchArea(){ return std::nullopt; }
    virtual void setTouch(float x, float y){};
    virtual void releaseTouch(){};
    virtual size_t getNumScreens() const;


    //Debug
    virtual void addClock(){};
    virtual void setHalt(bool val){};
    virtual bool isHalted(){ return false; };
    virtual void produceDisassembly(bool val){};
    virtual int addressBytes(){ return 0; };
    virtual std::pair<std::string, std::vector<int>> getCurrentDisassembly(){ return {}; };
    virtual std::pair<std::string, std::vector<int>> getOldDisassembly(){ return {}; };
    virtual std::vector<uint64_t> addBreakpoint(uint64_t bp){ return {}; };
    virtual std::vector<uint64_t> removeBreakpoint(uint64_t bp){ return {}; };
    virtual std::vector<std::string> addBreakpointOP(std::string bp){ return {}; };
    virtual std::vector<std::string> removeBreakpointOP(std::string bp){ return {}; };
    virtual std::string getText(uint64_t addr){ return ""; };
    virtual std::string getOpcodeName(size_t index){ return ""; };
    virtual uint8_t readCpuBus(uint64_t addr){ return 0; };

    virtual void displayRegisters(){};



    // Vorimplementierte Schnittstelle

    std::vector<AmselControlAction> getButtonsWeb();
    std::string getGameTitle();
    void setName(std::string name);
    void setVolume(float v);
    void setKeyInt(int controller, int key, int action);
    const uint8_t* accessFramebuffer();

    #ifdef BUILD_WEB
      val accessFramebufferJS() {
          return val( typed_memory_view(this->getX() * this->getY() * 4, this->accessFramebuffer()));
      }
      val accessFramebufferJSI(int i) {
          return val( typed_memory_view(this->getX() * this->getY() * 4, this->accessFramebuffer(i)));
      }
    #endif

};


void createConsole(const char* path);

std::unique_ptr<Console> createConsoleFromData(std::string filename, std::vector<uint8_t> rom);


