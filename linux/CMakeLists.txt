cmake_minimum_required(VERSION 3.22)
project(urbanchaos_native LANGUAGES C CXX)
if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux" OR NOT CMAKE_SYSTEM_PROCESSOR STREQUAL "x86_64")
    message(FATAL_ERROR "The native host requires x86-64 Linux")
endif()
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
get_filename_component(ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)
set(TITLE "${ROOT}/build/xbe-full-integration-20261014" CACHE PATH "Shared Burner Edition translation")
set(DEPS "${CMAKE_BINARY_DIR}/deps" CACHE PATH "Pinned Linux dependency sources")
set(XBE_LINUX "${DEPS}/XboxXBERecomp" CACHE PATH "digitalpigskin/XboxXBERecomp checkout")
set(SDL_SOURCE "${DEPS}/SDL" CACHE PATH "SDL3 checkout")
set(TOML_SOURCE "${DEPS}/tomlplusplus" CACHE PATH "toml++ checkout")
set(SDK "${XBE_LINUX}/runtime")
set(GEN "${TITLE}/generated/game")
file(SHA256 "${TITLE}/assets/Default.xbe" image_hash)
if(NOT image_hash STREQUAL "c6f0c99ad57eafa2fc9caedb5ab2a7b192ff5fdde7e5faddc5e62a1730f044d1")
    message(FATAL_ERROR "Unsupported Xbox executable")
endif()
add_library(uc_config INTERFACE)
target_compile_options(uc_config INTERFACE -fno-strict-aliasing -msse4.1)
target_compile_definitions(uc_config INTERFACE UC_BURNER_RELEASE UC_PRESENT_SURFACE_LAYOUT=2)
target_include_directories(uc_config INTERFACE "${SDK}" "${GEN}" "${TITLE}/src" "${ROOT}" "${TITLE}/src/compat" "${TITLE}/src/common")

# Keep Windows and Linux on the same patched partitions, including co-op and gameplay hooks.
add_library(uc_guest OBJECT "${GEN}/x86_func_mapping.cpp")
foreach(i RANGE 0 127)
    target_sources(uc_guest PRIVATE "${GEN}/x86_recomp.${i}.cpp")
endforeach()
target_link_libraries(uc_guest PRIVATE uc_config)
target_compile_options(uc_guest PRIVATE -O2 -Wno-parentheses-equality -Wno-unused-label -Wno-unused-variable)
find_package(Python3 3.9 REQUIRED COMPONENTS Interpreter)
find_package(OpenSSL REQUIRED COMPONENTS Crypto)
find_package(Vulkan REQUIRED)
find_package(ZLIB REQUIRED)
find_package(Threads REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(CAIRO REQUIRED IMPORTED_TARGET cairo)
set(STAGE "${CMAKE_CURRENT_BINARY_DIR}/platform")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/adapt.py" "${CMAKE_CURRENT_SOURCE_DIR}/input/stage.py"
    "${CMAKE_CURRENT_SOURCE_DIR}/roll_call/stage.py" "${CMAKE_CURRENT_SOURCE_DIR}/roll_call/ui/stage.py"
    "${SDK}/audio/sdl_audio.cpp" "${TITLE}/src/common/xbe_roll_call_audio.h"
    "${TITLE}/src/common/xbe_roll_call_ui.inc" "${TITLE}/src/common/xbe_roll_call_render.h"
    "${SDK}/core/input.cpp" "${SDK}/gpu/backend.h" "${SDK}/gpu/render_thread.cpp"
    "${SDK}/gpu/state.h" "${SDK}/xdk/d3d8.cpp" "${SDK}/app/main_sdl.cpp" "${SDK}/app/game_files.cpp"
    "${SDK}/app/settings.cpp"
    "${TITLE}/src/compat/d3d8.cpp" "${TITLE}/src/compat/render_thread.cpp" "${TITLE}/src/compat/files.cpp"
    "${TITLE}/src/compat/xbe_pc_prompt_art.cpp" "${TITLE}/src/compat/xbe_graphics_settings.cpp"
    "${TITLE}/src/compat/xbe_frontend_fonts.cpp" "${TITLE}/src/compat/xbe_arm_mesh.h")
foreach(name game_info.cpp xbe_trial_graphics_ui.cpp xbe_language.cpp xbe_custom_language.h
        xbe_spanish_ui.h xbe_weapon_wheel_ui.cpp xbe_trial_menu_input.cpp xbe_keyboard_bindings.inc
        xbe_controller_bindings.inc xbe_controls_backend.inc xbe_controls_ui.inc)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${TITLE}/src/common/${name}")
endforeach()
execute_process(COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/adapt.py"
    "${SDK}" "${TITLE}" "${STAGE}" COMMAND_ERROR_IS_FATAL ANY)
set_source_files_properties("${GEN}/x86_recomp.17.cpp" PROPERTIES INCLUDE_DIRECTORIES "${STAGE};${CMAKE_CURRENT_SOURCE_DIR}")

set(SDL_SHARED OFF CACHE BOOL "")
set(SDL_STATIC ON CACHE BOOL "")
set(SDL_TEST_LIBRARY OFF CACHE BOOL "")
set(SDL_TESTS OFF CACHE BOOL "")
set(SDL_EXAMPLES OFF CACHE BOOL "")
add_subdirectory("${SDL_SOURCE}" sdl3 EXCLUDE_FROM_ALL)
set(ENABLE_OPT OFF CACHE BOOL "")
set(ENABLE_HLSL ON CACHE BOOL "")
set(ENABLE_GLSLANG_BINARIES OFF CACHE BOOL "")
set(GLSLANG_TESTS OFF CACHE BOOL "")
set(GLSLANG_ENABLE_INSTALL OFF CACHE BOOL "")
add_subdirectory("${DEPS}/glslang" glslang EXCLUDE_FROM_ALL)
set(IMGUI "${DEPS}/imgui")
add_library(uc_ui STATIC
    "${IMGUI}/imgui.cpp" "${IMGUI}/imgui_draw.cpp" "${IMGUI}/imgui_tables.cpp"
    "${IMGUI}/imgui_widgets.cpp" "${IMGUI}/backends/imgui_impl_sdl3.cpp"
    "${IMGUI}/backends/imgui_impl_sdlrenderer3.cpp" "${IMGUI}/backends/imgui_impl_vulkan.cpp")
target_include_directories(uc_ui SYSTEM PUBLIC "${IMGUI}")
target_link_libraries(uc_ui PUBLIC SDL3::SDL3-static Vulkan::Vulkan)

file(GLOB host CONFIGURE_DEPENDS "${TITLE}/src/common/*.cpp")
list(FILTER host EXCLUDE REGEX "/(test_[^/]*|game_info|xbe_online_guest_net|xbe_language|xbe_weapon_wheel_ui|xbe_trial_(coroutines|graphics_ui|menu_input|guest_input))[.]cpp$")
file(GLOB runtime CONFIGURE_DEPENDS "${SDK}/*/*.cpp")
list(FILTER runtime EXCLUDE REGEX "/(menu/[^/]+|gpu/(d3d12|vulkan|render_thread)|app/(main_sdl|game_files|settings)|xdk/(dsound|d3d8|xnet)|core/input|audio/sdl_audio|kernel/(files|xboxkrnl))[.]cpp$")
add_executable(urbanchaos ${runtime} ${host} coroutines/xbe_trial_coroutines.cpp roll_call/render.cpp
    input/input.cpp "${STAGE}/sdl_input.cpp" "${STAGE}/game_files.cpp" "${STAGE}/files.cpp"
    "${TITLE}/src/compat/dsound.cpp" "${TITLE}/src/compat/xbe_dsp_image.cpp" "${TITLE}/src/compat/xbe_audio_loop.cpp"
    "${STAGE}/prompts.cpp"
    "${STAGE}/render_thread.cpp" "${STAGE}/d3d8.cpp" "${STAGE}/sdl_audio.cpp"
    "${TITLE}/src/compat/control_indexed.c"
    "${STAGE}/xbe_weapon_wheel_ui.cpp" "${STAGE}/xbe_trial_graphics_ui.cpp"
    "${STAGE}/xbe_frontend_fonts.cpp"
    "${STAGE}/main_sdl.cpp" "${STAGE}/game_info.cpp" "${STAGE}/xbe_graphics_settings.cpp" "${STAGE}/settings.cpp"
    "${STAGE}/xbe_language.cpp" "${TITLE}/src/compat/xbe_health_settings.cpp"
    "${TITLE}/src/compat/xbe_audio_settings.cpp")
target_compile_definitions(urbanchaos PRIVATE XBE_HAVE_GLSLANG=1 XBE_GLSLANG_BUILT=1)
set_source_files_properties("${STAGE}/xbe_trial_graphics_ui.cpp" PROPERTIES COMPILE_DEFINITIONS UC_NATIVE_XBL_SETUP)
foreach(unit corpse_shield_physics death_spasm ragdoll_drag)
    set_source_files_properties("${TITLE}/src/common/xbe_${unit}.cpp" PROPERTIES COMPILE_OPTIONS "-include;xmmintrin.h")
endforeach()
target_include_directories(urbanchaos PRIVATE "${STAGE}" "${CMAKE_CURRENT_SOURCE_DIR}" "${ROOT}/native/archive_reader")
foreach(unit archive_reader/archive_reader archive_lookup texture_asset/texture_asset font model_asset model_pose
        model_render material_asset texture_sequence animation_asset animation_sample animation_blend
        animation_skeleton animation_binding)
    target_sources(urbanchaos PRIVATE "${ROOT}/native/${unit}.c")
endforeach()
target_include_directories(urbanchaos SYSTEM PRIVATE "${TOML_SOURCE}/include" "${DEPS}/glslang" "${DEPS}/stb")
target_link_libraries(urbanchaos PRIVATE uc_config uc_guest uc_ui glslang glslang-default-resource-limits SPIRV
    $<LINK_ONLY:PkgConfig::CAIRO> OpenSSL::Crypto Threads::Threads ZLIB::ZLIB ${CMAKE_DL_LIBS})
set_source_files_properties("${STAGE}/prompts.cpp" PROPERTIES INCLUDE_DIRECTORIES "${CAIRO_INCLUDE_DIRS}")
target_link_options(urbanchaos PRIVATE -fuse-ld=lld -Wl,--exclude-libs,ALL -Wl,--error-limit=0)
set_target_properties(urbanchaos PROPERTIES BUILD_WITH_INSTALL_RPATH ON INSTALL_RPATH "$ORIGIN/../lib")
include(CTest)
include(art/stage.cmake)
include(guide/stage.cmake)
include(guest_net/stage.cmake)
if(BUILD_TESTING)
    add_subdirectory(coroutines)
    add_subdirectory(input)
    add_subdirectory(roll_call)
    add_test(NAME native_paired_inputs COMMAND "${Python3_EXECUTABLE}" -B
        "${CMAKE_CURRENT_SOURCE_DIR}/test/verify_build.py" "${TITLE}" "${SDK}" "$<TARGET_FILE:urbanchaos>")
    add_test(NAME native_launcher COMMAND "${Python3_EXECUTABLE}" -B -m unittest discover
        -s "${CMAKE_CURRENT_SOURCE_DIR}/launcher" -p test_native_setup.py)
    # Several shared test programs use assert for both actions and checks.
    get_property(native_targets DIRECTORY PROPERTY BUILDSYSTEM_TARGETS)
    foreach(test IN LISTS native_targets)
        if(test MATCHES "^uc_test_")
            target_compile_options(${test} PRIVATE -UNDEBUG)
        endif()
    endforeach()
endif()
