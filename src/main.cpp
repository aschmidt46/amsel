#include <thread>

#include "framework/global.h"
#include "framework/audiosystem.h"
#include "framework/windowing.h"
#include "framework/input.h"
#include "framework/screen.h"
#include "gui.h"
#include "console/dummy_implementation.h"
#include <cstring>

#ifdef WINDOWS_NO_CONSOLE
  #include <Windows.h>
#endif

#ifdef PROFILE_MODE
#include <chrono>
#include <cmath>
using std::chrono::high_resolution_clock;
using std::chrono::milliseconds;
#endif



// Globale Variablen
// ---------------------------
bool changeTitle = false;
std::string gameTitle = "";
Locale locale;
std::vector<Locale> availableLocales;
std::mutex framebufferM;
std::filesystem::path exeDir;
moodycamel::BlockingConcurrentQueue<MessageStruct> messageQueue;
SettingsConfig globalConfig;
std::vector<int> connectedJoysticks;
Gui* sharedGui;
Screen* screen;
Console* console;
std::mutex consoleLock;
GLFWwindow* window;
bool mouseIsDown = false;
GLFWcursor* touchCursor;
std::vector<std::pair<std::string, std::vector<SystemOption>*>> systemOptions;
std::vector<std::pair<std::string, ControlOptions*>> controlOptions;
#ifdef BUILD_DESKTOP
asio::io_context io_context;
#endif
// ---------------------------

bool stopNetworkThread = false;

int run(int argc, wchar_t** argv)
{
  window  = initWindow();
  initInput();
  screen = new Screen();
  console = new DummyImplementation();
  AudioSystem audiosystem;
  SharedState state;
  postInit();
  registerConsoles();

  Gui gui(&state);

  if(argc == 2){
    gui.state->show = false;
    gui.state->fullScreen = true;
    // Achtung, nur ASCII!
    std::wstring ws(argv[1]);
    std::string path(ws.begin(), ws.end());
    createConsole(path.c_str());
  }

  sharedGui = &gui;

  #ifndef PROFILE_MODE
  // Audiosystem taktet die Konsole in separatem Thread
  std::thread t(&AudioSystem::start, &audiosystem);

  #ifdef FEATURE_ONLINE_MULTIPLAYER
  std::thread nt([&](){
    while(!stopNetworkThread){
      io_context.run();
    }
  });
  #endif

  glfwSwapInterval(0);
  while(!glfwWindowShouldClose(window)){
      do {
      onWindowUpdate();
      screen->present();
      gui.render();
      glfwSwapBuffers(window);
      updateOtherViewports();

    } while (!console->frameIsReady() && !glfwWindowShouldClose(window));

    {
      std::lock_guard lock{consoleLock};
      for(size_t i = 0; i < console->getNumScreens(); i++){
        screen->copyBufferToScreen(console->accessFramebuffer(i), i);
      }
    }
  }
  #else
  int fps = 0;
  auto t1 = high_resolution_clock::now();
  glfwSwapInterval(0);
  while(!glfwWindowShouldClose(window)){
    auto t2 = high_resolution_clock::now() - t1;
    if(std::chrono::duration_cast<milliseconds>(t2).count() >= 1000){
      float speed = float(fps) / 59.73f;
      speed = std::floorf(speed * 100.0f) / 100.0f;
      std::string t = "FPS: " + std::to_string(fps) + " (" + std::to_string(speed) + "x)";
      appendTitle(window, t);
      t1 = high_resolution_clock::now();
      fps = 0;
    }
    while(!console->frameIsReady()){
      console->clockUntilSampleReady();
    }
    for(size_t i = 0; i < console->getNumScreens(); i++){
      screen->copyBufferToScreen(console->accessFramebuffer(i), i);
    }
    onWindowUpdate();
    screen->present();
    gui.render();
    glfwSwapBuffers(window);
    fps++;
    updateOtherViewports();
  }
  #endif

  audiosystem.close = true;
  stopNetworkThread = true;
  #ifndef PROFILE_MODE
  t.join();
  #ifdef FEATURE_ONLINE_MULTIPLAYER
  nt.join();
  #endif
  #endif
  cleanUp(window);
  return 0;
}

// Einstiegspunkte
#ifdef WINDOWS_NO_CONSOLE

  int APIENTRY WinMain(HINSTANCE hInst, HINSTANCE hInstPrev, PSTR cmdline, int cmdshow)
  {
    (void)hInst; (void)hInstPrev; (void)cmdline; (void)cmdshow;
    auto v = GetCommandLineW();
    int argc;
    wchar_t** argv = CommandLineToArgvW(v, &argc);
    return run(argc, argv);
  }

#else

  int main(int argc, char** argv)
  {
    wchar_t** argw = new wchar_t*[argc];
    for(int i = 0; i < argc; i++){
      auto sLen = strlen(argv[i])+1;
      argw[i] = new wchar_t[sLen];
      mbstowcs(argw[i], argv[i], sLen);
    }
    auto code = run(argc, argw);
    for(int i = 0; i < argc; i++){
      delete[] argw[i];
    }
    delete[] argw;
    return code;
  }

#endif
