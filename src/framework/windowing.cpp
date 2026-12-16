#include "windowing.h"

#include <iostream>

#ifdef BUILD_CGB
#include "console/cgb_implementation.h"
#endif
#ifdef BUILD_GBA
#include "console/gba_implementation.h"
#endif
#ifdef BUILD_NDS
#include "console/nds_implementation.h"
#endif
#ifdef BUILD_NES
#include "console/nes_implementation.h"
#endif
#include "global.h"
#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"
#include "implot.h"

#include "icon.h"
#include "styles.h"
#include "IconsFontAwesome6.h"
#include "fa-solid-900.h"
#include "file_io.h"
#include "whereami.h"

#include "gui.h"
#include "input.h"
#include "framework/global.h"
#include "framework/screen.h"
#include <string>

int width = 256, height = 240;

std::string title = "AMSEL";

bool wasFullscreen = false;


GLFWwindow* initWindow(){
  int result = glfwInit();
  if (!result) { std::cout << ("glfw init failed!") << std::endl; return nullptr; }
  glfwWindowHint( GLFW_CONTEXT_VERSION_MAJOR, 4 );
  glfwWindowHint( GLFW_CONTEXT_VERSION_MINOR, 5 );
  glfwWindowHint( GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE );
  GLFWwindow* window = glfwCreateWindow(2*width, 2*height, title.c_str(), NULL, NULL);
  glfwMakeContextCurrent(window);
  
  int version = gladLoadGL(glfwGetProcAddress);
  if (version == 0) {
    printf("Failed to initialize OpenGL context\n");
    std::terminate();
  }

  glViewport(0, 0, width, height);
  glfwSwapInterval(1);

  glDisable(GL_MULTISAMPLE);
  glDisable(GL_DEPTH_TEST);
  glDisable(GL_CULL_FACE);

  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  ImPlot::CreateContext();
  ImGuiIO& io = ImGui::GetIO();
  io.ConfigFlags |= ImGuiConfigFlags_ViewportsEnable;       // Multi Viewport für Debugger (braucht docking branch)
  io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
  io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;

  touchCursor = glfwCreateStandardCursor(GLFW_CROSSHAIR_CURSOR);

  ImGui_ImplGlfw_InitForOpenGL(window, true);
  ImGui_ImplOpenGL3_Init();

  io.Fonts->AddFontDefault();

  float baseFontSize = 16.0f;
  float iconFontSize = baseFontSize * 2.0f / 3.0f; // FontAwesome fonts need to have their sizes reduced by 2.0f/3.0f in order to align correctly

  static constexpr ImWchar iconsRanges[] = {ICON_MIN_FA, ICON_MAX_16_FA, 0};
  ImFontConfig iconsConfig;
  iconsConfig.MergeMode = true;
  iconsConfig.PixelSnapH = true;
  iconsConfig.GlyphMinAdvanceX = iconFontSize;
  io.Fonts->AddFontFromMemoryCompressedTTF(fa_solid_900_compressed_data, fa_solid_900_compressed_size, iconFontSize, &iconsConfig, iconsRanges);

    // Nur im Fall, dass noch keine Ini existiert.
  int autoX, autoY;
  glfwGetWindowPos(window, &autoX, &autoY);

  // Verzeichnis finden
  int pathLength = wai_getExecutablePath(NULL, 0, NULL);
  char* p = (char*)malloc(pathLength + 1);
  int dirNameLength = 0;
  wai_getExecutablePath(p, 4096, &dirNameLength);
  p[pathLength] = '\0';
  std::filesystem::path path(p);
  free(p);
  exeDir = path.parent_path();


  // Config laden
  globalConfig = FileIO::getInstance().loadSettings(autoX, autoY);
  glfwSetWindowPos(window, globalConfig.posX, globalConfig.posY);
  glfwSetWindowSize(window, globalConfig.sizeX, globalConfig.sizeY);
  if(globalConfig.maximize)
    glfwMaximizeWindow(window);

  locale = Locale(exeDir / "locales" / (globalConfig.language+".json"));

  for (const auto& dirEntry : std::filesystem::recursive_directory_iterator(exeDir / "locales")){
    if(dirEntry.is_regular_file() && dirEntry.path().extension() == ".json"){
      availableLocales.push_back(Locale(dirEntry.path()));
    }
  }
  


  glfwSetWindowMaximizeCallback(window, maximizeCallback);
  glfwSetFramebufferSizeCallback(window, framebufferSizeCallback);
  glfwSetWindowPosCallback(window, positionCallback);
  const GLFWimage glfwIcon = {400,400,icon};
  glfwSetWindowIcon(window, 1, &glfwIcon);

  float xscale, yscale;
  glfwGetWindowContentScale(window, &xscale, &yscale);
  float mScale = 1.15 * (xscale + yscale) / 2.0;

  SetupImGuiStyle();
  // Skalierung nach Auflösung
  ImGuiStyle& style = ImGui::GetStyle();
  style.FontScaleDpi = mScale;
  style.ScaleAllSizes(mScale);


  return window;
}

void postInit()
{
  int fw, fh;
  glfwGetFramebufferSize(window, &fw, &fh);
  screen->updateFramebufferSize(fw, fh);
}

void registerConsoles(){
  std::vector<Console*> registeredConsoles;
  auto dummyrom = std::vector<uint8_t>();
  #ifdef BUILD_NES
  auto nes = NesImplementation();
  registeredConsoles.push_back(&nes);
  #endif
  #ifdef BUILD_CGB
  auto cgb = CgbImplementation(dummyrom);
  registeredConsoles.push_back(&cgb);
  #endif
  #ifdef BUILD_GBA
  auto gba = GbaImplementation(dummyrom);
  registeredConsoles.push_back(&gba);
  #endif
  #ifdef BUILD_NDS
  auto nds = NDSImplementation(dummyrom);
  registeredConsoles.push_back(&nds);
  #endif

  for(const auto &cs : registeredConsoles){
    auto options = cs->getSystemOptions();
    systemOptions.push_back({cs->getConsoleName(), options});
    cs->initializeControls();
    controlOptions.push_back({cs->getConsoleName(), cs->getControlOptions()});
  }
  FileIO::getInstance().loadSystemSettings(systemOptions);
}

void cleanUp(GLFWwindow* window){
  delete console;
  ImGui_ImplOpenGL3_Shutdown();
  ImGui_ImplGlfw_Shutdown();
  ImPlot::DestroyContext();
  ImGui::DestroyContext();
  glfwDestroyWindow(window);
  delete screen;
}

void framebufferSizeCallback(GLFWwindow* window, int w, int h){
    width = w;
    height = h;
    screen->updateFramebufferSize(w, h);

    // Nicht durch maximiertes Fenster und Vollbild beeinflussen lassen
    if(!sharedGui->state->fullScreen && !glfwGetWindowAttrib(window, GLFW_MAXIMIZED) && glfwGetWindowMonitor(window) == NULL){
      globalConfig.sizeX = w;
      globalConfig.sizeY = h;
      FileIO::getInstance().saveSettings(globalConfig);
    }
}



void maximizeCallback(GLFWwindow* window, int maximized){
  (void)window;
  globalConfig.maximize = maximized;
  FileIO::getInstance().saveSettings(globalConfig);
}

void positionCallback(GLFWwindow* window, int posx, int posy){
  // Für Ini
  if(!sharedGui->state->fullScreen && !glfwGetWindowAttrib(window, GLFW_MAXIMIZED) && glfwGetWindowMonitor(window) == NULL){
    globalConfig.posX = posx;
    globalConfig.posY = posy;
    FileIO::getInstance().saveSettings(globalConfig);
  }
}

void onToggleFullscreen(GLFWwindow* window){
  if(!sharedGui->state->fullScreen){
      glfwSetWindowMonitor(window, NULL, globalConfig.posX, globalConfig.posY, globalConfig.sizeX, globalConfig.sizeY, 0);
      if(globalConfig.maximize)
        glfwMaximizeWindow(window);
    }
  else{
    GLFWmonitor* monitor = glfwGetPrimaryMonitor();
    const GLFWvidmode* mode = glfwGetVideoMode(monitor);

    glfwSetWindowMonitor(window, monitor, 0, 0, mode->width, mode->height, mode->refreshRate);
    }
}

bool shouldChangeTitle(){
  if(changeTitle){
    changeTitle = false;
    return true;
  }
  return false;
}

void onWindowUpdate()
{
  glfwPollEvents();
  pollGamepadEvents();
  if(wasFullscreen != sharedGui->state->fullScreen){
    wasFullscreen = sharedGui->state->fullScreen;
    onToggleFullscreen(window);
  }
  {
    std::lock_guard lock{consoleLock};
    if(shouldChangeTitle()){
      updateTitle(window);
    }
  }
}

void updateTitle(GLFWwindow* window){
  
    auto fn = title + " - " + gameTitle;
    if(gameTitle.size()==0){
      fn = title;
    }
    glfwSetWindowTitle(window, fn.c_str());
}

void appendTitle(GLFWwindow* window, std::string t)
{
  auto fn = title + " - " + gameTitle + " " + " - " + t;
    if(gameTitle.size()==0){
      fn = title;
    }
    glfwSetWindowTitle(window, fn.c_str());
}

void updateOtherViewports()
{
  ImGuiIO& io = ImGui::GetIO();
  if (io.ConfigFlags & ImGuiConfigFlags_ViewportsEnable)
  {
      ImGui::UpdatePlatformWindows();
      ImGui::RenderPlatformWindowsDefault();
      glfwMakeContextCurrent(window);
  }
}
