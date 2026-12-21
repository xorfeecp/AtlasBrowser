# Real-engine extension tests: the redesign's own Engine / WebView / Extensions / ExtensionPopupHost code against the
# installed WebView2 runtime, with an unpacked MV3 fixture (fixtures/atlas-test-ext).
file(GLOB_RECURSE _app CONFIGURE_DEPENDS ${ATLAS_ROOT}/src/*.cpp ${ATLAS_ROOT}/src/*.h)
list(FILTER _app EXCLUDE REGEX ".*/src/main\\.cpp$")
qt_add_executable(atlas_extension_tests WIN32 harness.cpp ${_app}
  ${ATLAS_ROOT}/resources/resources.qrc ${ATLAS_ROOT}/shared/InstanceLock.cpp)
target_include_directories(atlas_extension_tests PRIVATE ${ATLAS_ROOT}/src ${ATLAS_ROOT}/shared "${WEBVIEW2_INCLUDE_DIR}")
target_compile_definitions(atlas_extension_tests PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX
  QT_NO_KEYWORDS_FOR_SIGNALS_ONLY SB_VERSION="${PROJECT_VERSION}" SB_COMMIT="" ATLAS_REDESIGN=1)
target_link_libraries(atlas_extension_tests PRIVATE Qt6::Widgets Qt6::Network Qt6::Sql Qt6::Svg
  dwmapi ole32 oleaut32 shlwapi shell32 uuid version advapi32 crypt32 psapi dbghelp)
if(MSVC)
  target_compile_options(atlas_extension_tests PRIVATE /W3 /permissive- /Zc:__cplusplus /utf-8 /bigobj)
endif()
add_custom_command(TARGET atlas_extension_tests POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${WEBVIEW2_LOADER_DLL}" "$<TARGET_FILE_DIR:atlas_extension_tests>")
