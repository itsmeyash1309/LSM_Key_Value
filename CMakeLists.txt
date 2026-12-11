cmake_minimum_required(VERSION 3.20)
project(lsm_kv VERSION 0.1.0 LANGUAGES CXX)

# Use modern C++20 without compiler-specific extensions
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Export compile_commands.json for IDE / clangd support
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Core LSM storage engine library
add_library(lsm_core
    src/memtable.cpp
    src/wal.cpp
    src/sstable.cpp
    src/db.cpp
)

target_include_directories(lsm_core
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
)

target_compile_features(lsm_core PUBLIC cxx_std_20)

# Helpful compiler warnings to catch bugs early
if(MSVC)
    target_compile_options(lsm_core PRIVATE /W4 /WX)
else()
    target_compile_options(lsm_core PRIVATE -Wall -Wextra -Wpedantic)
    if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        target_compile_options(lsm_core PRIVATE -Wno-unqualified-std-cast-call)
    endif()
endif()

# Small demo executable
add_executable(lsm_demo examples/main.cpp)
target_link_libraries(lsm_demo PRIVATE lsm_core)

# Enable CTest and register our test suite
include(CTest)
if(BUILD_TESTING)
    add_executable(lsm_tests tests/memtable_test.cpp)
    target_link_libraries(lsm_tests PRIVATE lsm_core)
    add_test(NAME lsm_tests COMMAND lsm_tests)

    add_executable(wal_tests tests/wal_test.cpp)
    target_link_libraries(wal_tests PRIVATE lsm_core)
    add_test(NAME wal_tests COMMAND wal_tests)

    add_executable(sstable_tests tests/sstable_test.cpp)
    target_link_libraries(sstable_tests PRIVATE lsm_core)
    add_test(NAME sstable_tests COMMAND sstable_tests)
endif()
