
include_directories(PUBLIC include)
include_directories(PUBLIC include_deps)
include_directories(PUBLIC .)
include_directories(PUBLIC source)
include_directories(PUBLIC deps/imgui)
include_directories(PUBLIC deps/imgui/backends)
include_directories(PUBLIC deps/rtaudio)
include_directories(PUBLIC deps/whereami/src)
include_directories(PUBLIC deps/cereal/include)


add_executable(AMSEL
src/framework/common.cpp src/framework/common.h
src/console/console.h
src/console/console.cpp
src/framework/locale.h
src/framework/locale.cpp
src/console/dummy_implementation.h
src/framework/global_web.cpp
)
target_compile_options(AMSEL PUBLIC -Wall -DNDEBUG -flto)

# target_compile_options(AMSEL PUBLIC -Wall -Wextra -Wpedantic -fsanitize=undefined -fno-omit-frame-pointer -fno-sanitize-merge)

# target_link_options(AMSEL PUBLIC -fsanitize=undefined -fno-omit-frame-pointer -fno-sanitize-merge)

set_target_properties(AMSEL PROPERTIES LINK_FLAGS "--bind --emit-tsd AMSEL.d.ts -flto -s PTHREAD_POOL_SIZE=4 -s TOTAL_STACK=16mb -s INITIAL_MEMORY=256mb -s EXPORT_ES6=1 -s ALLOW_MEMORY_GROWTH=1 -s NO_EXIT_RUNTIME=1 -s SINGLE_FILE=1 -s ERROR_ON_UNDEFINED_SYMBOLS=0 -O3 -s WASM=1 -Wall -s MODULARIZE=1")


set(WEB_BASE "${PROJECT_SOURCE_DIR}/src/web")

make_directory(${WEB_BASE}/src/emscripten)

add_custom_command(
        TARGET AMSEL POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy
                ${CMAKE_BINARY_DIR}/AMSEL.js
                ${WEB_BASE}/src/emscripten/)

add_custom_command(
        TARGET AMSEL POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy
                ${CMAKE_BINARY_DIR}/AMSEL.d.ts
                ${WEB_BASE}/src/emscripten/)

file(COPY "${CMAKE_SOURCE_DIR}/src/framework/locales" DESTINATION "${WEB_BASE}/src/assets")


