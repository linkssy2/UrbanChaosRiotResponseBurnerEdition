find_package(PNG REQUIRED)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_LIST_DIR}/stage.py" "${SDK}/gpu/vulkan.cpp"
    "${TITLE}/src/compat/xbe_smooth_fog.h" "${TITLE}/src/compat/xbe_smooth_fog_state.h"
    "${TITLE}/src/compat/xbe_coop_aim_blur_sample.h"
    "${TITLE}/src/compat/xbe_graffiti_alpha.h" "${TITLE}/src/compat/test_xbe_world_textures.cpp"
    "${TITLE}/src/compat/test_signed_lighting.cpp" "${TITLE}/src/compat/test_smooth_fog.cpp"
    "${TITLE}/src/compat/xbe_hd_ui.cpp" "${TITLE}/src/compat/xbe_hd_ui_artwork.h"
    "${TITLE}/src/compat/xbe_hd_ui_restored.h" "${TITLE}/src/compat/xbe_world_textures.h"
    "${TITLE}/src/compat/xbe_ledge_uv.h" "${TITLE}/src/compat/test_hd_ui_restored.cpp"
    "${TITLE}/src/compat/test_hd_ui.cpp")
target_sources(urbanchaos PRIVATE "${STAGE}/xbe_hd_ui.cpp" "${STAGE}/vulkan.cpp")
target_link_libraries(urbanchaos PRIVATE PNG::PNG)
target_link_libraries(uc_guest PRIVATE PNG::PNG)
if(BUILD_TESTING)
    add_executable(uc_test_art "${STAGE}/test_art.cpp" "${ROOT}/native/environment_fog.c")
    add_executable(uc_test_world "${STAGE}/test_world.cpp")
    add_executable(uc_test_png "${STAGE}/test_hd_ui_restored.cpp")
    add_executable(uc_test_hd_ui "${STAGE}/test_hd_ui.cpp" "${STAGE}/xbe_hd_ui.cpp"
        "${ROOT}/native/font.c" "${ROOT}/native/texture_asset/texture_asset.c"
        "${ROOT}/native/archive_reader/archive_reader.c" "${ROOT}/native/archive_lookup.c")
    foreach(target uc_test_png uc_test_hd_ui uc_test_art uc_test_world)
        target_include_directories(${target} PRIVATE "${STAGE}" "${CMAKE_CURRENT_SOURCE_DIR}"
            "${ROOT}/native/archive_reader")
        target_link_libraries(${target} PRIVATE uc_config OpenSSL::Crypto PNG::PNG ZLIB::ZLIB Threads::Threads)
    endforeach()
    add_test(NAME linux_png COMMAND uc_test_png)
    add_test(NAME linux_signed_lighting_and_fog COMMAND uc_test_art)
    add_test(NAME linux_world_textures COMMAND uc_test_world)
    add_test(NAME linux_missing_hd_ui COMMAND uc_test_hd_ui --missing)
endif()
