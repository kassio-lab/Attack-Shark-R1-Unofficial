cmake_minimum_required(VERSION 3.16)

project(attackshark-r1-unofficial VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Widgets Network Concurrent)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Widgets Network Concurrent)
find_package(PkgConfig REQUIRED)
pkg_check_modules(UDEV REQUIRED libudev)
pkg_check_modules(LIBUSB REQUIRED libusb-1.0)

add_library(r1_core STATIC
    src/core/device_settings.cpp
    src/core/device_settings.h
    src/core/profile_catalog.cpp
    src/core/profile_catalog.h
    src/core/settings_store.cpp
    src/core/settings_store.h
    src/core/system_integration.cpp
    src/core/system_integration.h
)
target_include_directories(r1_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(r1_core PUBLIC Qt${QT_VERSION_MAJOR}::Core)

add_library(r1_hardware STATIC
    src/hardware/device_discovery.cpp
    src/hardware/device_discovery.h
    src/hardware/mouse_controller.cpp
    src/hardware/mouse_controller.h
    src/hardware/protocol.cpp
    src/hardware/protocol.h
    src/hardware/usb_access_stats.cpp
    src/hardware/usb_access_stats.h
    src/hardware/usb_transport.cpp
    src/hardware/usb_transport.h
)
target_include_directories(r1_hardware PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${UDEV_INCLUDE_DIRS}
    ${LIBUSB_INCLUDE_DIRS}
)
target_link_libraries(r1_hardware PUBLIC
    r1_core
    Qt${QT_VERSION_MAJOR}::Core
    ${UDEV_LIBRARIES}
    ${LIBUSB_LIBRARIES}
)

add_library(r1_ui STATIC
    src/ui/main_window.cpp
    src/ui/main_window.h
    src/ui/widgets.cpp
    src/ui/widgets.h
)
target_include_directories(r1_ui PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(r1_ui PUBLIC
    r1_hardware
    r1_core
    Qt${QT_VERSION_MAJOR}::Widgets
    Qt${QT_VERSION_MAJOR}::Network
    Qt${QT_VERSION_MAJOR}::Concurrent
)

add_executable(attackshark-r1-unofficial
    src/main.cpp
    src/app/desktop_session.cpp
    src/app/desktop_session.h
    src/app/single_instance.cpp
    src/app/single_instance.h
    src/app/theme.cpp
    src/app/theme.h
    mouse_model_display.qrc
)
target_link_libraries(attackshark-r1-unofficial PRIVATE r1_ui)

add_library(r1_cli_support STATIC
    src/cli/cli_support.cpp
    src/cli/cli_support.h
)
target_include_directories(r1_cli_support PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(r1_cli_support PUBLIC r1_hardware r1_core)

add_executable(attackshark-r1-unofficial-apply
    src/cli/apply_settings.cpp
)
target_link_libraries(attackshark-r1-unofficial-apply PRIVATE r1_cli_support)

# Distribution builds may supply the source revision without a Git checkout.
set(R1_REVISION "unknown" CACHE STRING "Source revision for --version")
foreach(binary attackshark-r1-unofficial attackshark-r1-unofficial-apply)
    target_compile_definitions(${binary} PRIVATE R1_REVISION="${R1_REVISION}")
endforeach()

include(GNUInstallDirs)
install(TARGETS attackshark-r1-unofficial attackshark-r1-unofficial-apply
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)
install(FILES packaging/attackshark-r1-unofficial.desktop
    DESTINATION ${CMAKE_INSTALL_DATADIR}/applications
)
install(FILES packaging/icons/attackshark-r1-unofficial.png
    DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/512x512/apps
)

# The udev rule only makes sense for a system-wide install. A per-user install
# under ~/.local cannot make udev read it, so skip it there unless the packager
# explicitly asks for it.
if(CMAKE_INSTALL_PREFIX MATCHES "^/usr(/.*)?$")
    set(R1_INSTALL_UDEV_RULES_DEFAULT ON)
else()
    set(R1_INSTALL_UDEV_RULES_DEFAULT OFF)
endif()
option(R1_INSTALL_UDEV_RULES
    "Install the udev rule granting non-root access to the mouse"
    ${R1_INSTALL_UDEV_RULES_DEFAULT})

# udev only ever reads rules from its own directories ($prefix/lib/udev/rules.d
# and the system ones), never from $prefix/lib64, so the destination must not
# follow CMAKE_INSTALL_LIBDIR: a distribution building with
# -DCMAKE_INSTALL_LIBDIR=lib64 would otherwise install a rule that is never
# loaded.
set(R1_UDEV_RULES_DIR "lib/udev/rules.d" CACHE STRING
    "Install directory for the udev rule, relative to the install prefix")

if(R1_INSTALL_UDEV_RULES)
    install(FILES packaging/99-attackshark-r1.rules
        DESTINATION ${R1_UDEV_RULES_DIR}
    )
endif()

# `make uninstall` (or `cmake --build build --target uninstall`) removes exactly
# the files installed above. Distribution packagers can ignore this target and
# use their own package manifests instead.
if(NOT TARGET uninstall)
    configure_file(
        ${CMAKE_CURRENT_SOURCE_DIR}/cmake/Uninstall.cmake.in
        ${CMAKE_CURRENT_BINARY_DIR}/Uninstall.cmake
        @ONLY
    )
    add_custom_target(uninstall
        COMMAND ${CMAKE_COMMAND} -P ${CMAKE_CURRENT_BINARY_DIR}/Uninstall.cmake
        COMMENT "Removing installed Attack Shark R1 Unofficial files"
    )
endif()

# Fault injection used to be enabled by compiling with -DR1_ENABLE_FAULT_INJECTION
# by hand, which made it possible to ship a binary with the hook compiled in.
# It is a CMake option now and is refused in Release builds, where the hook must
# never exist.
option(R1_ENABLE_FAULT_INJECTION
    "Compile the test-only write-failure injection hook (Debug/RelWithDebInfo only)" OFF)
if(R1_ENABLE_FAULT_INJECTION)
    if(CMAKE_BUILD_TYPE STREQUAL "Release" OR CMAKE_BUILD_TYPE STREQUAL "MinSizeRel")
        message(FATAL_ERROR
            "R1_ENABLE_FAULT_INJECTION is a test hook and must never be part of "
            "a Release build; configure a Debug build instead.")
    endif()
    target_compile_definitions(r1_hardware PRIVATE R1_ENABLE_FAULT_INJECTION)
endif()

include(CTest)
if(BUILD_TESTING)
    # Tests that need a physical Attack Shark mouse are opt-in: the default
    # `ctest` run must never touch the user's hardware.
    option(R1_ENABLE_HARDWARE_TESTS
        "Register tests that talk to a physical Attack Shark mouse (opt-in)" OFF)
    add_subdirectory(tests)
endif()
