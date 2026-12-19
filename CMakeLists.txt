cmake_minimum_required(VERSION 3.21)

project(OpenVideoLibraryCpp LANGUAGES CXX RC)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Locate the pinned media-enabled CEF binary distribution.
set(_default_cef_root
  "${CMAKE_CURRENT_SOURCE_DIR}/../app/.runtime-cache/158.0.7-g8900448/cef_binary_158.0.7+g8900448+chromium-158.0.8127.108_windows64_minimal"
)
if(NOT DEFINED CEF_ROOT OR "${CEF_ROOT}" STREQUAL "")
  if(DEFINED ENV{CEF_ROOT} AND NOT "$ENV{CEF_ROOT}" STREQUAL "")
    set(CEF_ROOT "$ENV{CEF_ROOT}" CACHE PATH "Path to CEF binary distribution")
  else()
    get_filename_component(_resolved_cef_root "${_default_cef_root}" ABSOLUTE)
    set(CEF_ROOT "${_resolved_cef_root}" CACHE PATH "Path to CEF binary distribution")
  endif()
endif()

if(NOT EXISTS "${CEF_ROOT}/cmake/FindCEF.cmake")
  message(FATAL_ERROR "CEF_ROOT ('${CEF_ROOT}') does not contain cmake/FindCEF.cmake. Pass -DCEF_ROOT=<path>.")
endif()

# The app uses a single executable with settings.no_sandbox = true rather than bootstrap.exe.
set(USE_SANDBOX OFF CACHE BOOL "Disable CEF sandbox bootstrap" FORCE)
set(USE_ATL OFF CACHE BOOL "Disable ATL requirement" FORCE)

list(APPEND CMAKE_MODULE_PATH "${CEF_ROOT}/cmake")
find_package(CEF REQUIRED)

# Build libcef_dll_wrapper from the CEF distribution.
add_subdirectory("${CEF_LIBCEF_DLL_WRAPPER_PATH}" libcef_dll_wrapper)

# The minimal CEF distribution only ships Release/libcef.lib; use it for all configs.
ADD_LOGICAL_TARGET("libcef_lib" "${CEF_LIB_RELEASE}" "${CEF_LIB_RELEASE}")

set(APP_SOURCES
  src/app.cpp
  src/app.h
  src/client.cpp
  src/client.h
  src/downloader.cpp
  src/downloader.h
  src/library.cpp
  src/library.h
  src/main.cpp
  src/main_window.cpp
  src/main_window.h
  src/resource.h
  src/util.cpp
  src/util.h
  src/app.rc
)

add_executable(OpenVideoLibrary WIN32 ${APP_SOURCES})
SET_EXECUTABLE_TARGET_PROPERTIES(OpenVideoLibrary)
add_dependencies(OpenVideoLibrary libcef_dll_wrapper)

target_compile_definitions(OpenVideoLibrary PRIVATE
  UNICODE
  _UNICODE
  NOMINMAX
  WIN32_LEAN_AND_MEAN
  _CRT_SECURE_NO_WARNINGS
)

target_link_libraries(OpenVideoLibrary PRIVATE
  libcef_lib
  libcef_dll_wrapper
  ${CEF_STANDARD_LIBS}
  comctl32.lib
  comdlg32.lib
  dwmapi.lib
  shell32.lib
  ole32.lib
  uxtheme.lib
  urlmon.lib
  wininet.lib
)

# Copy CEF runtime binaries, resources, and app resources next to the executable.
set(_out_dir "$<TARGET_FILE_DIR:OpenVideoLibrary>")

foreach(_bin ${CEF_BINARY_FILES})
  if(EXISTS "${CEF_BINARY_DIR_RELEASE}/${_bin}")
    add_custom_command(TARGET OpenVideoLibrary POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CEF_BINARY_DIR_RELEASE}/${_bin}"
        "${_out_dir}/${_bin}"
    )
  endif()
endforeach()

foreach(_res ${CEF_RESOURCE_FILES})
  if(IS_DIRECTORY "${CEF_RESOURCE_DIR}/${_res}")
    add_custom_command(TARGET OpenVideoLibrary POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CEF_RESOURCE_DIR}/${_res}"
        "${_out_dir}/${_res}"
    )
  elseif(EXISTS "${CEF_RESOURCE_DIR}/${_res}")
    add_custom_command(TARGET OpenVideoLibrary POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CEF_RESOURCE_DIR}/${_res}"
        "${_out_dir}/${_res}"
    )
  endif()
endforeach()

add_custom_command(TARGET OpenVideoLibrary POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E make_directory "${_out_dir}/resources"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "${CMAKE_CURRENT_SOURCE_DIR}/resources/home.html"
    "${_out_dir}/resources/home.html"
)

foreach(_notice LICENSE.txt CREDITS.html)
  if(EXISTS "${CEF_ROOT}/${_notice}")
    add_custom_command(TARGET OpenVideoLibrary POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CEF_ROOT}/${_notice}"
        "${_out_dir}/${_notice}"
    )
  endif()
endforeach()

set_property(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" PROPERTY VS_STARTUP_PROJECT OpenVideoLibrary)
