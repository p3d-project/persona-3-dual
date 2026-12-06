cmake_minimum_required(VERSION 3.23)

project(persona_3_dual LANGUAGES C CXX)

option(P3D_BUILD_TESTS "Build host-side unit tests" ON)
option(P3D_BUILD_NDS "Build Nintendo DS ROM target (WIP)" OFF)
option(P3D_BUILD_PC "Build native PC (SDL3 + OpenGL 3.3) executable" OFF)
option(P3D_BUILD_WEB "Build WebAssembly (Emscripten + SDL3 + WebGL 2.0) bundle" OFF)
option(P3D_BUILD_3DS "Build Nintendo 3DS (.3dsx) via devkitARM + SDL3" OFF)
option(P3D_BUILD_ANDROID "Build Android shared library (libmain.so) via NDK + SDL3" OFF)
option(P3D_BUILD_IOS "Build iOS (.app bundle) via Xcode + SDL3" OFF)
option(P3D_ENABLE_ASSETS "Enable CMake-driven asset generation target" ON)
option(P3D_ENABLE_SDCARD "Enable CMake-driven sdcard packaging target" ON)
option(P3D_USE_BUNDLED_AEGIS_ENGINE "Use bundled libs/aegis_engine CMake target" ON)
option(P3D_BUILD_AEGIS_ENGINE_TESTS "Build bundled Aegis Engine tests from root project" OFF)
option(P3D_USE_CCACHE "Enable ccache compiler launcher if found" ON)

set(P3D_BLOCKSDS_ROOT "$ENV{BLOCKSDS}" CACHE PATH "Path to BlocksDS core root")

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

include(cmake/ProjectConfig.cmake)
include(cmake/LibraryTargets.cmake)
include(cmake/FlatBuffers.cmake)

if(P3D_ENABLE_ASSETS)
    include(cmake/Assets.cmake)
endif()

if(P3D_ENABLE_SDCARD)
    include(cmake/Packaging.cmake)
endif()

if(P3D_BUILD_TESTS OR P3D_BUILD_AEGIS_ENGINE_TESTS)
    enable_testing()
endif()

if(P3D_BUILD_TESTS)
    add_subdirectory(tests)
endif()

if(P3D_BUILD_NDS)
    include(cmake/NDS.cmake)
endif()

if(P3D_BUILD_PC)
    include(cmake/PC.cmake)
endif()

if(P3D_BUILD_WEB)
    include(cmake/Web.cmake)
endif()

if(P3D_BUILD_3DS)
    include(cmake/N3DS.cmake)
endif()

if(P3D_BUILD_ANDROID)
    include(cmake/Android.cmake)
endif()

if(P3D_BUILD_IOS)
    include(cmake/iOS.cmake)
endif()
