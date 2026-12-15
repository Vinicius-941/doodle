cmake_minimum_required(VERSION 3.20)
project(Doodle CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(MSVC)
  add_compile_options(/utf-8 /W3)
  # runtime do Visual C++ dentro do .exe: o console roda em maquina sem nada instalado
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

# Doo language: compiler + VM (no platform code; this is what gets ported in Phase 3)
add_library(doo STATIC doo-compiler/compiler.cpp vm-runtime/vm.cpp vm-runtime/stdlib.cpp vm-runtime/bytecode.cpp)
target_include_directories(doo PUBLIC doo-compiler vm-runtime)

# SDK logic shared by the simulator and the tests (physics, .obj models, .wav sounds, saves); also platform-free
add_library(sdk STATIC sdk/physics.cpp sdk/obj.cpp sdk/wav.cpp sdk/save.cpp sdk/texto.cpp)
target_include_directories(sdk PUBLIC sdk)
target_link_libraries(sdk PUBLIC doo)

# Cross-platform offline compiler/check tool; no simulator or network dependencies.
add_executable(doo-tool tools/doo_tool.cpp)
target_link_libraries(doo-tool PRIVATE sdk)
target_compile_definitions(doo-tool PRIVATE DOODLE_ROOT="${CMAKE_SOURCE_DIR}")
if(MINGW)
  # The offline SDK compiler is a single-file utility and must start outside MSYS2.
  target_link_options(doo-tool PRIVATE -municode -static -static-libgcc -static-libstdc++)
endif()

option(DOODLE_BUILD_SDL_HOST "Build the SDL2/OpenGL production console host" ON)
option(DOODLE_BUILD_LEGACY_WINDOWS_HOST "Build the legacy Win32 simulator adapter" OFF)
add_library(doodle_catalog STATIC engine/local_catalog.cpp)
target_include_directories(doodle_catalog PUBLIC engine)

if(DOODLE_BUILD_SDL_HOST)
  find_package(SDL2 CONFIG REQUIRED)
  find_package(SDL2_image CONFIG REQUIRED)
  find_package(SDL2_ttf CONFIG REQUIRED)
  find_package(CURL REQUIRED)
  find_package(OpenSSL REQUIRED)
  find_package(OpenGL REQUIRED)
  add_executable(doodle simulator/linux_main.cpp simulator/linux_render3d.cpp simulator/linux_audio.cpp simulator/linux_time.cpp
                        simulator/curl_network.cpp simulator/openssl_signatures.cpp simulator/sdl_store.cpp)
  target_link_libraries(doodle PRIVATE sdk doodle_catalog SDL2::SDL2 SDL2_image::SDL2_image SDL2_ttf::SDL2_ttf CURL::libcurl OpenSSL::Crypto OpenGL::GL)
  target_include_directories(doodle PRIVATE engine simulator)
  target_compile_definitions(doodle PRIVATE DOODLE_ROOT="${CMAKE_SOURCE_DIR}" SDL_MAIN_HANDLED)
  if(MINGW)
    target_link_options(doodle PRIVATE -municode -static-libgcc -static-libstdc++)
  endif()
  if(WIN32)
    enable_language(RC)
    target_sources(doodle PRIVATE simulator/doodle.rc)
    target_compile_definitions(doodle PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    target_link_libraries(doodle PRIVATE opengl32)
    add_custom_command(TARGET doodle POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy $<TARGET_RUNTIME_DLLS:doodle> $<TARGET_FILE_DIR:doodle>
      COMMAND_EXPAND_LISTS
      COMMENT "Copying SDL, cURL and OpenSSL runtime DLLs beside doodle.exe")
  endif()
  if(UNIX AND NOT APPLE)
    add_custom_target(doodle-linux DEPENDS doodle)
  endif()
endif()

if(WIN32 AND DOODLE_BUILD_LEGACY_WINDOWS_HOST)
  add_executable(doodle-win32-legacy simulator/main.cpp simulator/net.cpp simulator/assinatura.cpp)
  target_link_libraries(doodle-win32-legacy PRIVATE sdk doodle_catalog opengl32 glu32 xaudio2 xinput windowscodecs ole32 winhttp mfplat mfreadwrite mfuuid bcrypt)
  target_include_directories(doodle-win32-legacy PRIVATE engine)
  target_compile_definitions(doodle-win32-legacy PRIVATE DOODLE_ROOT="${CMAKE_SOURCE_DIR}" UNICODE _UNICODE NOMINMAX)
endif()

enable_testing()
add_test(NAME doo_tool_check COMMAND doo-tool --check "${CMAKE_SOURCE_DIR}")
add_test(NAME doo_tool_build COMMAND doo-tool --build "${CMAKE_SOURCE_DIR}/games/quadrado" "${CMAKE_BINARY_DIR}/cli-test/quadrado.doobc" "${CMAKE_SOURCE_DIR}")
add_test(NAME doo_tool_reject_unknown COMMAND doo-tool --build "${CMAKE_SOURCE_DIR}/tests/fixtures/unknown-native" "${CMAKE_BINARY_DIR}/cli-test/invalid.doobc" "${CMAKE_SOURCE_DIR}")
set_tests_properties(doo_tool_reject_unknown PROPERTIES WILL_FAIL TRUE)
add_test(NAME doo_tool_reject_privileged COMMAND doo-tool --build "${CMAKE_SOURCE_DIR}/tests/fixtures/forbidden-system" "${CMAKE_BINARY_DIR}/cli-test/forbidden.doobc" "${CMAKE_SOURCE_DIR}")
set_tests_properties(doo_tool_reject_privileged PROPERTIES WILL_FAIL TRUE)
add_executable(doo_test tests/doo_test.cpp)
target_link_libraries(doo_test PRIVATE sdk)
target_compile_definitions(doo_test PRIVATE DOODLE_ROOT="${CMAKE_SOURCE_DIR}")  # tests the SDK prefabs too
add_test(NAME doo_test COMMAND doo_test)
if(WIN32 AND DOODLE_BUILD_LEGACY_WINDOWS_HOST)
  add_test(NAME doo_check COMMAND doodle-win32-legacy --check)
endif()

# Portable host/session contract checks; this target has no Windows or graphics/audio dependencies.
add_executable(program_session_test tests/program_session_test.cpp)
target_link_libraries(program_session_test PRIVATE sdk)
target_include_directories(program_session_test PRIVATE engine)
add_test(NAME program_session_test COMMAND program_session_test)

add_executable(runtime_lifecycle_test tests/runtime_lifecycle_test.cpp)
target_link_libraries(runtime_lifecycle_test PRIVATE sdk)
target_include_directories(runtime_lifecycle_test PRIVATE engine)
add_test(NAME runtime_lifecycle_test COMMAND runtime_lifecycle_test)

add_executable(installed_games_test tests/installed_games_test.cpp)
target_link_libraries(installed_games_test PRIVATE doo)
target_include_directories(installed_games_test PRIVATE engine)
add_test(NAME installed_games_test COMMAND installed_games_test)

# Offline file:// reader used by the Windows store adapter; this test has no network dependency.
add_executable(local_file_test tests/local_file_test.cpp)
target_include_directories(local_file_test PRIVATE simulator)
add_test(NAME local_file_test COMMAND local_file_test)
add_executable(file_saves_test tests/file_saves_test.cpp)
target_include_directories(file_saves_test PRIVATE engine sdk)
add_test(NAME file_saves_test COMMAND file_saves_test)

add_executable(frame_pacing_test tests/frame_pacing_test.cpp)
target_include_directories(frame_pacing_test PRIVATE sdk)
add_test(NAME frame_pacing_test COMMAND frame_pacing_test)
add_executable(wall_clock_test tests/wall_clock_test.cpp)
target_include_directories(wall_clock_test PRIVATE sdk)
add_test(NAME wall_clock_test COMMAND wall_clock_test)
add_executable(memory_ledger_test tests/memory_ledger_test.cpp)
target_include_directories(memory_ledger_test PRIVATE sdk)
add_test(NAME memory_ledger_test COMMAND memory_ledger_test)
add_executable(debugger_test tests/debugger_test.cpp)
target_link_libraries(debugger_test PRIVATE doo)
add_test(NAME debugger_test COMMAND debugger_test)

# End-to-end portable host exercise: real Doo VM, firmware/game policy, and scoped saves.
add_executable(headless_host_test tests/headless_host_test.cpp)
target_link_libraries(headless_host_test PRIVATE sdk)
target_include_directories(headless_host_test PRIVATE engine)
add_test(NAME headless_host_test COMMAND headless_host_test)

add_executable(vm_memory_test tests/vm_memory_test.cpp)
target_link_libraries(vm_memory_test PRIVATE doo)
target_include_directories(vm_memory_test PRIVATE vm-runtime)
add_test(NAME vm_memory_test COMMAND vm_memory_test)

add_executable(spatial_audio_test tests/spatial_audio_test.cpp)
target_include_directories(spatial_audio_test PRIVATE sdk)
add_test(NAME spatial_audio_test COMMAND spatial_audio_test)

# Loads and executes actual repository firmware/game sources with explicit headless services.
add_executable(real_source_host_test tests/real_source_host_test.cpp)
target_link_libraries(real_source_host_test PRIVATE sdk)
target_compile_definitions(real_source_host_test PRIVATE DOODLE_ROOT="${CMAKE_SOURCE_DIR}")
add_test(NAME real_source_host_test COMMAND real_source_host_test)

# User-runnable no-window host for exercising repository firmware and a real game.
add_executable(doodle-headless tests/real_source_host_test.cpp)
target_link_libraries(doodle-headless PRIVATE sdk)
target_compile_definitions(doodle-headless PRIVATE DOODLE_ROOT="${CMAKE_SOURCE_DIR}")

add_executable(text_api_test tests/text_api_test.cpp)
target_link_libraries(text_api_test PRIVATE sdk)
add_test(NAME text_api_test COMMAND text_api_test)

add_executable(platform_services_test tests/platform_services_test.cpp)
target_link_libraries(platform_services_test PRIVATE sdk)
target_include_directories(platform_services_test PRIVATE engine)
add_test(NAME platform_services_test COMMAND platform_services_test)

add_executable(directory_resources_test tests/directory_resources_test.cpp)
target_include_directories(directory_resources_test PRIVATE engine sdk)
add_test(NAME directory_resources_test COMMAND directory_resources_test)

add_executable(system_bindings_test tests/system_bindings_test.cpp)
target_link_libraries(system_bindings_test PRIVATE doo)
target_include_directories(system_bindings_test PRIVATE engine)
add_test(NAME system_bindings_test COMMAND system_bindings_test)

add_executable(render_bindings_test tests/render_bindings_test.cpp)
target_link_libraries(render_bindings_test PRIVATE sdk)
target_include_directories(render_bindings_test PRIVATE engine)
add_test(NAME render_bindings_test COMMAND render_bindings_test)

add_executable(audio_bindings_test tests/audio_bindings_test.cpp)
target_link_libraries(audio_bindings_test PRIVATE sdk)
target_include_directories(audio_bindings_test PRIVATE engine)
add_test(NAME audio_bindings_test COMMAND audio_bindings_test)

add_executable(local_catalog_test tests/local_catalog_test.cpp)
target_link_libraries(local_catalog_test PRIVATE doodle_catalog)
add_test(NAME local_catalog_test COMMAND local_catalog_test)

if(DOODLE_BUILD_SDL_HOST)
  add_executable(sdl_store_test tests/sdl_store_test.cpp simulator/sdl_store.cpp)
  target_link_libraries(sdl_store_test PRIVATE doodle_catalog)
  target_include_directories(sdl_store_test PRIVATE simulator engine sdk vm-runtime)
  add_test(NAME sdl_store_test COMMAND sdl_store_test)

  add_executable(openssl_signatures_test tests/openssl_signatures_test.cpp simulator/openssl_signatures.cpp)
  target_link_libraries(openssl_signatures_test PRIVATE OpenSSL::Crypto)
  target_include_directories(openssl_signatures_test PRIVATE simulator engine sdk)
  add_test(NAME openssl_signatures_test COMMAND openssl_signatures_test)

  add_executable(sdl_surface_pixels_test tests/sdl_surface_pixels_test.cpp)
  target_link_libraries(sdl_surface_pixels_test PRIVATE SDL2::SDL2)
  target_compile_definitions(sdl_surface_pixels_test PRIVATE SDL_MAIN_HANDLED)
  add_test(NAME sdl_surface_pixels_test COMMAND sdl_surface_pixels_test)
endif()
