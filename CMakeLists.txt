cmake_minimum_required(VERSION 3.28...3.30)

include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/common/bootstrap.cmake" NO_POLICY_SCOPE)

project(${_name} VERSION ${_version} LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(ENABLE_FRONTEND_API "Use obs-frontend-api for UI functionality" ON)
option(ENABLE_QT "Use Qt functionality" ON)
option(BUILD_CORE_TESTS "Build unit tests for the audio mixer core" OFF)

if(WIN32)
  include(compilerconfig)
  include(defaults)
  include(helpers)
endif()

# Platform-independent DSP & mixer core library (also used by unit tests)
add_library(desktop_app_mixer_core STATIC
  src/core/audio-ring-buffer.hpp
  src/core/gain-math.hpp
  src/core/process-tree.hpp
  src/core/app-channel.hpp
  src/core/app-channel.cpp
  src/core/mixer-engine.hpp
  src/core/mixer-engine.cpp
)
target_include_directories(desktop_app_mixer_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_compile_features(desktop_app_mixer_core PUBLIC cxx_std_20)

if(BUILD_CORE_TESTS)
  enable_testing()
  add_executable(mixer_core_tests tests/mixer_core_tests.cpp)
  target_link_libraries(mixer_core_tests PRIVATE desktop_app_mixer_core)
  add_test(NAME mixer_core_tests COMMAND mixer_core_tests)
endif()

if(NOT WIN32)
  message(STATUS "OBS Desktop App Audio Mixer plugin targets Windows 10/11 WASAPI Process Loopback.")
  return()
endif()

add_library(${CMAKE_PROJECT_NAME} MODULE)

find_package(libobs REQUIRED)
target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE OBS::libobs desktop_app_mixer_core)

if(ENABLE_FRONTEND_API)
  find_package(obs-frontend-api REQUIRED)
  target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE OBS::obs-frontend-api)
endif()

if(ENABLE_QT)
  find_package(Qt6 COMPONENTS Widgets Core Gui REQUIRED)
  target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets)
  set_target_properties(
    ${CMAKE_PROJECT_NAME}
    PROPERTIES AUTOMOC ON AUTOUIC ON AUTORCC ON
  )
endif()

target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")

target_compile_definitions(
  ${CMAKE_PROJECT_NAME}
  PRIVATE
    NOMINMAX
    WIN32_LEAN_AND_MEAN
    _WIN32_WINNT=0x0A00
    NTDDI_VERSION=0x0A00000B
)

target_sources(
  ${CMAKE_PROJECT_NAME}
  PRIVATE
    src/plugin-main.cpp
    src/windows/win-utils.hpp
    src/windows/win-utils.cpp
    src/windows/process-capture.hpp
    src/windows/process-capture.cpp
    src/windows/session-watcher.hpp
    src/windows/session-watcher.cpp
    src/obs/plugin-locale.hpp
    src/obs/source-registry.hpp
    src/obs/source-registry.cpp
    src/obs/mixer-source.hpp
    src/obs/mixer-source.cpp
    src/ui/ui-theme.hpp
    src/ui/vu-meter-widget.hpp
    src/ui/vu-meter-widget.cpp
    src/ui/app-channel-widget.hpp
    src/ui/app-channel-widget.cpp
    src/ui/mixer-dock-widget.hpp
    src/ui/mixer-dock-widget.cpp
)

target_link_libraries(
  ${CMAKE_PROJECT_NAME}
  PRIVATE
    mmdevapi
    avrt
    ole32
    uuid
    shell32
    user32
    gdi32
    propsys
)

set_target_properties_plugin(${CMAKE_PROJECT_NAME} PROPERTIES OUTPUT_NAME ${_name})
