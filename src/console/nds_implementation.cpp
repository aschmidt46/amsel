#include "nds_implementation.h"
#include "console.h"
#include "framework/global.h"
#include "framework/stringlib.h"
// #ifdef BUILD_DESKTOP
#include "framework/file_io.h"
#include "framework/screen.h"
#include <imgui.h>
// #endif
#include "framework/locale.h"
#include "framework/common.h"

const static std::array<ScreenConfiguration, 4> = {{
    ScreenConfiguration{ // oben-unten
        .totalWidthMul = 1.0f,
        .totalHeightMul = 2.0f,
        .screens = {ScreenSetting{.scaling = 1.0f, .xOffset = 0.0f, .yOffset = 0.0f}, ScreenSetting{.scaling = 1.0f, .xOffset = 0.0f, .yOffset = 192.0f}}
    },
    ScreenConfiguration{ // links-rechts
        .totalWidthMul = 2.0f,
        .totalHeightMul = 1.0f,
        .screens = {ScreenSetting{.scaling = 1.0f, .xOffset = 0.0f, .yOffset = 0.0f}, ScreenSetting{.scaling = 1.0f, .xOffset = 256.0f, .yOffset = 0.0f}}
    },
    ScreenConfiguration{ // emph-top
        .totalWidthMul = 2.0f,
        .totalHeightMul = 2.0f,
        .screens = {ScreenSetting{.scaling = 1.5f, .xOffset = 0.0f, .yOffset = 0.0f}, ScreenSetting{.scaling = 1.0f, .xOffset = 384.0f, .yOffset = 288.0f}}
    },
    ScreenConfiguration{ // emph-bottom
        .totalWidthMul = 2.0f,
        .totalHeightMul = 2.0f,
        .screens = {ScreenSetting{.scaling = 1.0f, .xOffset = 384.0f, .yOffset = 288.0f}, ScreenSetting{.scaling = 1.5f, .xOffset = 0.0f, .yOffset = 0.0f}}
    }
}};

// FIXEN::
//           0  1   2     3      4     5    6    7    8  9
// KEYINPUT: A, B, SEL, START, Right, Left, Up, Down, R, L
// Address:  UpDwn Lft   Rgt    A      B   Sta  Sel   -  -
constexpr int translateKeypad[16] = {6, 7, 5, 4, 0, 1, 3, 2, 9, 8, 0, 0, 0, 0, 0, 0};

void NDSImplementation::setAddressOf(int i, int to){

    if(to){
        nds->press(translateKeypad[i]);
    }
    else{
        nds->release(translateKeypad[i]);
    }
}

nds::StartInfo NDSImplementation::constructStartInfo()
{
    std::string pbios7 = std::get<RequiredFile>(options[0]).path;
    std::string pbios9 = std::get<RequiredFile>(options[1]).path;
    std::string pfirmware = std::get<RequiredFile>(options[2]).path;
    std::vector<uint8_t> bios7, bios9, firmware;

    if(pbios7.c_str()){
        std::ifstream stream(pbios7, std::ios::in | std::ios::binary);
        bios7 = std::vector<uint8_t>((std::istreambuf_iterator<char>(stream)),
                              std::istreambuf_iterator<char>());
    }

    if(pbios9.c_str()){
        std::ifstream stream(pbios9, std::ios::in | std::ios::binary);
        bios9 = std::vector<uint8_t>((std::istreambuf_iterator<char>(stream)),
                              std::istreambuf_iterator<char>());
    }

    if(pfirmware.c_str()){
        std::ifstream stream(pfirmware, std::ios::in | std::ios::binary);
        firmware = std::vector<uint8_t>((std::istreambuf_iterator<char>(stream)),
                              std::istreambuf_iterator<char>());
    }

    assert(bios7 != bios9);

    return nds::StartInfo{.bios7 = bios7, .bios9 = bios9, .firmware = firmware, .haltAt = std::nullopt,
        .hleBoot = std::get<Toggle>(options[3]).value, .writableFirmware = std::get<Toggle>(options[4]).value};
}

std::string NDSImplementation::getConsoleName(){
    return "Nintendo DS";
}

NDSImplementation::NDSImplementation(const char *path) : Console(path)
{
    load(path);

    #ifdef BUILD_DESKTOP
    if(nds->canSave()){
      if(!FileIO::getInstance().createSave(this->loadedGame)){
        size_t size = nds->getSaveSize();
        std::vector<uint8_t> saveData(size);
        FileIO::getInstance().loadSave(this->loadedGame, saveData, size);
        nds->loadSave(saveData);
      }
    }
    #endif
}

NDSImplementation::NDSImplementation(std::vector<uint8_t> &rom)
{
    auto sInfo = constructStartInfo();
    nds = std::make_shared<nds::NDS>(rom, sInfo);

    #ifdef BUILD_DESKTOP
    if(nds->canSave()){
      if(!FileIO::getInstance().createSave(this->loadedGame)){
        size_t size = nds->getSaveSize();
        std::vector<uint8_t> saveData(size);
        FileIO::getInstance().loadSave(this->loadedGame, saveData, size);
        nds->loadSave(saveData);
      }
    }
    #endif
}

NDSImplementation::~NDSImplementation()
{
    #ifdef BUILD_DESKTOP
    if(nds->canSave()){
      auto data = nds->getSaveData();
      FileIO::getInstance().saveData(this->loadedGame, data.data(), data.size());
    }

    std::string pfirmware = std::get<RequiredFile>(options[2]).path;
    if(std::get<Toggle>(options[4]).value && pfirmware.c_str()){
        auto &fw = nds->bus->bus7->spi.firmware.flashData;
        if(fw.size() > 0){
            FileIO::getInstance().writeFile(pfirmware, fw.data(), fw.size());
        }
    }
    #endif
}

void NDSImplementation::load(const char *path)
{
    std::filesystem::path p(path);

    std::ifstream stream(path, std::ios::in | std::ios::binary);
    std::vector<uint8_t> contents((std::istreambuf_iterator<char>(stream)),
                                  std::istreambuf_iterator<char>());

    auto sInfo = constructStartInfo();
    nds = std::make_shared<nds::NDS>(contents, sInfo);
}

void NDSImplementation::clock() {
    nds->clock();
}

void NDSImplementation::clockUntilSampleReady() {
    nds->clockUntilSampleReady();
}

size_t NDSImplementation::getNumScreens() const
{
    return 2;
}

ScreenConfiguration NDSImplementation::getScreenConfig() const
{
    return {
        .totalWidthMul = 1.0f,
        .totalHeightMul = 2.0f,
        .screens = {ScreenSetting{.scaling = 1.0f, .xOffset = 0.0f, .yOffset = 0.0f}, ScreenSetting{.scaling = 1.0f, .xOffset = 0.0f, .yOffset = 192.0f}}
    };
}

const uint8_t *NDSImplementation::accessFramebuffer(const size_t screen) // screen < 2, 0 == oben
{
    return nds->accessFramebuffer() + screen * 192 * 256 * 4;
}

bool NDSImplementation::frameIsReady()
{
    return nds->hasFrame();
}

bool NDSImplementation::audioSampleReady()
{
    return nds->hasSample();
}

std::pair<double, double> NDSImplementation::getSample()
{
    auto [l, r] = nds->getSample();
    return {this->volume * l, this->volume * r};
}

bool NDSImplementation::isLoaded()
{
    return true;
}

float NDSImplementation::getX()
{
    return 256.0f;
}

float NDSImplementation::getY()
{
    // 192 * 2
    return 192.0f;
}

void NDSImplementation::setKey(int controller, AmselControlAction key, int action) {
    (void)controller;
    setAddressOf(key, action);
}

void NDSImplementation::onSettingsChange(int i)
{
    #ifdef BUILD_DESKTOP
    if(i == 5){
        screen->onSwitchConsole();
    }
    #endif
}

std::optional<std::pair<Rect, int>> NDSImplementation::getTouchArea()
{
    return {{Rect{
        .left = 0.0f,
        .top = 0.0f,
        .right = 256.0f,
        .bottom = 192.0f
    }, 1}};
}

void NDSImplementation::setTouch(float x, float y)
{
    nds->setTouch(x, y);
}

void NDSImplementation::releaseTouch()
{
    nds->releaseTouch();
}

bool NDSImplementation::canSave()
{
    return nds->canSave();
}

std::vector<uint8_t> NDSImplementation::getSaveData()
{
    return nds->getSaveData();
}

std::vector<std::string> NDSImplementation::getRequiredFiles() {
  return {"NDS7 Bios{delim}.rom", "NDS9 Bios{delim}.rom", "NDS Firmware{delim}.bin"};
}

void NDSImplementation::loadSpecialFile(std::string name, std::vector<uint8_t> content) {
    if(name == std::string("NDS7 Bios")){
        nds->loadBios7(content);
    }
    else if(name == std::string("NDS9 Bios")){
        nds->loadBios9(content);
    }
    else if(name == std::string("NDS Firmware")){
        nds->loadFirmware(content);
    }
}

std::vector<SystemOption>* NDSImplementation::getSystemOptions(){
    return &options;
}

ControlOptions *NDSImplementation::getControlOptions()
{
    return &controls;
}

void NDSImplementation::initializeControls()
{
    controls.controllers = {
        std::vector<std::pair<int,int>>(defaultController1.begin(), defaultController1.begin() + 10)
    };
    controls.mapping = std::vector<AmselControlAction>(defaultMapping.begin(), defaultMapping.begin() + 10);
    Console::loadMappings();
}

void NDSImplementation::renderCustomMenuDesktop(){

}

void NDSImplementation::addClock() {
    nds->addClock();
}

void NDSImplementation::setHalt(bool val) {
    nds->setHalt(val);
}

bool NDSImplementation::isHalted()
{
    return nds->isHalted();
}

void NDSImplementation::produceDisassembly(bool val) {
    nds->setDebug(val);
}

int NDSImplementation::addressBytes() {
    return 4;
}

std::pair<std::string, std::vector<int>> NDSImplementation::getCurrentDisassembly()
{
    return nds->getNextInstructions();
}

std::pair<std::string, std::vector<int>> NDSImplementation::getOldDisassembly()
{
    return nds->getPrevInstructions();
}

std::vector<uint64_t> NDSImplementation::addBreakpoint(uint64_t bp)
{
    return nds->addBreakpoint(bp);
}

std::vector<uint64_t> NDSImplementation::removeBreakpoint(uint64_t bp)
{
        return nds->removeBreakpoint(bp);
}

std::vector<std::string> NDSImplementation::addBreakpointOP(std::string bp)
{
    return nds->addBreakpointOP(bp);
}

std::vector<std::string> NDSImplementation::removeBreakpointOP(std::string bp)
{
    return nds->removeBreakpointOP(bp);
}

std::string NDSImplementation::getText(uint64_t addr)
{
    (void)addr;
    return std::string();
}

std::string NDSImplementation::getOpcodeName(size_t index)
{
    return nds->getDisassembly(index);
}

uint8_t NDSImplementation::readCpuBus(uint64_t addr)
{
    return nds->readBus(addr);
}


void NDSImplementation::displayRegisters() {
    // #ifdef BUILD_DESKTOP

    if(ImGui::Button("Switch CPU")){
        nds->bus->watchARM7 = !nds->bus->watchARM7;
    }
    ImGui::SameLine();
    if(nds->bus->watchARM7){
        ImGui::Text("NDS7");
    }
    else{
        ImGui::Text("NDS9");
    }

    ImGui::SameLine();

    if(ImGui::Button("Extended Debug")){
        showExtendedDebug = !showExtendedDebug;
    }

    ImGui::SameLine();

    if(ImGui::Button("Step Back (reset)")){
        const auto cart = nds->bus->gameCart.cartridge;
        const auto cpu = nds->bus->watchARM7;
        auto clocks = nds->bus->clocks - 1;
        auto info = constructStartInfo();
        info.haltAt = {clocks};
        nds = std::make_shared<nds::NDS>(cart, info);
        nds->setDebug(true);
        nds->bus->watchARM7 = cpu;
        while(nds->bus->stepBack){
            nds->clockUntilSampleReady();
        }
    }

    if(showExtendedDebug){
        ImGui::Begin("Extended Debug", &showExtendedDebug, ImGuiWindowFlags_NoCollapse);
        nds->bus->extendedDebugMenu();
        ImGui::End();
    }

    nds::CpuRegisterState state = nds->getRegs();

    ImGui::BeginTable("Register", 2);
    ImGui::TableNextColumn();
    
    for(int i = 0; i < 16; i++){
        ImGui::Text("%s", ("R"+std::to_string(i)+":\t\t"+getHex0x(state.R[i],8)).c_str());
    }
    ImGui::NewLine();
    ImGui::NewLine();
    ImGui::Text("%s", (std::string("Mode: ")+nds->getMode()).c_str());
    ImGui::Text("%s", (std::string("State: ")+nds->getState()).c_str());

    auto transaction = nds->getLastTransaction();

    ImGui::Text("%s", (locale.getTranslation(LastMemoryTransaction) + " " + std::get<0>(transaction)).c_str());
    ImGui::Text("%s", ("Addr: " + std::get<1>(transaction)).c_str());
    ImGui::Text("%s", ("Data: " + std::get<2>(transaction)).c_str());
    ImGui::TableNextColumn();

    for(int i = 0; i < 7; i++){
        ImGui::Text("%s", ("R"+std::to_string(i+8)+"_fiq: \t"+getHex0x(state.R_fiq[i],8)).c_str());
    }
    for(int i = 0; i < 2; i++){
        ImGui::Text("%s", ("R"+std::to_string(i+13)+"_svc:\t"+getHex0x(state.R_svc[i],8)).c_str());
    }
    for(int i = 0; i < 2; i++){
        ImGui::Text("%s", ("R"+std::to_string(i+13)+"_abt:\t"+getHex0x(state.R_abt[i],8)).c_str());
    }
    for(int i = 0; i < 2; i++){
        ImGui::Text("%s", ("R"+std::to_string(i+13)+"_irq:\t"+getHex0x(state.R_irq[i],8)).c_str());
    }
    for(int i = 0; i < 2; i++){
        ImGui::Text("%s", ("R"+std::to_string(i+13)+"_und:\t"+getHex0x(state.R_und[i],8)).c_str());
    }
    ImGui::Text("%s", ("CPSR: \t\t"+getHex0x(state.CPSR, 8)).c_str());
    ImGui::Text("%s", ("SPSR_fiq:\t"+getHex0x(state.SPSR[0],8)).c_str());
    ImGui::Text("%s", ("SPSR_svc:\t"+getHex0x(state.SPSR[1],8)).c_str());
    ImGui::Text("%s", ("SPSR_abt:\t"+getHex0x(state.SPSR[2],8)).c_str());
    ImGui::Text("%s", ("SPSR_irq:\t"+getHex0x(state.SPSR[3],8)).c_str());
    ImGui::Text("%s", ("SPSR_und:\t"+getHex0x(state.SPSR[4],8)).c_str());
    ImGui::Text("%s", ("Pipeline[0]:\t"+getHex0x(state.Pipeline[0],8)).c_str());
    ImGui::Text("%s", ("Pipeline[1]:\t"+getHex0x(state.Pipeline[1],8)).c_str());
    ImGui::EndTable();

    ImGui::Separator();
    auto stack = nds->getStack();
    std::vector<char*> cstrings;
    cstrings.reserve(stack.size());

    for(size_t i = 0; i < stack.size(); ++i)
        cstrings.push_back(const_cast<char*>(stack[i].c_str()));
    int select = 1;
    ImGui::ListBox("Stack", &select, cstrings.data(), stack.size());
    // #endif
}

std::vector<SystemOption> NDSImplementation::options = {
    RequiredFile{NDSBios7, "nds7bios", "*.rom", ""},
    RequiredFile{NDSBios9, "nds9bios", "*.rom", ""},
    RequiredFile{NDSFirmware, "ndsfirmware", "*.bin", ""},
    Toggle{NDSHLEBoot, "ndshleboot", true},
    Toggle{NDSWritableFirmware, "ndswritablefirmware", false},
    DropDown{"ScreenLayout", LocalizedString::NDSScreenLayout, {
        LocalizedString::NDSTopBottom, LocalizedString::NDSLeftRight, LocalizedString::NDSEmphTop, LocalizedString::NDSEmphBottom
    }}
};


ControlOptions NDSImplementation::controls = {
    .numControllers = 1,
    .numButtons = 10, // eigentlich 12
    .controllers = {
        //std::vector<std::pair<int,int>>(defaultController1.begin(), defaultController1.begin() + 10)
    },
    .mapping = {}//std::vector<AmselControlAction>(defaultMapping.begin(), defaultMapping.begin() + 10)
};
