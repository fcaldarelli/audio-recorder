cmake_minimum_required(VERSION 3.21)

# Versione dell'applicazione: la CI la passa dal tag (v1.1.0 -> -DAPP_VERSION_STRING=1.1.0).
# Può contenere un suffisso (es. 1.2.0-beta1); per i metadati numerici si usa la parte iniziale.
set(APP_VERSION_STRING "1.0.0" CACHE STRING "Versione dell'applicazione (es. 1.1.0)")
string(REGEX MATCH "^[0-9]+(\\.[0-9]+)?(\\.[0-9]+)?(\\.[0-9]+)?" _app_version_num "${APP_VERSION_STRING}")
if(NOT _app_version_num)
  message(FATAL_ERROR "APP_VERSION_STRING non valida: '${APP_VERSION_STRING}' (atteso es. 1.1.0)")
endif()

project(AudioRecorder VERSION ${_app_version_num} LANGUAGES C CXX)
if(APPLE)
  enable_language(OBJCXX)  # icona nella barra dei menu (Cocoa)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# Runtime MSVC statico: l'eseguibile Windows non richiede i redistributable.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(Dependencies)

set(APP_SOURCES
  src/main.cpp
  src/app_config.cpp
  src/paths.cpp
  src/autostart.cpp
  src/mp3_writer.cpp
  src/audio_engine.cpp
  src/vu_meter.cpp
  src/main_window.cpp
  src/settings_dialog.cpp
  src/folder_picker.cpp
  src/single_instance.cpp
  src/tray_icon_image.cpp
)

# Icona nella barra di sistema: implementazione nativa per ciascuna piattaforma.
if(WIN32)
  list(APPEND APP_SOURCES src/tray_win.cpp src/boot_task_win.cpp)
elseif(APPLE)
  list(APPEND APP_SOURCES src/tray_mac.mm)
else()
  list(APPEND APP_SOURCES src/tray_x11.cpp)
endif()

if(WIN32)
  # Risorse di versione dell'exe, generate dalla versione del progetto.
  foreach(_part MAJOR MINOR PATCH TWEAK)
    if("${PROJECT_VERSION_${_part}}" STREQUAL "")
      set(APP_VERSION_${_part} 0)
    else()
      set(APP_VERSION_${_part} ${PROJECT_VERSION_${_part}})
    endif()
  endforeach()
  configure_file(windows/app.rc.in "${CMAKE_CURRENT_BINARY_DIR}/app.rc" @ONLY)
  add_executable(AudioRecorder WIN32 ${APP_SOURCES} "${CMAKE_CURRENT_BINARY_DIR}/app.rc")
elseif(APPLE)
  add_executable(AudioRecorder MACOSX_BUNDLE ${APP_SOURCES})
  set_target_properties(AudioRecorder PROPERTIES
    MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/macos/Info.plist.in"
    MACOSX_BUNDLE_GUI_IDENTIFIER "com.github.audiorecorder"
    MACOSX_BUNDLE_BUNDLE_NAME "AudioRecorder"
    MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
    MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}")

  # Firma dell'intero bundle: senza, macOS non associa il permesso del microfono
  # all'app e lo richiede a ogni avvio. Con "-" (ad-hoc) il permesso resta valido
  # finché non si ricompila; con un certificato (es. "Apple Development: ...")
  # resta valido anche dopo le ricompilazioni.
  set(MACOS_CODESIGN_IDENTITY "-" CACHE STRING "Identità codesign per il bundle macOS (\"-\" = ad-hoc)")
  set(_codesign_args --force --sign "${MACOS_CODESIGN_IDENTITY}"
      --identifier com.github.audiorecorder
      --entitlements "${CMAKE_CURRENT_SOURCE_DIR}/macos/AudioRecorder.entitlements")
  if(NOT MACOS_CODESIGN_IDENTITY STREQUAL "-")
    list(APPEND _codesign_args --options runtime --timestamp=none)
  endif()
  add_custom_command(TARGET AudioRecorder POST_BUILD
    COMMAND codesign ${_codesign_args} "$<TARGET_BUNDLE_DIR:AudioRecorder>"
    COMMENT "Firma del bundle AudioRecorder.app (${MACOS_CODESIGN_IDENTITY})"
    VERBATIM)
else()
  add_executable(AudioRecorder ${APP_SOURCES})
endif()

target_compile_definitions(AudioRecorder PRIVATE
  APP_VERSION="${APP_VERSION_STRING}"
  $<$<BOOL:${WIN32}>:_CRT_SECURE_NO_WARNINGS NOMINMAX WIN32_LEAN_AND_MEAN>)

target_link_libraries(AudioRecorder PRIVATE fltk::fltk miniaudio mp3lame)
if(WIN32)
  target_link_libraries(AudioRecorder PRIVATE shell32 ole32 advapi32)
elseif(APPLE)
  target_link_libraries(AudioRecorder PRIVATE "-framework Cocoa")
else()
  find_package(X11 REQUIRED)
  target_link_libraries(AudioRecorder PRIVATE X11::X11)
endif()

if(MSVC)
  target_compile_options(AudioRecorder PRIVATE /W3 /utf-8)
else()
  target_compile_options(AudioRecorder PRIVATE -Wall -Wextra)
endif()

if(UNIX AND NOT APPLE)
  # Binario più portabile tra distribuzioni.
  target_link_options(AudioRecorder PRIVATE -static-libstdc++ -static-libgcc)
endif()

install(TARGETS AudioRecorder
  BUNDLE DESTINATION .
  RUNTIME DESTINATION .)
