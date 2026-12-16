cmake_minimum_required(VERSION 3.22)

# C++ Laufzeitbibliothek statisch verlinken auf MSVC
#set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
#set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Release>:Release>")

project(antons-AMSEL)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED TRUE)
# set(CMAKE_POLICY_DEFAULT_CMP0069 NEW)
# set(CMAKE_INTERPROCEDURAL_OPTIMIZATION TRUE)

#add_compile_options(-fsanitize=address)
#add_link_options(-fsanitize=address)

set(CMAKE_CXX_FLAGS_DEBUG "-g -fno-strict-aliasing")
set(CMAKE_CXX_FLAGS_RELEASE "-O2 -fno-strict-aliasing")
set(CMAKE_C_FLAGS_DEBUG "-g -fno-strict-aliasing")
set(CMAKE_C_FLAGS_RELEASE "-O2 -fno-strict-aliasing")



include(FetchContent)

# Schnellere Konfiguration
set(FETCHCONTENT_UPDATES_DISCONNECTED ON)

file(MAKE_DIRECTORY "${PROJECT_SOURCE_DIR}/deps")
message("Fetching headers...")
include(${CMAKE_SOURCE_DIR}/cmake/fetch_headers.cmake)

set(CMAKE_EXPORT_COMPILE_COMMANDS true)

option(FEATURE_WEB "Build WebAssembly for Web-App" OFF)
option(FEATURE_DESKTOP "Build Desktop-App" ON)
option(FEATURE_LIBRETRO_CORE "Build Libretro-Core" OFF)

option(FEATURE_TEST_SUITE "GBA Tests" OFF)

option(FEATURE_NES "NES-Core" ON)
option(FEATURE_CGB "CGB-Core" ON)
option(FEATURE_GBA "GBA-Core" ON)
option(FEATURE_NDS "NDS-Core" ON)

option(PROFILE_MODE "Run Emulation as fast as possible" OFF)

include(CMakeDependentOption)

cmake_dependent_option(FEATURE_DEBUGGER "Add Debugger to Desktop-App" ON FEATURE_DESKTOP OFF)
cmake_dependent_option(FEATURE_CONSOLE "Add Console to Desktop App" ON FEATURE_DESKTOP OFF)

cmake_dependent_option(FEATURE_GAMEBOY_CGB_SUPPORT "Gameboy supports CGB Games" ON FEATURE_CGB OFF)
cmake_dependent_option(FEATURE_ONLINE_MULTIPLAYER "TCP Link Cable Support on Gameboy" ON FEATURE_CGB OFF)

cmake_dependent_option(FEATURE_NES_NTSC "NTSC Region" ON FEATURE_NES OFF)
cmake_dependent_option(FEATURE_LOCAL_MULTIPLAYER "Add local Multiplayer support" ON FEATURE_NES OFF)

include_directories(${CMAKE_SOURCE_DIR}/src)

if(FEATURE_DEBUGGER)
# Fehlerhafte asserts in arm_disasm
add_compile_definitions(NDEBUG)
endif()

if(FEATURE_NES_NTSC)
  add_compile_definitions(FEATURE_NTSC)
endif()

if(FEATURE_LOCAL_MULTIPLAYER)
  add_compile_definitions(FEATURE_LOCAL_MULTIPLAYER)
endif()

if(FEATURE_ONLINE_MULTIPLAYER)
  add_compile_definitions(FEATURE_ONLINE_MULTIPLAYER)
endif()

if(FEATURE_DEBUGGER)
  add_compile_definitions(FEATURE_DEBUGGER)
endif()

if(PROFILE_MODE)
  set(CMAKE_BUILD_TYPE RelWithDebInfo)
  add_compile_definitions(PROFILE_MODE)
endif()


if(FEATURE_TEST_SUITE)

  include(${CMAKE_SOURCE_DIR}/cmake/features/tests.cmake)

else()

  if(FEATURE_DESKTOP)

  if(WIN32)
    if(NOT (CMAKE_GENERATOR MATCHES "Visual Studio"))
        # MinGW Bibliotheken statisch verlinken (libwinpthread, libgcc, libstdc++)
        add_link_options(-static)
      endif()
    endif()
    add_compile_definitions(BUILD_DESKTOP)

    include(${CMAKE_SOURCE_DIR}/cmake/features/desktop.cmake)

  else()

    if(FEATURE_WEB)

      add_compile_definitions(BUILD_WEB)
      add_compile_options("-pthread")
      add_link_options("-pthread")

      include(${CMAKE_SOURCE_DIR}/cmake/features/web.cmake)

    else()

      add_compile_definitions(BUILD_LIBRETRO_CORE)

      include(${CMAKE_SOURCE_DIR}/cmake/features/libretro.cmake)

    endif()

  endif()

endif()

if(FEATURE_NES)
add_compile_definitions(BUILD_NES)
include(${CMAKE_SOURCE_DIR}/cmake/features/nes.cmake)
endif()

if(FEATURE_CGB)
add_compile_definitions(BUILD_CGB)
include(${CMAKE_SOURCE_DIR}/cmake/features/cgb.cmake)
endif()

if(FEATURE_GBA)
add_compile_definitions(BUILD_GBA)
include(${CMAKE_SOURCE_DIR}/cmake/features/gba.cmake)
endif()

if(FEATURE_NDS)
add_compile_definitions(BUILD_NDS)
include(${CMAKE_SOURCE_DIR}/cmake/features/nds.cmake)
endif()


add_library(stringlib
  src/framework/stringlib.h
  src/framework/stringlib.cpp
)

target_link_libraries(AMSEL stringlib)

if(WIN32)
target_link_libraries(AMSEL wsock32)
endif()
