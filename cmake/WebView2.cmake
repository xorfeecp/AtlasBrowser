# Fetches the Microsoft.Web.WebView2 NuGet package (it is a zip) at configure time.
# Only headers + the tiny loader are used; the browser engine itself is the
# Evergreen WebView2 Runtime that ships with Windows 10/11.
#
# Override with -DWEBVIEW2_SDK_DIR=<folder containing build/native/include/WebView2.h>
# if you already have the package (e.g. from `nuget install` or Visual Studio).

set(WEBVIEW2_VERSION "1.0.2903.40" CACHE STRING "Microsoft.Web.WebView2 NuGet version")
set(WEBVIEW2_SDK_DIR "" CACHE PATH "Pre-extracted WebView2 NuGet package (optional)")

if(WEBVIEW2_SDK_DIR)
  set(_wv2_root "${WEBVIEW2_SDK_DIR}")
else()
  set(_wv2_root "${CMAKE_BINARY_DIR}/_deps/webview2-${WEBVIEW2_VERSION}")
  if(NOT EXISTS "${_wv2_root}/build/native/include/WebView2.h")
    set(_pkg "${CMAKE_BINARY_DIR}/_deps/webview2-${WEBVIEW2_VERSION}.nupkg")
    message(STATUS "Downloading WebView2 SDK ${WEBVIEW2_VERSION} from nuget.org")
    file(DOWNLOAD
      "https://www.nuget.org/api/v2/package/Microsoft.Web.WebView2/${WEBVIEW2_VERSION}"
      "${_pkg}" STATUS _st TLS_VERIFY ON)
    list(GET _st 0 _code)
    if(NOT _code EQUAL 0)
      list(GET _st 1 _msg)
      message(FATAL_ERROR "WebView2 download failed: ${_msg}. "
        "Download the .nupkg manually, unzip it, and pass -DWEBVIEW2_SDK_DIR=<folder>.")
    endif()
    file(ARCHIVE_EXTRACT INPUT "${_pkg}" DESTINATION "${_wv2_root}")
  endif()
endif()

if(CMAKE_SYSTEM_PROCESSOR MATCHES "ARM64|aarch64")
  set(_wv2_arch arm64)
elseif(CMAKE_SIZEOF_VOID_P EQUAL 8)
  set(_wv2_arch x64)
else()
  set(_wv2_arch x86)
endif()

set(WEBVIEW2_INCLUDE_DIR "${_wv2_root}/build/native/include")
set(WEBVIEW2_LOADER_DLL  "${_wv2_root}/build/native/${_wv2_arch}/WebView2Loader.dll")
set(WEBVIEW2_STATIC_LIB  "${_wv2_root}/build/native/${_wv2_arch}/WebView2LoaderStatic.lib")

if(NOT EXISTS "${WEBVIEW2_INCLUDE_DIR}/WebView2.h")
  message(FATAL_ERROR "WebView2.h not found in ${WEBVIEW2_INCLUDE_DIR}")
endif()
message(STATUS "WebView2 SDK: ${_wv2_root} (${_wv2_arch})")
