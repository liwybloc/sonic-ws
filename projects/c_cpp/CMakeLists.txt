cmake_minimum_required(VERSION 3.25)

project(sonic_ws
        VERSION 0.1.0
        DESCRIPTION "SonicWS C/C++ bindings"
        LANGUAGES C CXX
)

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(FetchContent)

FetchContent_Declare(
        Corrosion
        GIT_REPOSITORY https://github.com/corrosion-rs/corrosion.git
        GIT_TAG v0.6.1
        GIT_SHALLOW TRUE
)

FetchContent_MakeAvailable(Corrosion)

# rust core config
set(SONIC_WS_CORE_MANIFEST
        "${CMAKE_CURRENT_SOURCE_DIR}/../core/Cargo.toml"
        CACHE FILEPATH "SonicWS Rust core manifest"
)

option(SONIC_WS_SHARED "Use shared Rust library" OFF)

if(SONIC_WS_SHARED)
    set(SONIC_WS_CRATE_TYPE cdylib)
else()
    set(SONIC_WS_CRATE_TYPE staticlib)
endif()

# rust core + C api enabled
corrosion_import_crate(
        MANIFEST_PATH "${SONIC_WS_CORE_MANIFEST}"
        CRATES sonic-ws-core
        CRATE_TYPES ${SONIC_WS_CRATE_TYPE}
        FEATURES c-api
        NO_DEFAULT_FEATURES
)

# C interface
add_library(sonic_ws_c INTERFACE)

target_include_directories(sonic_ws_c INTERFACE
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

target_link_libraries(sonic_ws_c INTERFACE
        sonic_ws_core
)

target_compile_features(sonic_ws_c INTERFACE
        c_std_17
)

add_library(sonic::c ALIAS sonic_ws_c)

# C++ interface
add_library(sonic_ws_cpp INTERFACE)

target_link_libraries(sonic_ws_cpp INTERFACE
        sonic_ws_c
)

target_compile_features(sonic_ws_cpp INTERFACE
        cxx_std_20
)

add_library(sonic::cpp ALIAS sonic_ws_cpp)