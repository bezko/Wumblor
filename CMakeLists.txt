cmake_minimum_required(VERSION 3.16)
project(mircast-avatar VERSION 0.1.0 LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

# Dependencies
find_package(PkgConfig REQUIRED)
pkg_check_modules(GLIB REQUIRED glib-2.0 gio-2.0 gobject-2.0)
pkg_check_modules(GST REQUIRED gstreamer-1.0 gstreamer-app-1.0)
pkg_check_modules(ALSA REQUIRED alsa)
pkg_check_modules(DRM REQUIRED libdrm)
pkg_check_modules(DBUS REQUIRED dbus-1)

# Raylib (expects raylib installed or as submodule)
find_package(raylib QUIET)
if (NOT raylib_FOUND)
  message(STATUS "Raylib not found via find_package, using pkg-config")
  pkg_check_modules(RAYLIB REQUIRED raylib)
endif()

# Sources
set(SOURCES
  src/main.c
  src/renderer/renderer.c
  src/renderer/avatar.c
  src/renderer/ps1_fx.c
  src/ai/llm.c
  src/ai/tts.c
  src/audio/alsa_out.c
  src/audio/lipsync.c
  src/stream/gst_pipeline.c
  src/stream/miracast.c
  src/utils/config.c
  src/utils/log.c
)

add_executable(mircast-avatar ${SOURCES})

target_include_directories(mircast-avatar PRIVATE
  ${CMAKE_SOURCE_DIR}/src
  ${GLIB_INCLUDE_DIRS}
  ${GST_INCLUDE_DIRS}
  ${ALSA_INCLUDE_DIRS}
  ${DRM_INCLUDE_DIRS}
  ${DBUS_INCLUDE_DIRS}
)

target_link_libraries(mircast-avatar PRIVATE
  ${GLIB_LIBRARIES}
  ${GST_LIBRARIES}
  ${ALSA_LIBRARIES}
  ${DRM_LIBRARIES}
  ${DBUS_LIBRARIES}
  raylib
  m
  pthread
  dl
  # llama.cpp — add path after cloning
  # ${CMAKE_SOURCE_DIR}/vendor/llama.cpp/libllama.a
)

target_compile_options(mircast-avatar PRIVATE
  -Wall -Wextra
  ${GLIB_CFLAGS_OTHER}
  ${GST_CFLAGS_OTHER}
)

install(TARGETS mircast-avatar DESTINATION bin)
install(DIRECTORY assets/ DESTINATION share/mircast-avatar)
install(FILES config/avatar.conf DESTINATION etc/mircast-avatar)
