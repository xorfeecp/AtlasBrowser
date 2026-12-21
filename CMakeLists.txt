cmake_minimum_required(VERSION 3.21)
project(Atlas VERSION 0.2.0 LANGUAGES CXX)

if(NOT WIN32)
  message(FATAL_ERROR "Atlas targets Windows only (it embeds Microsoft Edge WebView2).")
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

find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets Network Sql Svg)

include(cmake/WebView2.cmake)

file(GLOB_RECURSE SB_SOURCES CONFIGURE_DEPENDS
  ${CMAKE_SOURCE_DIR}/src/*.cpp
  ${CMAKE_SOURCE_DIR}/src/*.h)

qt_add_executable(Atlas WIN32
  ${SB_SOURCES}
  resources/resources.qrc
  resources/app.rc)

target_include_directories(Atlas PRIVATE src "${WEBVIEW2_INCLUDE_DIR}")

# Optional brand fonts: anything in resources/fonts is compiled in under :/fonts
# (run tools/fetch-fonts.ps1 to download Plus Jakarta Sans + Inter, both OFL).
file(GLOB SB_FONTS CONFIGURE_DEPENDS resources/fonts/*.ttf resources/fonts/*.otf)
if(SB_FONTS)
  qt_add_resources(Atlas sb_fonts PREFIX "/fonts" BASE resources/fonts FILES ${SB_FONTS})
endif()

target_compile_definitions(Atlas PRIVATE
  UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX
  QT_NO_KEYWORDS_FOR_SIGNALS_ONLY
  SB_VERSION="${PROJECT_VERSION}"
  SB_COMMIT="${SB_COMMIT}")

target_link_libraries(Atlas PRIVATE
  Qt6::Widgets Qt6::Network Qt6::Sql Qt6::Svg
  dwmapi ole32 oleaut32 shlwapi shell32 uuid version advapi32 crypt32 psapi)

if(SB_WEBVIEW2_STATIC_LOADER AND MSVC)
  target_compile_definitions(Atlas PRIVATE SB_WEBVIEW2_STATIC=1)
  target_link_libraries(Atlas PRIVATE "${WEBVIEW2_STATIC_LIB}")
else()
  add_custom_command(TARGET Atlas POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${WEBVIEW2_LOADER_DLL}" "$<TARGET_FILE_DIR:Atlas>"
    COMMENT "Copying WebView2Loader.dll")
endif()

# ---- keep the binary small -------------------------------------------------
if(MSVC)
  # The size flags below use /O1; drop CMake's default /O2 so cl doesn't warn D9025 on every file.
  foreach(_cfg CMAKE_CXX_FLAGS_RELEASE CMAKE_CXX_FLAGS_MINSIZEREL)
    string(REPLACE "/O2" "" ${_cfg} "${${_cfg}}")
  endforeach()
  target_compile_options(Atlas PRIVATE /W3 /permissive- /Zc:__cplusplus /utf-8
    $<$<CONFIG:Release,MinSizeRel>:/O1 /Gy /GL>)
  # app.rc embeds our own manifest, so stop the linker generating a second one
  target_link_options(Atlas PRIVATE /MANIFEST:NO
    $<$<CONFIG:Release,MinSizeRel>:/OPT:REF /OPT:ICF /LTCG>)
else()
  target_compile_options(Atlas PRIVATE -Wall -Wno-unknown-pragmas
    $<$<CONFIG:Release,MinSizeRel>:-Os -ffunction-sections -fdata-sections>)
  target_link_options(Atlas PRIVATE
    $<$<CONFIG:Release,MinSizeRel>:-s -Wl,--gc-sections>)
endif()

install(TARGETS Atlas RUNTIME DESTINATION .)
if(NOT SB_WEBVIEW2_STATIC_LOADER)
  install(FILES "${WEBVIEW2_LOADER_DLL}" DESTINATION .)
endif()
