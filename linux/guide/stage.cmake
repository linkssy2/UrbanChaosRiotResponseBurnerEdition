set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_LIST_DIR}/stage.py"
    "${TITLE}/src/common/xbe_online_account_disk.h"
    "${TITLE}/src/common/xbe_online_console.h"
    "${TITLE}/src/common/xbe_online_des.h"
    "${TITLE}/src/common/xbe_online_guide_ui.inc"
    "${TITLE}/src/common/xbe_online_gamerpic.h"
    "${TITLE}/src/common/xbe_rex_guide_ui.inc"
    "${TITLE}/src/common/xbe_xrevive_popups_ui.inc")
find_path(UC_CURL_INCLUDE curl/curl.h HINTS "${DEPS}/curl/usr/include/x86_64-linux-gnu" REQUIRED)
find_library(UC_CURL_LIB NAMES curl libcurl.so.4 REQUIRED)
target_include_directories(urbanchaos SYSTEM PRIVATE "${UC_CURL_INCLUDE}")
target_link_libraries(urbanchaos PRIVATE "${UC_CURL_LIB}")
if(BUILD_TESTING)
    add_executable(uc_test_guide guide/test.cpp)
    target_include_directories(uc_test_guide PRIVATE "${STAGE}" "${CMAKE_CURRENT_SOURCE_DIR}")
    target_include_directories(uc_test_guide SYSTEM PRIVATE "${UC_CURL_INCLUDE}" "${DEPS}/stb")
    target_link_libraries(uc_test_guide PRIVATE uc_config uc_ui PNG::PNG OpenSSL::Crypto Threads::Threads "${UC_CURL_LIB}")
    add_test(NAME native_guide COMMAND uc_test_guide)
    foreach(test IN ITEMS account_disk des)
        configure_file("${ROOT}/scripts/test_xbe_online_${test}.cpp"
                       "${STAGE}/test_xbe_online_${test}.cpp" COPYONLY)
        add_executable(uc_test_${test} "${STAGE}/test_xbe_online_${test}.cpp")
        target_include_directories(uc_test_${test} PRIVATE "${STAGE}" "${CMAKE_CURRENT_SOURCE_DIR}")
        target_link_libraries(uc_test_${test} PRIVATE uc_config OpenSSL::Crypto)
        add_test(NAME native_${test} COMMAND uc_test_${test})
    endforeach()
endif()
