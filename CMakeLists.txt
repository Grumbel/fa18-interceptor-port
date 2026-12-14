cmake_minimum_required(VERSION 3.16)
project(fa18-interceptor LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

include(GNUInstallDirs)

# GCC 10+ notes ABI changes for trivial std::pair under C++17+ (-Wpsabi).
# Harmless noise on aarch64 (R36S).
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
  add_compile_options(-Wno-psabi)
endif()

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# ── SDL2 ────────────────────────────────────────────────────────────────
if(EMSCRIPTEN)
  # WebAssembly. SDL2 is either a static build under SDL2_ROOT (headers
  # and libSDL2.a, as nix/wasm.nix makes it, offline) or Emscripten's own
  # port, which it downloads on first use.
  if(SDL2_ROOT)
    if(NOT EXISTS "${SDL2_ROOT}/lib/libSDL2.a" OR NOT EXISTS "${SDL2_ROOT}/include/SDL2/SDL.h")
      message(FATAL_ERROR "SDL2_ROOT=${SDL2_ROOT} has no lib/libSDL2.a or include/SDL2/SDL.h")
    endif()
    # Headers are under include/SDL2/; the code uses #include <SDL.h>.
    set(SDL2_INCLUDE_DIRS "${SDL2_ROOT}/include/SDL2")
    set(SDL2_LIBRARIES "${SDL2_ROOT}/lib/libSDL2.a")
  else()
    add_compile_options(-sUSE_SDL=2)
    add_link_options(-sUSE_SDL=2)
    set(SDL2_INCLUDE_DIRS "")
    set(SDL2_LIBRARIES "")
  endif()
  set(BUILD_TESTING OFF CACHE BOOL "No tests in the WebAssembly build" FORCE)
  # The runtime uses C++ exceptions (QuitRequested, hunk parse, filesystem).
  # Without this, any throw becomes an opaque abort() in the browser.
  add_compile_options(-fexceptions)
  add_link_options(-fexceptions -sDISABLE_EXCEPTION_CATCHING=0)
elseif(NOT SDL2_LIBRARIES)
  # (Unless given: a cross build whose SDL2 CMake files name the target's
  # own paths passes SDL2_INCLUDE_DIRS and SDL2_LIBRARIES, see nix/r36s.nix.)
  find_package(SDL2 REQUIRED)
endif()

# OpenGL ES 2.0 present path (Android, Emscripten, R36S / ArkOS Mali).
# Desktop defaults to GL 2.x compatibility via SDL_opengl.h.
option(ENABLE_OPENGLES2 "Use OpenGL ES 2.0 (shaders + ES context profile)" OFF)
if(ENABLE_OPENGLES2)
  message(STATUS "ENABLE_OPENGLES2: GLES2 present path")
endif()

add_library(m68k STATIC
  src/m68k/cpu.cpp
  src/m68k/cpu.hpp
  src/m68k/ops.hpp
)
target_include_directories(m68k PUBLIC src)

add_library(amiga STATIC
  src/amiga/machine.cpp
  src/amiga/machine.hpp
  src/amiga/custom.cpp
  src/amiga/blitter_fill.hpp
  src/amiga/blitter_minterm.hpp
  src/amiga/blitter_write_gate.hpp
  src/amiga/panel_blit_trace.hpp
  src/amiga/savestate.cpp
  src/amiga/ser.hpp
  src/amiga/hle.cpp
  src/amiga/hle.hpp
  src/amiga/hunk.hpp
  src/amiga/adf.hpp
  src/recomp/recomp.hpp
  src/recomp/runtime.hpp
)
target_link_libraries(amiga PUBLIC m68k)

# Static recompilation of the game code (tools/recomp.py) at build time.
# Optional: needs the original executable once, either as FA18_EXE or
# extracted from FA18_ADF.  The ADF is a *runtime* argument to the binary
# and is never required to configure or compile; without the executable
# we fall back to the 68000 interpreter (FA18_RECOMP=OFF).
# Cross / WASM / Android builds default to OFF (no host Python recomp step
# of a 68000 binary on the target toolchain).
if(EMSCRIPTEN OR ANDROID OR CMAKE_CROSSCOMPILING)
  option(FA18_RECOMP "Build with statically recompiled game code" OFF)
else()
  option(FA18_RECOMP "Build with statically recompiled game code" ON)
endif()
set(FA18_EXE "${CMAKE_SOURCE_DIR}/assets/F-18 Interceptor" CACHE FILEPATH
    "Path to the unpacked 'F-18 Interceptor' executable (build-time only)")
set(FA18_ADF "" CACHE FILEPATH
    "Optional ADF used only to extract the executable for recomp at build time")
set(RECOMP_EXE "${FA18_EXE}")
set(RECOMP_EXTRA_DEPS "")
if(FA18_RECOMP AND NOT EXISTS "${RECOMP_EXE}")
  if(NOT FA18_ADF STREQUAL "" AND EXISTS "${FA18_ADF}")
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    set(RECOMP_EXE "${CMAKE_BINARY_DIR}/F-18 Interceptor")
    add_custom_command(
      OUTPUT ${RECOMP_EXE}
      COMMAND Python3::Interpreter ${CMAKE_SOURCE_DIR}/tools/adf.py extract-one
              "${FA18_ADF}" "F-18 Interceptor" ${RECOMP_EXE}
      DEPENDS "${FA18_ADF}" ${CMAKE_SOURCE_DIR}/tools/adf.py
      COMMENT "Extracting F-18 Interceptor from ADF for recomp"
      VERBATIM)
    set(RECOMP_EXTRA_DEPS ${RECOMP_EXE})
  else()
    message(STATUS
      "FA18_RECOMP requested but no executable found (FA18_EXE=${FA18_EXE}). "
      "Building interpreter-only; pass -DFA18_EXE=... or -DFA18_ADF=... to enable recomp.")
    set(FA18_RECOMP OFF)
  endif()
endif()
if(FA18_RECOMP)
  find_package(Python3 REQUIRED COMPONENTS Interpreter)
  set(RECOMP_DIR ${CMAKE_BINARY_DIR}/recomp)
  set(RECOMP_SRCS ${RECOMP_DIR}/entries.cpp)
  foreach(i RANGE 0 15)
    if(i LESS 10)
      list(APPEND RECOMP_SRCS ${RECOMP_DIR}/code_0${i}.cpp)
    else()
      list(APPEND RECOMP_SRCS ${RECOMP_DIR}/code_${i}.cpp)
    endif()
  endforeach()
  add_custom_command(
    OUTPUT ${RECOMP_SRCS}
    COMMAND Python3::Interpreter ${CMAKE_SOURCE_DIR}/tools/recomp.py ${RECOMP_EXE} ${RECOMP_DIR}
            --seeds ${CMAKE_SOURCE_DIR}/tools/recomp_seeds.txt
            --hooks ${CMAKE_SOURCE_DIR}/tools/recomp_hooks.txt
    DEPENDS ${RECOMP_EXE} ${RECOMP_EXTRA_DEPS}
            ${CMAKE_SOURCE_DIR}/tools/recomp.py ${CMAKE_SOURCE_DIR}/tools/loadseg.py
            ${CMAKE_SOURCE_DIR}/tools/hunks.py ${CMAKE_SOURCE_DIR}/tools/recomp_seeds.txt
            ${CMAKE_SOURCE_DIR}/tools/recomp_hooks.txt
    COMMENT "Recompiling 68000 game code to C++"
    VERBATIM)
  add_library(recomp STATIC ${RECOMP_SRCS})
  # The generated functions are huge goto-based state machines; -O1 keeps
  # build times reasonable while still producing fast code.
  target_compile_options(recomp PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-O1 -w>)
else()
  add_library(recomp STATIC src/recomp/stub.cpp)
endif()
target_include_directories(recomp PUBLIC src)
target_link_libraries(recomp PUBLIC m68k)
target_link_libraries(amiga PUBLIC recomp)

# Hand-translated C++ versions of game routines. OBJECT library so the
# static registrations are always linked in.
file(GLOB NATIVE_SRCS CONFIGURE_DEPENDS src/native/*.cpp src/native/*.hpp)
add_library(native OBJECT ${NATIVE_SRCS})
target_include_directories(native PUBLIC src ${SDL2_INCLUDE_DIRS})
target_link_libraries(native PUBLIC amiga)
if(ENABLE_OPENGLES2)
  target_compile_definitions(native PUBLIC FA18_OPENGLES2=1)
  # So main() prefers an ES context when the port was built for GLES.
  add_compile_definitions(FA18_OPENGLES2=1)
endif()

# Line coverage of the native translation (tests/coverage_native.sh):
#   cmake -B build-cov -DFA18_COVERAGE=ON
option(FA18_COVERAGE "Instrument src/native for gcov" OFF)
if(FA18_COVERAGE)
  target_compile_options(native PRIVATE --coverage -O0)
endif()

# The new renderer (--renderer new): shadow machine scene source and the
# OpenGL / GLES 2 scene renderer.  Not part of the translated game code.
file(GLOB RENDER_SRCS CONFIGURE_DEPENDS src/render/*.cpp src/render/*.hpp)
add_library(render OBJECT ${RENDER_SRCS})
target_include_directories(render PUBLIC src ${SDL2_INCLUDE_DIRS})
target_link_libraries(render PUBLIC amiga)

# Head-mounted displays (--vr) through OpenXR, where its loader is installed
# (desktop Linux: GLX or EGL contexts).  Without it --vr only has the
# simulated headset the tests use.
set(FA18_OPENXR_DEFAULT OFF)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT ANDROID AND NOT ENABLE_OPENGLES2)
  find_package(OpenXR CONFIG QUIET)
  if(OpenXR_FOUND)
    set(FA18_OPENXR_DEFAULT ON)
  endif()
endif()
option(FA18_OPENXR "Build --vr with OpenXR" ${FA18_OPENXR_DEFAULT})
if(FA18_OPENXR)
  find_package(OpenXR CONFIG REQUIRED)
  target_compile_definitions(render PRIVATE FA18_OPENXR=1)
  target_link_libraries(render PUBLIC OpenXR::openxr_loader ${CMAKE_DL_LIBS})
endif()
message(STATUS "OpenXR (--vr): ${FA18_OPENXR}")

add_executable(fa18 src/main.cpp src/stats_overlay.cpp $<TARGET_OBJECTS:native> $<TARGET_OBJECTS:render>)
if(FA18_COVERAGE)
  target_link_options(fa18 PRIVATE --coverage)
endif()

if(EMSCRIPTEN)
  target_include_directories(fa18 PRIVATE ${SDL2_INCLUDE_DIRS})
  target_link_libraries(fa18 PRIVATE amiga ${SDL2_LIBRARIES})
elseif(SDL2_LIBRARIES)
  target_include_directories(fa18 PRIVATE ${SDL2_INCLUDE_DIRS})
  target_link_libraries(fa18 PRIVATE amiga ${SDL2_LIBRARIES})
else()
  target_link_libraries(fa18 PRIVATE amiga SDL2::SDL2)
endif()

if(FA18_OPENXR)
  target_link_libraries(fa18 PRIVATE OpenXR::openxr_loader ${CMAKE_DL_LIBS})
endif()

# Desktop GL: link libGL so SDL_GL_GetProcAddress can resolve symbols.
# GLES2 targets (Emscripten, Android, R36S) get entry points from the EGL
# driver via SDL — do not pull desktop OpenGL::GL.
if(NOT EMSCRIPTEN AND NOT ANDROID AND NOT ENABLE_OPENGLES2)
  find_package(OpenGL)
  if(OpenGL_FOUND)
    target_link_libraries(fa18 PRIVATE OpenGL::GL)
  endif()
endif()

target_compile_definitions(fa18 PRIVATE
  FA18_DATADIR="${CMAKE_INSTALL_FULL_DATADIR}/fa18-interceptor")

if(WIN32)
  # Windowed program (no console) on Windows; MinGW runtime linked static.
  target_compile_definitions(fa18 PRIVATE _WIN32_WINNT=0x0601)
  set_target_properties(fa18 PROPERTIES WIN32_EXECUTABLE TRUE)
  if(MINGW)
    target_link_options(fa18 PRIVATE -static-libgcc -static-libstdc++)
  endif()
endif()

if(EMSCRIPTEN)
  # The web page: fa18.html (also as index.html) with its .js and .wasm.
  # ADF is NOT embedded (not redistributable); the shell offers an Upload
  # button that stores the image in IDBFS and boots from there.
  set(FA18_SHELL "${CMAKE_SOURCE_DIR}/mk/wasm/shell.html")
  target_link_options(fa18 PRIVATE
    "SHELL:-sALLOW_MEMORY_GROWTH=1"
    "SHELL:-sMAXIMUM_MEMORY=512MB"
    "SHELL:-sFORCE_FILESYSTEM=1"
    "SHELL:-sEXPORTED_RUNTIME_METHODS=['FS','ccall','cwrap','UTF8ToString']"
    "SHELL:-sEXPORTED_FUNCTIONS=['_main','_malloc','_free','_fa18_request_menu','_fa18_request_mesh_viewer']"
    "SHELL:-sASSERTIONS=1"
    "SHELL:-sNO_EXIT_RUNTIME=1"
    "SHELL:-sEXIT_RUNTIME=0"
    # ASYNCIFY so the blocking Machine::run() / present() path can yield
    # to the browser event loop via emscripten_sleep (see main.cpp).
    "SHELL:-sASYNCIFY=1"
    "SHELL:-sASYNCIFY_STACK_SIZE=1048576"
    "SHELL:--shell-file=${FA18_SHELL}"
    "SHELL:-lidbfs.js"
  )
  set_target_properties(fa18 PROPERTIES OUTPUT_NAME "fa18" SUFFIX ".html")
  # Install the site at the prefix root so `nix run` can serve it.
  install(FILES
    $<TARGET_FILE_DIR:fa18>/fa18.html
    $<TARGET_FILE_DIR:fa18>/fa18.js
    $<TARGET_FILE_DIR:fa18>/fa18.wasm
    DESTINATION .
    OPTIONAL)
  install(FILES $<TARGET_FILE_DIR:fa18>/fa18.html
    DESTINATION . RENAME index.html OPTIONAL)
else()
  # CPU conformance test against the SingleStepTests 68000 suite:
  #   ./build/cpu_sst path/to/m68000/v1/*.json.bin
  if(NOT ANDROID AND NOT CMAKE_CROSSCOMPILING)
    add_executable(cpu_sst tests/cpu_sst.cpp)
    target_link_libraries(cpu_sst PRIVATE m68k)
    # Original F9/F10 throttle keys must survive the host debug shortcuts.
    add_executable(frontend_hotkeys_test tests/frontend_hotkeys.cpp)
    target_include_directories(frontend_hotkeys_test PRIVATE src)
    add_executable(throttle_stick_test tests/throttle_stick.cpp)
    target_include_directories(throttle_stick_test PRIVATE src)
    add_executable(pad_context_test tests/pad_context.cpp)
    target_include_directories(pad_context_test PRIVATE src)
    add_executable(control_help_test tests/control_help.cpp)
    target_include_directories(control_help_test PRIVATE src)
    add_executable(regs_probe_test tests/regs_probe.cpp)
    target_include_directories(regs_probe_test PRIVATE src)
    add_executable(original_menu_font_test tests/original_menu_font.cpp)
    target_include_directories(original_menu_font_test PRIVATE src)
    add_executable(savestate_browser_test tests/savestate_browser.cpp)
    target_include_directories(savestate_browser_test PRIVATE src)
    add_executable(graphics_toggle_test tests/graphics_toggle.cpp)
    target_include_directories(graphics_toggle_test PRIVATE src)
    add_executable(gl_palette_test tests/gl_palette.cpp)
    target_include_directories(gl_palette_test PRIVATE src)
    add_executable(gl_line_quad_test tests/gl_line_quad.cpp)
    target_include_directories(gl_line_quad_test PRIVATE src)
    add_executable(gl_ground_cache_test tests/gl_ground_cache.cpp)
    target_include_directories(gl_ground_cache_test PRIVATE src)
    add_executable(gl_scene_batch_cache_test tests/gl_scene_batch_cache.cpp)
    target_include_directories(gl_scene_batch_cache_test PRIVATE src)
    add_executable(gl_camera_interp_test tests/gl_camera_interp.cpp)
    target_include_directories(gl_camera_interp_test PRIVATE src)
    add_executable(gl_hud_glyph_test tests/gl_hud_glyph.cpp)
    target_include_directories(gl_hud_glyph_test PRIVATE src)
    add_executable(gl_cockpit_rail_test tests/gl_cockpit_rail.cpp)
    target_include_directories(gl_cockpit_rail_test PRIVATE src)
    add_executable(gl_cockpit_front_test tests/gl_cockpit_front.cpp)
    target_include_directories(gl_cockpit_front_test PRIVATE src)
    add_executable(gl_cockpit_panel_test tests/gl_cockpit_panel.cpp)
    target_include_directories(gl_cockpit_panel_test PRIVATE src)
    add_executable(gl_cockpit_dynamic_audit_test tests/gl_cockpit_dynamic_audit.cpp)
    target_include_directories(gl_cockpit_dynamic_audit_test PRIVATE src)
    add_executable(panel_blit_trace_test tests/panel_blit_trace.cpp)
    target_include_directories(panel_blit_trace_test PRIVATE src)
    add_executable(gl_scene_rows_test tests/gl_scene_rows.cpp)
    target_include_directories(gl_scene_rows_test PRIVATE src)
    add_executable(ram_access_observer_test tests/ram_access_observer.cpp)
    target_include_directories(ram_access_observer_test PRIVATE src)
    add_executable(blitter_fill_test tests/blitter_fill.cpp)
    target_include_directories(blitter_fill_test PRIVATE src)
    add_executable(blitter_minterm_test tests/blitter_minterm.cpp)
    target_include_directories(blitter_minterm_test PRIVATE src)
    add_executable(blitter_write_gate_test tests/blitter_write_gate.cpp)
    target_include_directories(blitter_write_gate_test PRIVATE src)
    add_executable(game_state_test tests/game_state.cpp src/native/game_state.cpp)
    target_include_directories(game_state_test PRIVATE src)
    add_executable(globe_model_test tests/globe_model.cpp)
    target_include_directories(globe_model_test PRIVATE src)
    add_executable(vr_view_test tests/vr_view.cpp)
    target_include_directories(vr_view_test PRIVATE src)
    enable_testing()
    add_test(NAME frontend_hotkeys COMMAND frontend_hotkeys_test)
    add_test(NAME throttle_stick COMMAND throttle_stick_test)
    add_test(NAME pad_context COMMAND pad_context_test)
    add_test(NAME control_help COMMAND control_help_test)
    add_test(NAME regs_probe COMMAND regs_probe_test)
    add_test(NAME original_menu_font COMMAND original_menu_font_test)
    add_test(NAME savestate_browser COMMAND savestate_browser_test)
    add_test(NAME graphics_toggle COMMAND graphics_toggle_test)
    add_test(NAME gl_palette COMMAND gl_palette_test)
    add_test(NAME gl_line_quad COMMAND gl_line_quad_test)
    add_test(NAME gl_ground_cache COMMAND gl_ground_cache_test)
    add_test(NAME gl_scene_batch_cache COMMAND gl_scene_batch_cache_test)
    add_test(NAME gl_camera_interp COMMAND gl_camera_interp_test)
    add_test(NAME gl_hud_glyph COMMAND gl_hud_glyph_test)
    add_test(NAME gl_cockpit_rail COMMAND gl_cockpit_rail_test)
    add_test(NAME gl_cockpit_front COMMAND gl_cockpit_front_test)
    add_test(NAME gl_cockpit_panel COMMAND gl_cockpit_panel_test)
    add_test(NAME gl_cockpit_dynamic_audit COMMAND gl_cockpit_dynamic_audit_test)
    add_test(NAME panel_blit_trace COMMAND panel_blit_trace_test)
    add_test(NAME gl_scene_rows COMMAND gl_scene_rows_test)
    add_test(NAME ram_access_observer COMMAND ram_access_observer_test)
    add_test(NAME blitter_fill COMMAND blitter_fill_test)
    add_test(NAME blitter_minterm COMMAND blitter_minterm_test)
    add_test(NAME blitter_write_gate COMMAND blitter_write_gate_test)
    add_test(NAME game_state COMMAND game_state_test)
    add_executable(flight_view_test tests/flight_view.cpp src/render/flight.cpp)
    target_include_directories(flight_view_test PRIVATE src)
    add_test(NAME flight_view COMMAND flight_view_test)
    add_test(NAME globe_model COMMAND globe_model_test)
    add_test(NAME vr_view COMMAND vr_view_test)
  endif()
  # Independent playback. Keep the emulator, shadow and translated model
  # decoder out of this link, even when fa18 has static recompilation.
  if(NOT CMAKE_CROSSCOMPILING AND NOT ENABLE_OPENGLES2)
    add_executable(fa18-view tools/flight_view.cpp src/render/flight.cpp src/render/gl_scene.cpp)
    target_include_directories(fa18-view PRIVATE src ${SDL2_INCLUDE_DIRS})
    if(SDL2_LIBRARIES)
      target_link_libraries(fa18-view PRIVATE ${SDL2_LIBRARIES})
    else()
      target_link_libraries(fa18-view PRIVATE SDL2::SDL2)
    endif()
    if(OpenGL_FOUND)
      target_link_libraries(fa18-view PRIVATE OpenGL::GL)
    endif()
    install(TARGETS fa18-view RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
  endif()
  install(TARGETS fa18 RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
endif()
# Game data (the original ADF) is not redistributable and is not installed.
