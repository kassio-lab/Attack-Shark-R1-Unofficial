add_executable(r1_protocol_tests protocol_tests.cpp)
target_link_libraries(r1_protocol_tests PRIVATE r1_hardware r1_core)
add_test(NAME r1.protocol COMMAND r1_protocol_tests)

add_executable(r1_settings_tests settings_tests.cpp)
target_link_libraries(r1_settings_tests PRIVATE r1_core)
add_test(NAME r1.settings COMMAND r1_settings_tests)

add_executable(r1_ui_tests
    ui_tests.cpp
    ${PROJECT_SOURCE_DIR}/mouse_model_display.qrc
)
target_link_libraries(r1_ui_tests PRIVATE r1_ui)
add_test(NAME r1.ui COMMAND r1_ui_tests)
set_tests_properties(r1.ui PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
    TIMEOUT 60
)

# Pure authorization checks: no device is ever opened (the assertions are that
# libusb_open() is never reached), so this runs in the default suite. On a
# machine with no foreign USB input node the real-device half is skipped.
add_executable(r1_authorization_tests authorization_tests.cpp)
target_link_libraries(r1_authorization_tests PRIVATE r1_hardware r1_core)
add_test(NAME r1.authorization COMMAND r1_authorization_tests)
set_tests_properties(r1.authorization PROPERTIES
    TIMEOUT 60
)

# This test uses the real libudev/libusb backends and requires a physical
# Attack Shark mouse. It is opt-in (-DR1_ENABLE_HARDWARE_TESTS=ON) so a plain
# `ctest` run never touches the user's hardware. It exits with 77 when no
# device is present so CTest marks it as skipped instead of failed. Pass
# --apply to the executable manually to exercise the write path.
if(R1_ENABLE_HARDWARE_TESTS)
    add_executable(r1_hardware_probe hardware_probe.cpp)
    target_link_libraries(r1_hardware_probe PRIVATE r1_hardware r1_core)
    add_test(NAME r1.hardware.probe COMMAND r1_hardware_probe)
    set_tests_properties(r1.hardware.probe PROPERTIES
        LABELS hardware
        SKIP_RETURN_CODE 77
        RUN_SERIAL TRUE
        TIMEOUT 30
    )
endif()