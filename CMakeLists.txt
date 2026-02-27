cmake_minimum_required(VERSION 3.16)

project(usb_proxy
    VERSION 1.0
    LANGUAGES CXX
)

# ------------------------------------------------------------
# Global Settings
# ------------------------------------------------------------

set(CMAKE_CXX_STANDARD 14)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Options
option(BUILD_TESTS "Build unit tests" OFF)
option(ENABLE_SANITIZERS "Enable address/undefined sanitizers (Debug only)" OFF)

# ------------------------------------------------------------
# Dependencies
# ------------------------------------------------------------

find_package(PkgConfig REQUIRED)
pkg_check_modules(LIBUSB REQUIRED libusb-1.0)

find_package(Threads REQUIRED)

# ------------------------------------------------------------
# Warnings (clean modern defaults)
# ------------------------------------------------------------

add_compile_options(
    -Wall
    -Wextra
    # -Wpedantic
    # -Wconversion
    -Wshadow
)

# ------------------------------------------------------------
# Core Library (src/)
# ------------------------------------------------------------

set(SRC_FILES
    examples/keyboard.cpp
    examples/device-libusb.cpp
    examples/misc.cpp
)

add_library(usb_proxy_lib ${SRC_FILES})

target_include_directories(usb_proxy_lib
    PUBLIC
        ${LIBUSB_INCLUDE_DIRS}
        ${CMAKE_CURRENT_SOURCE_DIR}/examples
)

target_link_libraries(usb_proxy_lib
    PUBLIC
        ${LIBUSB_LIBRARIES}
        Threads::Threads
)

# ------------------------------------------------------------
# Main Executable
# ------------------------------------------------------------

add_executable(usb-proxy
    examples/keyboard.cpp
)

target_link_libraries(usb-proxy
    PRIVATE
        usb_proxy_lib
)

# ------------------------------------------------------------
# Sanitizers (Debug Only)
# ------------------------------------------------------------

if(ENABLE_SANITIZERS AND CMAKE_BUILD_TYPE STREQUAL "Debug")
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -fsanitize=address,undefined -fno-omit-frame-pointer")
endif()

# ------------------------------------------------------------
# Testing (GoogleTest)
# ------------------------------------------------------------

if(BUILD_TESTS)

    enable_testing()

    include(FetchContent)

    FetchContent_Declare(
        googletest
        URL https://github.com/google/googletest/archive/refs/tags/v1.14.0.zip
    )

    # Prevent gtest from forcing its own CRT settings (important for Windows)
    set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)

    FetchContent_MakeAvailable(googletest)

    add_executable(usb-proxy-tests
        tests/test_proxy.cpp
        tests/controllers/MantaGamepadTests.cpp
        tests/controllers/SideWinderGamePadTests.cpp
    )

    target_link_libraries(usb-proxy-tests
        PRIVATE
            usb_proxy_lib
            GTest::gtest_main
    )

    include(GoogleTest)
    gtest_discover_tests(usb-proxy-tests)

endif()
