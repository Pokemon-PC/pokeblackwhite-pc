cmake_minimum_required(VERSION 3.20)
project(pokeblackwhite_pc C)

# Black or White (same disassembly, different code and data)
set(PBW_VERSION black CACHE STRING "Game: black or white")
set_property(CACHE PBW_VERSION PROPERTY STRINGS black white)
if(PBW_VERSION STREQUAL "white")
    set(PBW_RC_DEFAULT ${CMAKE_SOURCE_DIR}/build/rc_w)
    set(PBW_RC_FR_DEFAULT ${CMAKE_SOURCE_DIR}/build/rc_wfr)
    set(PBW_EXE pokewhite)
elseif(PBW_VERSION STREQUAL "black")
    set(PBW_RC_DEFAULT ${CMAKE_SOURCE_DIR}/build/rc)
    set(PBW_RC_FR_DEFAULT ${CMAKE_SOURCE_DIR}/build/rc_fr)
    set(PBW_EXE pokeblack)
else()
    message(FATAL_ERROR "PBW_VERSION must be black or white")
endif()

# Recompiled game code: python tools/recomp/recomp.py ../pokeblack build/rc --rom <Black ROM>
# (White: ... build/rc_w --version white)
set(PBW_RC_DIR ${PBW_RC_DEFAULT} CACHE PATH "Recompiled C of the English ROM (tools/recomp/recomp.py --lang en)")
set(PBW_RC_FR_DIR ${PBW_RC_FR_DEFAULT} CACHE PATH "Recompiled C of the French ROM (tools/recomp/recomp.py --lang fr)")
file(GLOB PBW_RC_SOURCES CONFIGURE_DEPENDS ${PBW_RC_DIR}/*.c)
if(NOT PBW_RC_SOURCES)
    message(FATAL_ERROR "No recompiled code in ${PBW_RC_DIR}: run tools/recomp/recomp.py first")
endif()
file(GLOB PBW_RC_FR_SOURCES CONFIGURE_DEPENDS ${PBW_RC_FR_DIR}/*.c)
if(PBW_RC_FR_SOURCES)
    list(APPEND PBW_RC_SOURCES ${PBW_RC_FR_SOURCES})
else()
    message(WARNING "No French code in ${PBW_RC_FR_DIR}: English only")
    list(APPEND PBW_RC_SOURCES ${CMAKE_SOURCE_DIR}/src/runtime/nofr.c)
endif()

list(APPEND CMAKE_MODULE_PATH ${CMAKE_SOURCE_DIR}/cmake)
include(PbwSDL2)

# PBW_RELEASE=ON: the build given to players (tools/package.py): no debug
# information, stripped, no console window (messages: <game>.log / box)
option(PBW_RELEASE "Player build: no debug info, stripped, no console" OFF)
if(PBW_RELEASE)
    set(PBW_DEBUG_FLAGS "")
else()
    set(PBW_DEBUG_FLAGS -g)
endif()

add_library(pbw_game STATIC ${PBW_RC_SOURCES})
target_include_directories(pbw_game PRIVATE src/runtime)
target_compile_options(pbw_game PRIVATE -O1 $<$<NOT:$<BOOL:${PBW_RELEASE}>>:-g1> -w -fno-strict-aliasing -fwrapv)

add_executable(${PBW_EXE}
    src/runtime/main.c src/runtime/config.c src/runtime/mem.c src/runtime/rom.c src/runtime/cpu.c
    src/runtime/io.c src/runtime/bios.c src/runtime/card.c src/runtime/arm7.c
    src/runtime/dispatch.c src/runtime/thread.c src/runtime/watchdog.c src/runtime/hle.c
    src/runtime/interp.c
    src/video/screen.c src/video/ppu.c src/video/vram.c src/video/gpu3d.c src/audio/snd.c)
target_include_directories(${PBW_EXE} PRIVATE src/runtime)
target_compile_options(${PBW_EXE} PRIVATE -O2 ${PBW_DEBUG_FLAGS} -Wall -Wno-unused-function -fno-strict-aliasing -fwrapv)
if(PBW_RELEASE)
    target_link_options(${PBW_EXE} PRIVATE -s -mwindows)
endif()
if(PBW_VERSION STREQUAL "white")
    target_compile_definitions(${PBW_EXE} PRIVATE PBW_WHITE)
endif()
target_link_libraries(${PBW_EXE} PRIVATE pbw_game pbw::SDL2 winmm)
