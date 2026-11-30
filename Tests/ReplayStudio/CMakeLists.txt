cmake_minimum_required(VERSION 3.24)
project(LateBrakeReplayStudio LANGUAGES CXX)

option(REPLAY_STUDIO_ENABLE_SANITIZERS "Enable ASan/UBSan on supported compilers" OFF)
option(REPLAY_STUDIO_ENABLE_CLI "Build the portable archive inspector" ON)
option(REPLAY_STUDIO_ENABLE_PYTHON "Run Python CLI integration tests" ON)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

get_filename_component(REPLAY_STUDIO_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
set(REPLAY_STUDIO_INCLUDES "${REPLAY_STUDIO_ROOT}/Source/Latebrake/Public")

add_library(latebrake_replay_studio INTERFACE)
target_include_directories(latebrake_replay_studio INTERFACE "${REPLAY_STUDIO_INCLUDES}")
target_compile_features(latebrake_replay_studio INTERFACE cxx_std_20)

if(MSVC)
    target_compile_options(latebrake_replay_studio INTERFACE /W4 /permissive- /EHsc)
else()
    target_compile_options(latebrake_replay_studio INTERFACE
        -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion)
endif()

if(REPLAY_STUDIO_ENABLE_SANITIZERS)
    if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU" AND NOT WIN32)
        target_compile_options(latebrake_replay_studio INTERFACE
            -fsanitize=address,undefined -fno-omit-frame-pointer)
        target_link_options(latebrake_replay_studio INTERFACE
            -fsanitize=address,undefined -fno-omit-frame-pointer)
    else()
        message(FATAL_ERROR "Portable ASan/UBSan option requires Clang/GCC on non-Windows")
    endif()
endif()

include(CTest)

file(GLOB REPLAY_STUDIO_TEST_SOURCES CONFIGURE_DEPENDS
    "${REPLAY_STUDIO_ROOT}/Tests/Standalone/ReplayStudio*Tests.cpp")
foreach(TEST_SOURCE IN LISTS REPLAY_STUDIO_TEST_SOURCES)
    get_filename_component(TEST_NAME "${TEST_SOURCE}" NAME_WE)
    add_executable("${TEST_NAME}" "${TEST_SOURCE}")
    target_link_libraries("${TEST_NAME}" PRIVATE latebrake_replay_studio)
    # Portable tests use assert for both admission and verification; do not
    # let optimized builds silently skip those operations.
    if(MSVC)
        target_compile_options("${TEST_NAME}" PRIVATE /UNDEBUG)
    else()
        target_compile_options("${TEST_NAME}" PRIVATE -UNDEBUG)
    endif()
    target_include_directories("${TEST_NAME}" PRIVATE
        "${REPLAY_STUDIO_ROOT}/Tests/Standalone")
    if(TEST_NAME MATCHES "ReplayStudioNative(Bridge|SummaryIntegration)Tests")
        target_include_directories("${TEST_NAME}" BEFORE PRIVATE
            "${REPLAY_STUDIO_ROOT}/Tests/Mocks")
    endif()
    add_test(NAME "${TEST_NAME}" COMMAND "${TEST_NAME}")
    set_tests_properties("${TEST_NAME}" PROPERTIES TIMEOUT 30)
endforeach()

if(REPLAY_STUDIO_ENABLE_CLI)
    add_executable(replay-studio
        "${REPLAY_STUDIO_ROOT}/Tools/ReplayStudio/ReplayStudioInspector.cpp")
    target_link_libraries(replay-studio PRIVATE latebrake_replay_studio)
    add_executable(replay-studio-fixture
        "${REPLAY_STUDIO_ROOT}/Tests/Standalone/ReplayStudioArchiveFixtureTool.cpp")
    target_link_libraries(replay-studio-fixture PRIVATE latebrake_replay_studio)
    if(MSVC)
        target_compile_options(replay-studio-fixture PRIVATE /UNDEBUG)
    else()
        target_compile_options(replay-studio-fixture PRIVATE -UNDEBUG)
    endif()
    target_include_directories(replay-studio-fixture PRIVATE
        "${REPLAY_STUDIO_ROOT}/Tests/Standalone")
endif()

if(REPLAY_STUDIO_ENABLE_CLI AND REPLAY_STUDIO_ENABLE_PYTHON)
    find_package(Python3 COMPONENTS Interpreter)
    if(Python3_Interpreter_FOUND)
        add_test(NAME ReplayStudioCliIntegration COMMAND
            "${Python3_EXECUTABLE}"
            "${REPLAY_STUDIO_ROOT}/Tests/Editor/ReplayStudioCliIntegrationTests.py"
            --inspector "$<TARGET_FILE:replay-studio>"
            --fixture "$<TARGET_FILE:replay-studio-fixture>")
        set_tests_properties(ReplayStudioCliIntegration PROPERTIES TIMEOUT 120)
    endif()
endif()
