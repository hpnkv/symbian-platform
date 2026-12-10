cmake_minimum_required(VERSION 3.28)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  project(symbian_portable_sdl3 LANGUAGES C CXX ASM)
  include(SymbianApp)
endif()
if(NOT TARGET symbian_api_display)
  add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../../api/display"
    "${CMAKE_CURRENT_BINARY_DIR}/sdk_display")
endif()
set(SYMBIAN_SDL3_SOURCE
  "${CMAKE_SOURCE_DIR}/research/upstream/sdl3/SDL3-3.2.22"
  CACHE PATH "Pinned upstream SDL3 3.2.22 source")
if(NOT EXISTS "${SYMBIAN_SDL3_SOURCE}/src/video/SDL_video.c")
  message(FATAL_ERROR "SDL3 source missing at ${SYMBIAN_SDL3_SOURCE}")
endif()
set(sdl_copy "${CMAKE_CURRENT_BINARY_DIR}/upstream")
file(COPY "${SYMBIAN_SDL3_SOURCE}/src" DESTINATION "${sdl_copy}")
file(COPY "${SYMBIAN_SDL3_SOURCE}/include/SDL3" DESTINATION "${sdl_copy}/include")
file(READ "${SYMBIAN_SDL3_SOURCE}/src/video/SDL_video.c" video_source)
set(video_anchor "// Available video drivers\nstatic VideoBootStrap *bootstrap[] = {\n")
string(FIND "${video_source}" "${video_anchor}" anchor_position)
if(anchor_position EQUAL -1)
  message(FATAL_ERROR "SDL3 video bootstrap changed; review pinned source")
endif()
string(REPLACE "${video_anchor}"
  "${video_anchor}#ifdef SDL_VIDEO_DRIVER_SYMBIAN\n    &SYMBIAN_bootstrap,\n#endif\n"
  video_source "${video_source}")
file(WRITE "${sdl_copy}/src/video/SDL_video.c" "${video_source}")
file(READ "${SYMBIAN_SDL3_SOURCE}/src/video/SDL_sysvideo.h" video_header)
string(REPLACE "extern VideoBootStrap N3DS_bootstrap;"
  "extern VideoBootStrap N3DS_bootstrap;\nextern VideoBootStrap SYMBIAN_bootstrap;"
  video_header "${video_header}")
file(WRITE "${sdl_copy}/src/video/SDL_sysvideo.h" "${video_header}")
set(sdl_sources)
foreach(path IN ITEMS
    src src/atomic src/audio src/camera src/core src/cpuinfo src/dialog src/dynapi
    src/events src/filesystem src/gpu src/haptic src/io src/io/generic src/joystick src/libm
    src/locale src/misc src/power src/process src/properties src/render
    src/render/software src/sensor src/stdlib src/thread src/timer src/tray
    src/video src/video/yuv2rgb
    src/audio/dummy src/camera/dummy src/dialog/dummy src/filesystem/dummy
    src/haptic/dummy src/joystick/dummy src/loadso/dummy src/locale/dummy
    src/misc/dummy src/process/dummy src/sensor/dummy src/thread/generic
    src/tray/dummy)
  file(GLOB path_sources "${sdl_copy}/${path}/*.c")
  list(APPEND sdl_sources ${path_sources})
endforeach()
list(APPEND sdl_sources
  "${CMAKE_CURRENT_SOURCE_DIR}/video.cc"
  "${CMAKE_CURRENT_SOURCE_DIR}/clock.cc"
  "${CMAKE_CURRENT_SOURCE_DIR}/signed_float.c")
set_source_files_properties(
  "${sdl_copy}/src/atomic/SDL_atomic.c"
  "${sdl_copy}/src/atomic/SDL_spinlock.c"
  PROPERTIES COMPILE_OPTIONS -marm)
add_library(symbian_portable_sdl3 STATIC ${sdl_sources})
target_include_directories(symbian_portable_sdl3 BEFORE PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${sdl_copy}/include"
  "${sdl_copy}/src"
  "${sdl_copy}/src/video"
  "${sdl_copy}/src/events")
target_include_directories(symbian_portable_sdl3 PUBLIC
  "${CMAKE_CURRENT_SOURCE_DIR}/include"
  "${sdl_copy}/include")
target_compile_options(symbian_portable_sdl3 PRIVATE
  "-include${CMAKE_CURRENT_SOURCE_DIR}/SDL_build_config.h")
target_compile_definitions(symbian_portable_sdl3 PRIVATE
  SDL_STATIC=1 SYMBIAN_CAF_V2 __SOFTFP= __LIBM_ALIASES_H__)
target_link_libraries(symbian_portable_sdl3 PUBLIC symbian_api_display
  "${SYMBIAN_SDK_PREFIX}/proxies/ws32/ws32.dso"
  "${SYMBIAN_SDK_PREFIX}/proxies/gdi/gdi.dso"
  "${SYMBIAN_SDK_PREFIX}/proxies/fbscli/fbscli.dso"
  "${SYMBIAN_SDK_PREFIX}/proxies/hal/hal.dso")

file(GLOB sdl_gpu_sources "${sdl_copy}/src/render/opengles2/*.c")
set_source_files_properties(
  "${sdl_copy}/src/render/opengles2/SDL_render_gles2.c"
  PROPERTIES COMPILE_DEFINITIONS __SDL_NOGETPROCADDR__
  COMPILE_OPTIONS
  "-include${CMAKE_CURRENT_SOURCE_DIR}/../gles2_legacy_compat.h;-Wno-incompatible-function-pointer-types")

# Application variant: GLES video with overlays, Open C threads, DevSound
# audio, real filesystem paths and RDebug logging. Per-app settings come from
# symbian_configure_sdl3_app().
option(SYMBIAN_SDL3_APP "Build the SDL3 application variant" OFF)
if(SYMBIAN_SDL3_APP)
  set(app_sources ${sdl_sources} ${sdl_gpu_sources})
  list(FILTER app_sources EXCLUDE REGEX "/src/thread/generic/SDL_sys(cond|mutex|sem|thread|tls)\\.c$")
  foreach(part IN ITEMS cond mutex sem thread tls)
    list(APPEND app_sources "${sdl_copy}/src/thread/pthread/SDL_sys${part}.c")
  endforeach()
  list(APPEND app_sources "${sdl_copy}/src/filesystem/posix/SDL_sysfsops.c")
  # Open C has no pthread_setname_np or scheduling policy controls.
  set(pthread_source "${sdl_copy}/src/thread/pthread/SDL_systhread.c")
  file(READ "${SYMBIAN_SDL3_SOURCE}/src/thread/pthread/SDL_systhread.c" pthread_code)
  string(REPLACE "#ifdef SDL_PLATFORM_RISCOS"
    "#if defined(SDL_PLATFORM_RISCOS) || defined(SYMBIAN_SDL3_APP)"
    pthread_code "${pthread_code}")
  file(WRITE "${pthread_source}" "${pthread_code}")
  # Send SDL's default log output to RDebug.
  set(log_source "${sdl_copy}/src/SDL_log.c")
  file(READ "${SYMBIAN_SDL3_SOURCE}/src/SDL_log.c" log_code)
  set(log_signature "                                  const char *message)\n{\n")
  set(log_anchor "${log_signature}#if defined(SDL_PLATFORM_WINDOWS)")
  string(FIND "${log_code}" "${log_anchor}" log_position)
  if(log_position EQUAL -1)
    message(FATAL_ERROR "SDL3 log output changed; review pinned source")
  endif()
  string(REPLACE "${log_anchor}"
    "${log_signature}#if defined(SYMBIAN_SDL3_APP)\n    extern void SymbianSdlLogOutput(const char *prefix, const char *message);\n    SymbianSdlLogOutput(GetLogPriorityPrefix(priority), message);\n    return;\n#elif defined(SDL_PLATFORM_WINDOWS)"
    log_code "${log_code}")
  file(WRITE "${log_source}" "${log_code}")
  set(native_sources
    "${CMAKE_CURRENT_SOURCE_DIR}/app_config.cc"
    "${CMAKE_CURRENT_SOURCE_DIR}/audio.cc"
    "${CMAKE_CURRENT_SOURCE_DIR}/filesystem.cc"
    "${CMAKE_CURRENT_SOURCE_DIR}/gl_presenter.cc"
    "${CMAKE_CURRENT_SOURCE_DIR}/log.cc"
    "${CMAKE_CURRENT_SOURCE_DIR}/screen_keyboard.cc"
    "${CMAKE_CURRENT_SOURCE_DIR}/volume.cc")
  add_library(symbian_portable_sdl3_app STATIC ${app_sources} ${native_sources})
  target_include_directories(symbian_portable_sdl3_app BEFORE PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${sdl_copy}/include"
    "${sdl_copy}/src"
    "${sdl_copy}/src/video"
    "${sdl_copy}/src/events"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../api/include")
  target_include_directories(symbian_portable_sdl3_app PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
    "${sdl_copy}/include")
  target_compile_options(symbian_portable_sdl3_app PRIVATE
    "-include${CMAKE_CURRENT_SOURCE_DIR}/SDL_build_config.h")
  file(READ "${sdl_copy}/src/video/SDL_sysvideo.h" app_video_header)
  set(keyboard_state)
  if(app_video_header MATCHES "SDL_SendScreenKeyboardHidden")
    set(keyboard_state SYMBIAN_SDL3_SCREEN_KEYBOARD_STATE=1)
  endif()
  target_compile_definitions(symbian_portable_sdl3_app PRIVATE
    SDL_STATIC=1 SYMBIAN_CAF_V2 __SOFTFP= __LIBM_ALIASES_H__ SYMBIAN_SDL3_APP
    SYMBIAN_SDL_GPU=1 SDL_VIDEO_OPENGL_ES2=1 SDL_VIDEO_RENDER_OGL_ES2=1
    ${keyboard_state})
  target_link_libraries(symbian_portable_sdl3_app PUBLIC
    symbian_api_gles Symbian::GLES2 Symbian::Streams
    "${SYMBIAN_SDK_PREFIX}/proxies/ws32/ws32.dso"
    "${SYMBIAN_SDK_PREFIX}/proxies/gdi/gdi.dso"
    "${SYMBIAN_SDK_PREFIX}/proxies/fbscli/fbscli.dso"
    "${SYMBIAN_SDK_PREFIX}/proxies/hal/hal.dso")
  include(SymbianGuestServices)
  symbian_enable_guest_services(symbian_portable_sdl3_app)
  symbian_enable_pcm16(symbian_portable_sdl3_app)
  symbian_enable_volume_keys(symbian_portable_sdl3_app)
  symbian_enable_native_leaves(symbian_portable_sdl3_app SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/audio.cc")
endif()

# Configure an executable linked with symbian_portable_sdl3_app.
#   RESOURCE_FOLDER  SDL_GetBasePath folder on the executable's drive, such
#                    as /game/. The private folder is used when omitted.
#   LANDSCAPE        Ask for a landscape window. While the phone still shows
#                    a portrait window, GLES frames are rotated into place.
#   SECOND_TOUCH_RIGHT_CLICK  A second finger's tap is a right click.
#   INITIAL_VOLUME   DevSound volume in percent; volume keys step by 10%.
#   AUDIO_RATE       DevSound sample rate in Hz to try first, such as the
#                    rate the app mixes at. SDL's device rate is used when
#                    omitted.
function(symbian_configure_sdl3_app target)
  cmake_parse_arguments(PARSE_ARGV 1 APP "LANDSCAPE;SECOND_TOUCH_RIGHT_CLICK"
    "RESOURCE_FOLDER;INITIAL_VOLUME;AUDIO_RATE" "")
  if(APP_UNPARSED_ARGUMENTS)
    message(FATAL_ERROR "${target}: unknown SDL3 settings: ${APP_UNPARSED_ARGUMENTS}")
  endif()
  if(APP_KEYWORDS_MISSING_VALUES)
    message(FATAL_ERROR "${target}: missing SDL3 values for ${APP_KEYWORDS_MISSING_VALUES}")
  endif()
  set(folder "nullptr")
  if(DEFINED APP_RESOURCE_FOLDER)
    if(NOT APP_RESOURCE_FOLDER MATCHES "^/?[A-Za-z0-9_./-]+/?$")
      message(FATAL_ERROR "${target}: invalid RESOURCE_FOLDER ${APP_RESOURCE_FOLDER}")
    endif()
    set(folder "\"${APP_RESOURCE_FOLDER}\"")
  endif()
  set(volume -1)
  if(DEFINED APP_INITIAL_VOLUME)
    if(NOT APP_INITIAL_VOLUME MATCHES "^[0-9]+$" OR APP_INITIAL_VOLUME GREATER 100)
      message(FATAL_ERROR "${target}: INITIAL_VOLUME must be 0..100")
    endif()
    # A leading zero would make the generated C++ integer literal octal.
    string(REGEX REPLACE "^0+([0-9])" "\\1" volume "${APP_INITIAL_VOLUME}")
  endif()
  set(audio_rate 0)
  if(DEFINED APP_AUDIO_RATE)
    if(NOT APP_AUDIO_RATE MATCHES "^[1-9][0-9]*$" OR APP_AUDIO_RATE LESS 8000 OR
       APP_AUDIO_RATE GREATER 96000)
      message(FATAL_ERROR "${target}: AUDIO_RATE must be 8000..96000")
    endif()
    set(audio_rate ${APP_AUDIO_RATE})
  endif()
  set(landscape 0)
  if(APP_LANDSCAPE)
    set(landscape 1)
  endif()
  set(right_click 0)
  if(APP_SECOND_TOUCH_RIGHT_CLICK)
    set(right_click 1)
  endif()
  set(source "${CMAKE_CURRENT_BINARY_DIR}/${target}_sdl3_app_config.cc")
  file(GENERATE OUTPUT "${source}" CONTENT "extern \"C\" {
const char* SymbianSdlResourceFolder() { return ${folder}; }
int SymbianSdlLandscape() { return ${landscape}; }
int SymbianSdlSecondTouchRightClick() { return ${right_click}; }
int SymbianSdlInitialVolumePercent() { return ${volume}; }
int SymbianSdlAudioRate() { return ${audio_rate}; }
}
")
  target_sources(${target} PRIVATE "${source}")
endfunction()

add_library(symbian_portable_sdl3_gpu STATIC ${sdl_sources} ${sdl_gpu_sources})
target_include_directories(symbian_portable_sdl3_gpu BEFORE PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${sdl_copy}/include"
  "${sdl_copy}/src"
  "${sdl_copy}/src/video"
  "${sdl_copy}/src/events")
target_include_directories(symbian_portable_sdl3_gpu PUBLIC
  "${CMAKE_CURRENT_SOURCE_DIR}/include"
  "${sdl_copy}/include")
target_compile_options(symbian_portable_sdl3_gpu PRIVATE
  "-include${CMAKE_CURRENT_SOURCE_DIR}/SDL_build_config.h")
target_compile_definitions(symbian_portable_sdl3_gpu PRIVATE
  SDL_STATIC=1 SYMBIAN_CAF_V2 __SOFTFP= __LIBM_ALIASES_H__
  SYMBIAN_SDL_GPU=1 SDL_VIDEO_OPENGL_ES2=1 SDL_VIDEO_RENDER_OGL_ES2=1)
target_link_libraries(symbian_portable_sdl3_gpu PUBLIC
  symbian_api_gles Symbian::GLES2
  "${SYMBIAN_SDK_PREFIX}/proxies/ws32/ws32.dso"
  "${SYMBIAN_SDK_PREFIX}/proxies/gdi/gdi.dso"
  "${SYMBIAN_SDK_PREFIX}/proxies/fbscli/fbscli.dso"
  "${SYMBIAN_SDK_PREFIX}/proxies/hal/hal.dso")
