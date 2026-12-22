# Hardware-touching default tests run with the hardware gate closed:
# R1_TEST_DISABLE_HARDWARE makes libudev discovery return nothing and refuses
# UsbSession::open() before libusb_init/open/detach/claim. Tests also inject
# synthetic UI/hardware backends. r1.authorization deliberately runs without the
# gate but uses only simulated resolution and transport, so the VID/PID guard is
# tested on its own without any physical device. The opt-in hardware probe is
# the only test that talks to a real mouse.
add_executable(r1_protocol_tests protocol_tests.cpp)
target_link_libraries(r1_protocol_tests PRIVATE r1_hardware r1_core)
add_test(NAME r1.protocol COMMAND r1_protocol_tests)
set_tests_properties(r1.protocol PROPERTIES
    ENVIRONMENT "R1_TEST_DISABLE_HARDWARE=1"
)

add_executable(r1_settings_tests settings_tests.cpp)
target_link_libraries(r1_settings_tests PRIVATE r1_core)
add_test(NAME r1.settings COMMAND r1_settings_tests)
set_tests_properties(r1.settings PROPERTIES
    ENVIRONMENT "R1_TEST_DISABLE_HARDWARE=1"
)

add_executable(r1_ui_tests
    ui_tests.cpp
    ${PROJECT_SOURCE_DIR}/mouse_model_display.qrc
)
target_link_libraries(r1_ui_tests PRIVATE r1_ui)
add_test(NAME r1.ui COMMAND r1_ui_tests)
set_tests_properties(r1.ui PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;R1_TEST_DISABLE_HARDWARE=1"
    TIMEOUT 60
)

# Authorization + CLI guard checks. This test runs WITHOUT the global hardware
# gate and uses simulated device resolution/transport for every hardware call:
# no physical device is discovered, opened or probed, and the VID/PID refusal is
# proven deterministically on any machine.
add_executable(r1_authorization_tests authorization_tests.cpp)
target_link_libraries(r1_authorization_tests PRIVATE r1_cli_support r1_hardware r1_core)
add_test(NAME r1.authorization COMMAND r1_authorization_tests)
set_tests_properties(r1.authorization PROPERTIES
    TIMEOUT 60
)

# Hardware isolation is tested separately from VID/PID authorization: with the
# gate active even an authorized simulated location is refused and no transport
# is called.
add_executable(r1_isolation_tests isolation_tests.cpp)
target_link_libraries(r1_isolation_tests PRIVATE r1_hardware r1_core)
add_test(NAME r1.isolation COMMAND r1_isolation_tests)
set_tests_properties(r1.isolation PROPERTIES
    ENVIRONMENT "R1_TEST_DISABLE_HARDWARE=1"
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