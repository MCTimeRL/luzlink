cmake_minimum_required(VERSION 3.21)
project(LuzLink CXX)

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
  message(FATAL_ERROR "LuzLink is x64 only")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_compile_definitions(NOMINMAX WIN32_LEAN_AND_MEAN)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")  # no VC++ redist needed

# LuzHook: its SDK headers and import library. Default: the luzhook repository next to this one, built.
set(LUZHOOK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../luzhook" CACHE PATH "LuzHook repository (sdk/inc, build/Release/LuzHook.lib)")
set(LUZHOOK_LIB "${LUZHOOK_DIR}/build/Release/LuzHook.lib" CACHE FILEPATH "LuzHook.lib")
if(NOT EXISTS "${LUZHOOK_DIR}/sdk/inc/main.h")
  message(FATAL_ERROR "LuzHook SDK not found in ${LUZHOOK_DIR}/sdk/inc (set LUZHOOK_DIR)")
endif()

# luzlink-core: everything that needs no game (state, wire format, interpolation, recordings). Tested offline.
add_library(luzlink-core STATIC
  core/src/wire.cpp
  core/src/interp.cpp
  core/src/recording.cpp
  core/src/simnet.cpp)
target_include_directories(luzlink-core PUBLIC core/include)
target_compile_options(luzlink-core PRIVATE /W4)

add_executable(coretest tests/coretest.cpp)
target_link_libraries(coretest PRIVATE luzlink-core)
target_compile_options(coretest PRIVATE /W4)

# LuzLink.asi: the plugin LuzHook loads from mods\Luz.
if(EXISTS "${LUZHOOK_LIB}")
  add_library(LuzLink SHARED plugin/main.cpp plugin/game.cpp plugin/ghost.cpp plugin/hud.cpp)
  set_target_properties(LuzLink PROPERTIES SUFFIX ".asi")
  target_include_directories(LuzLink PRIVATE "${LUZHOOK_DIR}/sdk/inc" plugin)
  target_link_libraries(LuzLink PRIVATE luzlink-core "${LUZHOOK_LIB}")
  target_compile_options(LuzLink PRIVATE /W4 /EHa)
  install(TARGETS LuzLink RUNTIME DESTINATION mods/Luz)
  install(FILES manifests/LuzLink.luz.json DESTINATION mods/Luz)
else()
  message(WARNING "LuzHook.lib not found (${LUZHOOK_LIB}): build LuzHook first; only luzlink-core and coretest are built")
endif()
