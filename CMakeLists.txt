cmake_minimum_required(VERSION 3.29)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)

project(MetroHack VERSION 0.1.0 LANGUAGES CXX)

# Game-independent logic. Builds and tests on any machine, no Geode needed.
add_library(metro-core STATIC
    core/Feature.cpp
    core/Catalog.cpp
    core/Layout.cpp
    core/MenuLayout.cpp
    core/Backrooms.cpp
    core/Replay.cpp
    core/ReplayFormat.cpp
    core/Safety.cpp
    core/LevelText.cpp
    core/StartPos.cpp
    core/Stats.cpp
)
target_include_directories(metro-core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
set_target_properties(metro-core PROPERTIES POSITION_INDEPENDENT_CODE ON)

option(METROHACK_TESTS_ONLY "Build only the core and its tests (no Geode SDK)" OFF)

if (METROHACK_TESTS_ONLY)
    enable_testing()
    add_executable(metro-tests tests/main.cpp)
    target_link_libraries(metro-tests PRIVATE metro-core)
    target_compile_options(metro-core PRIVATE -Wall -Wextra)
    target_compile_options(metro-tests PRIVATE -Wall -Wextra)
    target_compile_definitions(metro-tests PRIVATE METRO_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME metro-tests COMMAND metro-tests)
    return()
endif()

if (NOT DEFINED ENV{GEODE_SDK})
    message(FATAL_ERROR "GEODE_SDK is not set. Install the Geode SDK, or pass -DMETROHACK_TESTS_ONLY=ON to build just the core tests.")
endif()

file(GLOB_RECURSE SOURCES CONFIGURE_DEPENDS src/*.cpp)
add_library(${PROJECT_NAME} SHARED ${SOURCES})
target_include_directories(${PROJECT_NAME} PRIVATE src)

add_subdirectory($ENV{GEODE_SDK} ${CMAKE_CURRENT_BINARY_DIR}/geode)

# We are a mod menu, so draw on top of mods that hook the frame early.
set(IMGUI_HOOK_EARLY OFF CACHE BOOL "" FORCE)
CPMAddPackage("gh:matcool/gd-imgui-cocos#934958c68b1f050a8976d893584fa71368c1df1f")

target_link_libraries(${PROJECT_NAME} metro-core imgui-cocos)
setup_geode_mod(${PROJECT_NAME})
