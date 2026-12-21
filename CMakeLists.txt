# SPDX-License-Identifier: GPL-3.0-or-later
# FixSomeBits UVPConvert
# Copyright (c) 2026 Markus Debus

cmake_minimum_required(VERSION 3.16)
project(UVPConvert VERSION 1.2.8 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release)
endif()

# libspeex (BSD-3-Clause, third_party/speex) for reading the older Speex variant
file(GLOB SPEEX_SOURCES third_party/speex/libspeex/*.c)
add_library(speex STATIC ${SPEEX_SOURCES})
target_include_directories(speex PUBLIC third_party/speex/include PRIVATE third_party/speex/libspeex)
target_compile_definitions(speex PRIVATE FLOATING_POINT USE_SMALLFT EXPORT=)
if(MSVC)
    target_compile_options(speex PRIVATE /W0)
    target_compile_definitions(speex PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(speex PRIVATE -w)
endif()

# LAME 3.100 (LGPL-2.0-or-later, third_party/lame) for writing MP3
file(GLOB LAME_SOURCES third_party/lame/libmp3lame/*.c third_party/lame/libmp3lame/vector/*.c)
add_library(mp3lame STATIC ${LAME_SOURCES})
target_include_directories(mp3lame PUBLIC third_party/lame/include
    PRIVATE third_party/lame third_party/lame/libmp3lame)
target_compile_definitions(mp3lame PRIVATE HAVE_CONFIG_H)
if(MSVC)
    target_compile_options(mp3lame PRIVATE /W0)
    target_compile_definitions(mp3lame PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(mp3lame PRIVATE -w)
endif()

# Audio core shared by the command line tool and the GUI
add_library(uvpcore STATIC
    src/converter.cpp
    src/g722.cpp
    src/uvp.cpp
    src/wav.cpp
    src/dsp.cpp
    src/mp3.cpp
)
# minimp3 (CC0, header only, third_party/minimp3) for reading MP3
target_include_directories(uvpcore PUBLIC src PRIVATE third_party/minimp3)
target_link_libraries(uvpcore PUBLIC speex mp3lame)
if(NOT WIN32)
    target_link_libraries(uvpcore PUBLIC m)
endif()

# Program: on Windows one EXE for GUI and command line, elsewhere command line only
if(WIN32)
    enable_language(RC)
    add_executable(UVPConvert
        src/app_main.cpp
        src/main.cpp
        src/gui_main.cpp
        src/gui_strings.cpp
        res/UVPConvert.rc
    )
    target_link_libraries(UVPConvert PRIVATE uvpcore comctl32 comdlg32 shell32 ole32 uuid winmm uxtheme gdi32 advapi32)
else()
    add_executable(UVPConvert src/main.cpp)
    target_link_libraries(UVPConvert PRIVATE uvpcore)
endif()

foreach(t uvpcore UVPConvert)
    if(NOT TARGET ${t})
        continue()
    endif()
    if(MSVC)
        target_compile_options(${t} PRIVATE /W4 /utf-8)
        target_compile_definitions(${t} PRIVATE _CRT_SECURE_NO_WARNINGS UNICODE _UNICODE)
        set_property(TARGET ${t} PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    else()
        target_compile_options(${t} PRIVATE -Wall -Wextra)
    endif()
endforeach()

# Console subsystem on purpose: shells wait for the program and get its output;
# the manifest (consoleAllocationPolicy "detached") avoids a console window
# when the GUI is started from Explorer.
if(MSVC)
    # The manifest comes from the resource script.
    set_property(TARGET UVPConvert APPEND_STRING PROPERTY LINK_FLAGS " /MANIFEST:NO /SUBSYSTEM:CONSOLE")
elseif(WIN32)
    target_link_options(UVPConvert PRIVATE -municode -mconsole -static -s)
endif()
