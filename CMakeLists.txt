cmake_minimum_required(VERSION 3.14 FATAL_ERROR)
project(HELIX_CSR VERSION 2.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

option(HELIX_ENABLE_ASAN "Enable AddressSanitizer and UBSan" OFF)
option(HELIX_ENABLE_TSAN "Enable ThreadSanitizer" OFF)
option(HELIX_ENABLE_NATIVE "Enable -march=native optimization in Release" ON)
option(HELIX_BUILD_BENCHMARKS "Build benchmark executables" ON)
option(HELIX_BUILD_TESTS "Build unit and concurrency tests" ON)

if(HELIX_ENABLE_ASAN AND HELIX_ENABLE_TSAN)
    message(FATAL_ERROR "HELIX_ENABLE_ASAN and HELIX_ENABLE_TSAN are mutually exclusive.")
endif()

find_package(Threads REQUIRED)

add_library(helix_compile_options INTERFACE)
target_compile_options(helix_compile_options INTERFACE -Wall -Wextra -Wpedantic)

if(CMAKE_BUILD_TYPE STREQUAL "Release")
    target_compile_options(helix_compile_options INTERFACE -O3 -DNDEBUG)
    if(HELIX_ENABLE_NATIVE)
        target_compile_options(helix_compile_options INTERFACE -march=native)
    endif()
elseif(CMAKE_BUILD_TYPE STREQUAL "RelWithDebInfo")
    target_compile_options(helix_compile_options INTERFACE -O2 -g)
else()
    target_compile_options(helix_compile_options INTERFACE -g -O1)
endif()

if(HELIX_ENABLE_ASAN)
    target_compile_options(helix_compile_options INTERFACE -fsanitize=address,undefined -fno-omit-frame-pointer)
    target_link_options(helix_compile_options INTERFACE -fsanitize=address,undefined)
endif()

if(HELIX_ENABLE_TSAN)
    target_compile_options(helix_compile_options INTERFACE -fsanitize=thread -fno-omit-frame-pointer)
    target_link_options(helix_compile_options INTERFACE -fsanitize=thread)
endif()

include(CTest)

add_subdirectory(src)

if(HELIX_BUILD_TESTS)
    add_subdirectory(tests)
endif()

if(HELIX_BUILD_BENCHMARKS)
    add_subdirectory(benchmarks)
endif()

message(STATUS "HELIX-CSR v${PROJECT_VERSION} configured (${CMAKE_BUILD_TYPE}, ASan=${HELIX_ENABLE_ASAN}, TSan=${HELIX_ENABLE_TSAN})")
