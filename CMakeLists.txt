cmake_minimum_required(VERSION 3.16)
project(Quansh VERSION 2.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

# ---------------------------------------------------------------------------
# SDL3 + Satelliten werden statisch aus third_party/ gebaut. Dadurch entsteht
# pro Plattform genau EINE ausfuehrbare Datei ohne DLL-/.so-Abhaengigkeiten.
# ---------------------------------------------------------------------------
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_TESTS OFF CACHE BOOL "" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SDL_INSTALL OFF CACHE BOOL "" FORCE)
# nicht benoetigte Subsysteme weglassen (kleiner, schnellerer Start)
foreach(sub CAMERA HAPTIC SENSOR JOYSTICK HIDAPI GPU POWER)
  set(SDL_${sub} OFF CACHE BOOL "" FORCE)
endforeach()
add_subdirectory(third_party/SDL3 EXCLUDE_FROM_ALL)

# SDL3_image: nur PNG ueber das eingebaute stb_image
set(SDLIMAGE_VENDORED OFF CACHE BOOL "" FORCE)
set(SDLIMAGE_DEPS_SHARED OFF CACHE BOOL "" FORCE)
set(SDLIMAGE_BACKEND_STB ON CACHE BOOL "" FORCE)
set(SDLIMAGE_PNG ON CACHE BOOL "" FORCE)
set(SDLIMAGE_BMP ON CACHE BOOL "" FORCE)
foreach(fmt ANI AVIF GIF JPG JXL LBM PCX PNM QOI SVG TGA TIF WEBP XCF XPM XV PNG_LIBPNG
            ANI_SAVE AVIF_SAVE BMP_SAVE GIF_SAVE JPG_SAVE PNG_SAVE TGA_SAVE WEBP_SAVE)
  set(SDLIMAGE_${fmt} OFF CACHE BOOL "" FORCE)
endforeach()
set(SDLIMAGE_SAMPLES OFF CACHE BOOL "" FORCE)
set(SDLIMAGE_TESTS OFF CACHE BOOL "" FORCE)
set(SDLIMAGE_INSTALL OFF CACHE BOOL "" FORCE)
add_subdirectory(third_party/SDL3_image EXCLUDE_FROM_ALL)

# SDL3_ttf: FreeType + HarfBuzz aus external/ (HarfBuzz fuer korrektes Kerning der Schriften), kein SVG
set(SDLTTF_VENDORED ON CACHE BOOL "" FORCE)
set(SDLTTF_HARFBUZZ ON CACHE BOOL "" FORCE)
set(SDLTTF_PLUTOSVG OFF CACHE BOOL "" FORCE)
set(SDLTTF_SAMPLES OFF CACHE BOOL "" FORCE)
set(SDLTTF_INSTALL OFF CACHE BOOL "" FORCE)
add_subdirectory(third_party/SDL3_ttf EXCLUDE_FROM_ALL)

# SDL3_mixer: nur WAV + MP3 (dr_mp3, eingebaut)
set(SDLMIXER_VENDORED OFF CACHE BOOL "" FORCE)
set(SDLMIXER_DEPS_SHARED OFF CACHE BOOL "" FORCE)
set(SDLMIXER_WAVE ON CACHE BOOL "" FORCE)
set(SDLMIXER_MP3 ON CACHE BOOL "" FORCE)
set(SDLMIXER_MP3_DRMP3 ON CACHE BOOL "" FORCE)
foreach(codec AIFF VOC AU FLAC FLAC_LIBFLAC FLAC_DRFLAC GME MOD MOD_XMP MP3_MPG123 MIDI
              MIDI_FLUIDSYNTH MIDI_TIMIDITY OPUS VORBIS_STB VORBIS_VORBISFILE VORBIS_TREMOR WAVPACK)
  set(SDLMIXER_${codec} OFF CACHE BOOL "" FORCE)
endforeach()
set(SDLMIXER_TESTS OFF CACHE BOOL "" FORCE)
set(SDLMIXER_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SDLMIXER_INSTALL OFF CACHE BOOL "" FORCE)
add_subdirectory(third_party/SDL3_mixer EXCLUDE_FROM_ALL)

# ---------------------------------------------------------------------------
# Spiel
# ---------------------------------------------------------------------------
set(Q_SOURCES src/main.cpp src/game.cpp src/draw.cpp src/tutorial.cpp src/core.cpp src/gfx.cpp src/audio.cpp)
if(WIN32)
  enable_language(RC)
  list(APPEND Q_SOURCES packaging/windows/quansh.rc)
  set_source_files_properties(packaging/windows/quansh.rc PROPERTIES
    COMPILE_FLAGS "-I${CMAKE_SOURCE_DIR}/packaging/windows")
endif()

add_executable(Quansh WIN32 ${Q_SOURCES})
target_link_libraries(Quansh PRIVATE
  SDL3_mixer::SDL3_mixer SDL3_image::SDL3_image SDL3_ttf::SDL3_ttf SDL3::SDL3)
find_package(Threads REQUIRED)
target_link_libraries(Quansh PRIVATE Threads::Threads)

# Vergleichstest der KI gegen das Python-Original (siehe tests/ai_diff.py) - nur Spielkern, kein SDL
add_executable(aitest EXCLUDE_FROM_ALL tests/aitest.cpp src/core.cpp)

if(MSVC)
  target_compile_options(Quansh PRIVATE /W3 /utf-8)
else()
  target_compile_options(Quansh PRIVATE -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers)
endif()

option(Q_SANITIZE "Spielcode mit ASan/UBSan bauen (nur Entwicklung)" OFF)
if(Q_SANITIZE)
  target_compile_options(Quansh PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer -g -O1)
  target_link_options(Quansh PRIVATE -fsanitize=address,undefined)
endif()

option(Q_TSAN "Spielcode mit ThreadSanitizer bauen (nur Entwicklung)" OFF)
if(Q_TSAN)
  target_compile_options(Quansh PRIVATE -fsanitize=thread -fno-omit-frame-pointer -g -O1)
  target_link_options(Quansh PRIVATE -fsanitize=thread)
endif()

if(WIN32 AND NOT MSVC)
  # Vollstaendig statisch: keine libc++/libunwind/winpthread-DLLs noetig
  target_link_options(Quansh PRIVATE -static)
endif()
if(UNIX AND NOT APPLE AND NOT Q_SANITIZE AND NOT Q_TSAN)
  target_link_options(Quansh PRIVATE -static-libstdc++ -static-libgcc)
endif()

# Fertiges Paket: build/<...>/dist/{Quansh[.exe], assets/}
set(Q_DIST "${CMAKE_BINARY_DIR}/dist")
set_target_properties(Quansh PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${Q_DIST}")
add_custom_target(q_assets ALL
  COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/assets" "${Q_DIST}/assets"
  COMMENT "Assets nach dist/ kopieren")
