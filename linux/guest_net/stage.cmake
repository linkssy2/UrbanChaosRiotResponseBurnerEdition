set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_LIST_DIR}/stage.py"
    "${ROOT}/scripts/prepare_xbe_xnet.py"
    "${ROOT}/scripts/prepare_xbe_online_guest_net.py"
    "${SDK}/kernel/xboxkrnl.cpp" "${SDK}/xdk/xnet.cpp"
    "${TITLE}/src/compat/xboxkrnl.cpp"
    "${TITLE}/src/common/xbe_online_guest_net.cpp")
set(uc_net_test_args)
if(BUILD_TESTING)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
        "${TITLE}/src/compat/test_online_guest_net.cpp"
        "${TITLE}/src/compat/test_online_console.cpp"
        "${ROOT}/scripts/test_xbe_online_nat.cpp")
    set(uc_net_test_args --tests)
endif()
execute_process(COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_LIST_DIR}/stage.py"
    "${SDK}" "${TITLE}" "${STAGE}" ${uc_net_test_args} COMMAND_ERROR_IS_FATAL ANY)
target_sources(urbanchaos PRIVATE "${STAGE}/uc_xboxkrnl.cpp" "${STAGE}/uc_xnet.cpp"
    "${STAGE}/xbe_online_guest_net.cpp")

if(BUILD_TESTING)
    foreach(test IN ITEMS online_des_exports online_modexp)
        configure_file("${TITLE}/src/compat/test_${test}.cpp" "${STAGE}/test_${test}.cpp" COPYONLY)
    endforeach()
    foreach(test IN ITEMS online_ethernet online_peer_route online_net_diagnostics xnet_address)
        configure_file("${ROOT}/scripts/test_xbe_${test}.cpp" "${STAGE}/test_${test}.cpp" COPYONLY)
    endforeach()
    foreach(test IN ITEMS online_guest_net online_nat online_ethernet online_peer_route
            online_console online_des_exports online_modexp
            online_net_diagnostics xnet_address xnet_registration)
        add_executable(uc_test_${test} "${STAGE}/test_${test}.cpp")
        target_include_directories(uc_test_${test} PRIVATE "${STAGE}" "${CMAKE_CURRENT_SOURCE_DIR}")
        target_include_directories(uc_test_${test} SYSTEM PRIVATE "${UC_CURL_INCLUDE}")
        target_link_libraries(uc_test_${test} PRIVATE uc_config OpenSSL::Crypto Threads::Threads "${UC_CURL_LIB}")
        add_test(NAME native_${test} COMMAND uc_test_${test})
    endforeach()
    target_include_directories(uc_test_online_nat PRIVATE "${ROOT}/scripts")
endif()
