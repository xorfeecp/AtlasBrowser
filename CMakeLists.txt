cmake_minimum_required(VERSION 3.21)
project(Atlas VERSION 0.4.0 LANGUAGES CXX)

if(NOT WIN32)
  message(FATAL_ERROR "Atlas targets Windows only (it embeds Microsoft Edge WebView2). "
                      "The logic unit tests also build on their own: cmake -S tests -B build-tests")
endif()

# MSVC builds must never pick up MinGW/MSYS2 headers or libs that happen to be on PATH
# (Qt's zlib/png/etc. dependency lookups would otherwise find C:/msys64/*).
if(MSVC)
  list(APPEND CMAKE_IGNORE_PREFIX_PATH C:/msys64 C:/msys64/ucrt64 C:/msys64/mingw64 C:/msys64/usr C:/msys64/clang64)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

# Commit the build came from (CI passes -DSB_COMMIT=<sha>); the update notifier compares it with the latest release.
set(SB_COMMIT "" CACHE STRING "Source commit of this build")

option(SB_WEBVIEW2_STATIC_LOADER "MSVC only: link WebView2LoaderStatic.lib instead of shipping WebView2Loader.dll" OFF)
option(ATLAS_BUILD_CLASSIC "Build the classic Atlas.exe (frozen sources in stable/)" ON)
option(ATLAS_BUILD_REDESIGN "Build AtlasBrowser-Redesign.exe (sources in src/)" ON)
option(ATLAS_BUILD_TESTS "Build the unit tests and the WebView2 extension test harness" ON)

find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets Network Sql Svg)

include(cmake/WebView2.cmake)

file(GLOB SB_FONTS CONFIGURE_DEPENDS resources/fonts/*.ttf resources/fonts/*.otf)

# ---- keep the binaries small: the size flags use /O1; drop CMake's default /O2 so cl doesn't warn D9025.
if(MSVC)
  foreach(_cfg CMAKE_CXX_FLAGS_RELEASE CMAKE_CXX_FLAGS_MINSIZEREL)
    string(REPLACE "/O2" "" ${_cfg} "${${_cfg}}")
  endforeach()
endif()

# ---------------------------------------------------------------------------------------------------------------
# atlas_add_browser(<target> SOURCE_DIR <dir> QRC <file> RC <file> VERSION <x.y.z>)
# Both executables use the same build technology, flags, fonts and WebView2 loader. They differ only in sources.
function(atlas_add_browser target)
  cmake_parse_arguments(A "" "SOURCE_DIR;QRC;RC;VERSION" "" ${ARGN})
  file(GLOB_RECURSE _srcs CONFIGURE_DEPENDS ${A_SOURCE_DIR}/*.cpp ${A_SOURCE_DIR}/*.h)
  qt_add_executable(${target} WIN32 ${_srcs} ${A_QRC} ${A_RC}
    ${CMAKE_SOURCE_DIR}/shared/InstanceLock.cpp ${CMAKE_SOURCE_DIR}/shared/InstanceLock.h)
  target_include_directories(${target} PRIVATE ${A_SOURCE_DIR} ${CMAKE_SOURCE_DIR}/shared "${WEBVIEW2_INCLUDE_DIR}")
  if(SB_FONTS AND target STREQUAL "Atlas")   # the redesign uses Windows' Segoe UI Variable; only classic Atlas.exe bundles fonts
    qt_add_resources(${target} ${target}_fonts PREFIX "/fonts" BASE ${CMAKE_SOURCE_DIR}/resources/fonts FILES ${SB_FONTS})
  endif()
  target_compile_definitions(${target} PRIVATE
    UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX
    QT_NO_KEYWORDS_FOR_SIGNALS_ONLY
    SB_VERSION="${A_VERSION}"
    SB_COMMIT="${SB_COMMIT}")
  target_link_libraries(${target} PRIVATE
    Qt6::Widgets Qt6::Network Qt6::Sql Qt6::Svg
    dwmapi ole32 oleaut32 shlwapi shell32 uuid version advapi32 crypt32 psapi dbghelp)
  if(SB_WEBVIEW2_STATIC_LOADER AND MSVC)
    target_compile_definitions(${target} PRIVATE SB_WEBVIEW2_STATIC=1)
    target_link_libraries(${target} PRIVATE "${WEBVIEW2_STATIC_LIB}")
  else()
    add_custom_command(TARGET ${target} POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_if_different "${WEBVIEW2_LOADER_DLL}" "$<TARGET_FILE_DIR:${target}>"
      COMMENT "Copying WebView2Loader.dll")
  endif()
  if(MSVC)
    target_compile_options(${target} PRIVATE /W3 /permissive- /Zc:__cplusplus /utf-8 /bigobj
      $<$<CONFIG:Release,MinSizeRel>:/O1 /Gy /GL>)
    # app.rc embeds our own manifest, so stop the linker generating a second one
    target_link_options(${target} PRIVATE /MANIFEST:NO
      $<$<CONFIG:Release,MinSizeRel>:/OPT:REF /OPT:ICF /LTCG>)
  else()
    target_compile_options(${target} PRIVATE -Wall -Wno-unknown-pragmas
      $<$<CONFIG:Release,MinSizeRel>:-Os -ffunction-sections -fdata-sections>)
    target_link_options(${target} PRIVATE $<$<CONFIG:Release,MinSizeRel>:-s -Wl,--gc-sections>)
  endif()
  install(TARGETS ${target} RUNTIME DESTINATION .)
endfunction()

# Classic Atlas.exe: the sources as they were before the redesign (stable/), plus the shared data lock.
if(ATLAS_BUILD_CLASSIC)
  atlas_add_browser(Atlas
    SOURCE_DIR ${CMAKE_SOURCE_DIR}/stable/src
    QRC ${CMAKE_SOURCE_DIR}/stable/resources/resources.qrc
    RC ${CMAKE_SOURCE_DIR}/stable/resources/app.rc
    VERSION 0.2.0)
endif()

# AtlasBrowser-Redesign.exe: the three-edition redesign (src/). Same data folder, separate executable.
if(ATLAS_BUILD_REDESIGN)
  atlas_add_browser(AtlasBrowser-Redesign
    SOURCE_DIR ${CMAKE_SOURCE_DIR}/src
    QRC ${CMAKE_SOURCE_DIR}/resources/resources.qrc
    RC ${CMAKE_SOURCE_DIR}/resources/app_redesign.rc
    VERSION ${PROJECT_VERSION})
  target_compile_definitions(AtlasBrowser-Redesign PRIVATE ATLAS_REDESIGN=1)
  if(MSVC)   # a PDB beside the build (never shipped): CI turns crash dumps into readable stacks
    target_compile_options(AtlasBrowser-Redesign PRIVATE /Zi)
    target_link_options(AtlasBrowser-Redesign PRIVATE /DEBUG $<$<CONFIG:Release,MinSizeRel>:/OPT:REF /OPT:ICF>)
  endif()
endif()

if(NOT SB_WEBVIEW2_STATIC_LOADER)
  install(FILES "${WEBVIEW2_LOADER_DLL}" DESTINATION .)
endif()

if(ATLAS_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()
