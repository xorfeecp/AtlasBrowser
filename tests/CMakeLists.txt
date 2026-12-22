# Atlas unit tests (logic that doesn't need a window or WebView2) + the WebView2 extension test harness (Windows).
# Built by the main project on Windows, or on its own anywhere:  cmake -S tests -B build-tests && ctest --test-dir build-tests
cmake_minimum_required(VERSION 3.21)
if(NOT DEFINED PROJECT_NAME)
  project(AtlasTests LANGUAGES CXX)
  set(CMAKE_CXX_STANDARD 20)
  set(CMAKE_CXX_STANDARD_REQUIRED ON)
  set(CMAKE_AUTOMOC ON)
  enable_testing()
endif()

find_package(Qt6 REQUIRED COMPONENTS Core Gui Sql Network Test)

set(ATLAS_ROOT ${CMAKE_CURRENT_LIST_DIR}/..)
set(ATLAS_LOGIC_SOURCES
  ${ATLAS_ROOT}/shared/InstanceLock.cpp
  ${ATLAS_ROOT}/src/app/Paths.cpp
  ${ATLAS_ROOT}/src/app/Edition.cpp
  ${ATLAS_ROOT}/src/app/BackupManager.cpp
  ${ATLAS_ROOT}/src/app/Localization.cpp
  ${ATLAS_ROOT}/src/storage/Database.cpp
  ${ATLAS_ROOT}/src/storage/Migrations.cpp
  ${ATLAS_ROOT}/src/features/Search.cpp
  ${ATLAS_ROOT}/src/model/Workspace.cpp
  ${ATLAS_ROOT}/src/perf/PerfPolicy.cpp
  ${ATLAS_ROOT}/src/features/ExtensionManifest.cpp
)
add_library(atlas_logic STATIC ${ATLAS_LOGIC_SOURCES})
target_include_directories(atlas_logic PUBLIC ${ATLAS_ROOT}/src ${ATLAS_ROOT}/shared)
target_link_libraries(atlas_logic PUBLIC Qt6::Core Qt6::Gui Qt6::Sql Qt6::Network)
if(WIN32)
  target_compile_definitions(atlas_logic PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
endif()
if(MSVC)
  target_compile_options(atlas_logic PUBLIC /utf-8 /permissive- /Zc:__cplusplus)
endif()

foreach(t tst_instancelock tst_migrations tst_edition tst_search tst_backup tst_perfpolicy tst_extmanifest tst_bookmarks)
  add_executable(${t} ${t}.cpp)
  target_link_libraries(${t} PRIVATE atlas_logic Qt6::Test)
  add_test(NAME ${t} COMMAND ${t})
endforeach()

# Real-engine extension tests: load a test extension into WebView2 and check what it actually does.
if(WIN32 AND TARGET Qt6::Widgets AND DEFINED WEBVIEW2_INCLUDE_DIR)
  add_subdirectory(extensions)
endif()
