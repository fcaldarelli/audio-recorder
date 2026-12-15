# Dipendenze esterne, scaricate e compilate staticamente insieme al programma:
#  - FLTK 1.4      : GUI leggera multipiattaforma (Win32 / Cocoa / X11)
#  - miniaudio     : cattura audio (WASAPI / CoreAudio / PulseAudio / ALSA), header singolo
#  - LAME 3.100    : codifica MP3
include(FetchContent)

# --------------------------------------------------------------------------
# FLTK
# --------------------------------------------------------------------------
set(FLTK_BUILD_TEST          OFF CACHE BOOL "" FORCE)
set(FLTK_BUILD_EXAMPLES      OFF CACHE BOOL "" FORCE)
set(FLTK_BUILD_FLUID         OFF CACHE BOOL "" FORCE)
set(FLTK_BUILD_FLTK_OPTIONS  OFF CACHE BOOL "" FORCE)
set(FLTK_BUILD_GL            OFF CACHE BOOL "" FORCE)
set(FLTK_BUILD_FORMS         OFF CACHE BOOL "" FORCE)
set(FLTK_BUILD_SHARED_LIBS   OFF CACHE BOOL "" FORCE)
set(FLTK_BUILD_HTML_DOCS     OFF CACHE BOOL "" FORCE)
set(FLTK_BUILD_PDF_DOCS      OFF CACHE BOOL "" FORCE)
set(FLTK_BUILD_FLUID_DOCS    OFF CACHE BOOL "" FORCE)
set(FLTK_OPTION_SVG          OFF CACHE BOOL "" FORCE)
set(FLTK_MSVC_RUNTIME_DLL    OFF CACHE BOOL "" FORCE)
set(FLTK_USE_SYSTEM_LIBJPEG  OFF CACHE BOOL "" FORCE)
set(FLTK_USE_SYSTEM_LIBPNG   OFF CACHE BOOL "" FORCE)
set(FLTK_USE_SYSTEM_ZLIB     OFF CACHE BOOL "" FORCE)
if(UNIX AND NOT APPLE)
  # Solo X11: meno dipendenze di sistema (funziona anche sotto Wayland via XWayland).
  set(FLTK_BACKEND_WAYLAND OFF CACHE BOOL "" FORCE)
  set(FLTK_USE_PANGO       OFF CACHE BOOL "" FORCE)
endif()

FetchContent_Declare(fltk
  URL https://github.com/fltk/fltk/archive/refs/tags/release-1.4.5.tar.gz
  URL_HASH SHA256=7715e69ce081fa9ce6da48bb0dd3b07a4cf2cf937813814c04272f36fff593ea
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE
  # Corregge FL/math.h per MSVC recenti (Visual Studio 2026): vedi patch_fltk.cmake.
  PATCH_COMMAND ${CMAKE_COMMAND} -P "${CMAKE_CURRENT_LIST_DIR}/patch_fltk.cmake"
  EXCLUDE_FROM_ALL)
FetchContent_MakeAvailable(fltk)

# --------------------------------------------------------------------------
# miniaudio
# --------------------------------------------------------------------------
FetchContent_Declare(miniaudio_src
  URL https://github.com/mackron/miniaudio/archive/refs/tags/0.11.26.tar.gz
  URL_HASH SHA256=838ba55a21c9142adf7b76bdc4351e5cd8b7ae128f46b25ec25f94ae9969c600
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE
  # Cartella inesistente: scarica solo i sorgenti senza usare il loro CMakeLists.
  SOURCE_SUBDIR _sources_only)
FetchContent_MakeAvailable(miniaudio_src)

add_library(miniaudio STATIC "${miniaudio_src_SOURCE_DIR}/miniaudio.c")
target_include_directories(miniaudio SYSTEM PUBLIC "${miniaudio_src_SOURCE_DIR}")
# Serve solo la parte di I/O dei dispositivi: escludiamo il resto per ridurre il binario.
target_compile_definitions(miniaudio PUBLIC
  MA_NO_ENCODING MA_NO_DECODING MA_NO_GENERATION
  MA_NO_RESOURCE_MANAGER MA_NO_NODE_GRAPH MA_NO_ENGINE)
if(APPLE)
  target_link_libraries(miniaudio PUBLIC
    "-framework CoreFoundation" "-framework CoreAudio" "-framework AudioToolbox")
elseif(UNIX)
  find_package(Threads REQUIRED)
  target_link_libraries(miniaudio PUBLIC Threads::Threads ${CMAKE_DL_LIBS} m)
endif()

# --------------------------------------------------------------------------
# LAME (libmp3lame), compilato dai sorgenti ufficiali senza autotools
# --------------------------------------------------------------------------
FetchContent_Declare(lame_src
  URL https://downloads.sourceforge.net/project/lame/lame/3.100/lame-3.100.tar.gz
      https://deb.debian.org/debian/pool/main/l/lame/lame_3.100.orig.tar.gz
  URL_HASH SHA256=ddfe36cab873794038ae2c1210557ad34857a4b6bdc515785d1da9e175b1da1e
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE
  SOURCE_SUBDIR _sources_only)
FetchContent_MakeAvailable(lame_src)

set(LAME_DIR "${lame_src_SOURCE_DIR}/libmp3lame")
add_library(mp3lame STATIC
  ${LAME_DIR}/VbrTag.c
  ${LAME_DIR}/bitstream.c
  ${LAME_DIR}/encoder.c
  ${LAME_DIR}/fft.c
  ${LAME_DIR}/gain_analysis.c
  ${LAME_DIR}/id3tag.c
  ${LAME_DIR}/lame.c
  ${LAME_DIR}/mpglib_interface.c
  ${LAME_DIR}/newmdct.c
  ${LAME_DIR}/presets.c
  ${LAME_DIR}/psymodel.c
  ${LAME_DIR}/quantize.c
  ${LAME_DIR}/quantize_pvt.c
  ${LAME_DIR}/reservoir.c
  ${LAME_DIR}/set_get.c
  ${LAME_DIR}/tables.c
  ${LAME_DIR}/takehiro.c
  ${LAME_DIR}/util.c
  ${LAME_DIR}/vbrquantize.c
  ${LAME_DIR}/version.c)
# config.h portabile (nessuna ottimizzazione SIMD specifica: permette build universal su macOS).
target_include_directories(mp3lame
  PRIVATE "${CMAKE_CURRENT_LIST_DIR}/lame" "${LAME_DIR}"
  PUBLIC  "${lame_src_SOURCE_DIR}/include")
target_compile_definitions(mp3lame PRIVATE HAVE_CONFIG_H $<$<BOOL:${MSVC}>:_CRT_SECURE_NO_WARNINGS>)
if(MSVC)
  target_compile_options(mp3lame PRIVATE /W0)
else()
  target_compile_options(mp3lame PRIVATE -w)
endif()
if(UNIX)
  target_link_libraries(mp3lame PUBLIC m)
endif()
