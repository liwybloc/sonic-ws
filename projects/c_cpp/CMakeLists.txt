# Copyright (c) 2026 Lily (liwybloc)
#
# Licensed for personal, non-commercial use only. Commercial use, redistribution, sublicensing, sale, rental, lease,
# or inclusion in a paid product or service is prohibited without prior
# written permission from the copyright holder.
#
# See the LICENSE file in the project root for the full license terms.
#
# License-Identifier: LicenseRef-Lily-Personal-NonCommercial-2026

cmake_minimum_required(VERSION 3.25)

project(sonic_ws_native
        VERSION 2.4.0
        DESCRIPTION "SonicWS C and C++ bindings"
        LANGUAGES C CXX
)

option(SONIC_WS_SHARED "Build shared Rust backend" OFF)
option(SONIC_WS_BUILD_TESTS "Build native tests" ON)

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Rust backend

include(FetchContent)

FetchContent_Declare(
        Corrosion
        GIT_REPOSITORY https://github.com/corrosion-rs/corrosion.git
        GIT_TAG v0.6
        GIT_SHALLOW TRUE
)

FetchContent_MakeAvailable(Corrosion)

if(SONIC_WS_SHARED)
    set(SONIC_WS_CRATE_TYPE cdylib)
else()
    set(SONIC_WS_CRATE_TYPE staticlib)
endif()

corrosion_import_crate(
        MANIFEST_PATH "${CMAKE_CURRENT_SOURCE_DIR}/Cargo.toml"
        CRATES sonic-ws-native
        CRATE_TYPES ${SONIC_WS_CRATE_TYPE}
)

# Discover native source files

file(GLOB_RECURSE SONIC_WS_C_SOURCES CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/src/c/*.c"
)

file(GLOB_RECURSE SONIC_WS_CPP_SOURCES CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/src/cpp/*.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/cpp/*.cc"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/cpp/*.cxx"
)

# C library

if(SONIC_WS_C_SOURCES)
    add_library(sonic_ws_c STATIC ${SONIC_WS_C_SOURCES})
    set(SONIC_WS_C_SCOPE PUBLIC)
else()
    add_library(sonic_ws_c INTERFACE)
    set(SONIC_WS_C_SCOPE INTERFACE)
endif()

target_include_directories(sonic_ws_c ${SONIC_WS_C_SCOPE}
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

target_link_libraries(sonic_ws_c ${SONIC_WS_C_SCOPE}
        sonic_ws_native
)

target_compile_features(sonic_ws_c ${SONIC_WS_C_SCOPE}
        c_std_17
)

# C++ library

if(SONIC_WS_CPP_SOURCES)
    find_package(Boost CONFIG REQUIRED)
    add_library(sonic_ws_cpp STATIC ${SONIC_WS_CPP_SOURCES})
    target_link_libraries(sonic_ws_cpp PRIVATE Boost::headers)
    set(SONIC_WS_CPP_SCOPE PUBLIC)
else()
    add_library(sonic_ws_cpp INTERFACE)
    set(SONIC_WS_CPP_SCOPE INTERFACE)
endif()

target_include_directories(sonic_ws_cpp ${SONIC_WS_CPP_SCOPE}
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

target_link_libraries(sonic_ws_cpp ${SONIC_WS_CPP_SCOPE}
        sonic_ws_c
)

target_compile_features(sonic_ws_cpp ${SONIC_WS_CPP_SCOPE}
        cxx_std_20
)

# Public aliases

add_library(sonic::c ALIAS sonic_ws_c)
add_library(sonic::cpp ALIAS sonic_ws_cpp)

# Tests

if(SONIC_WS_BUILD_TESTS)
    enable_testing()

    add_executable(sonic_ws_test
            tests/main.cpp
            tests/Connections.cpp
            tests/Packets.cpp
    )

    target_link_libraries(sonic_ws_test PRIVATE
            sonic::cpp
    )

    foreach(suite IN ITEMS packets connections timers)
        add_test(NAME sonic_ws.native.${suite} COMMAND sonic_ws_test ${suite})
        set_tests_properties(sonic_ws.native.${suite} PROPERTIES TIMEOUT 20)
    endforeach()
endif()
