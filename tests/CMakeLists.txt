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

add_executable(r1_authorization_tests authorization_tests.cpp)
target_link_libraries(r1_authorization_tests PRIVATE r1_hardware r1_core)
add_test(NAME r1.authorization COMMAND r1_authorization_tests)
set_tests_properties(r1.authorization PROPERTIES
    LABELS hardware
    SKIP_RETURN_CODE 77
)

# This test uses the real libudev/libusb backends and requires a physical
# Attack Shark mouse. It exits with 77 when no device is present so CTest marks
# it as skipped instead of failed. Pass --apply to the executable manually to
# exercise the write path against real hardware.
add_executable(r1_hardware_probe hardware_probe.cpp)
target_link_libraries(r1_hardware_probe PRIVATE r1_hardware r1_core)
add_test(NAME r1.hardware.probe COMMAND r1_hardware_probe)
set_tests_properties(r1.hardware.probe PROPERTIES
    LABELS hardware
    SKIP_RETURN_CODE 77
    RUN_SERIAL TRUE
    TIMEOUT 30
)