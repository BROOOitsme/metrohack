# The Windows installer: one .exe with the built mod inside.
#   cmake -S installer -B build/installer -DMETROHACK_MOD=build/metrohack.menu.geode
cmake_minimum_required(VERSION 3.29)
project(MetroHackInstaller LANGUAGES CXX RC)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY MultiThreaded) # nothing else to install

set(METROHACK_MOD "" CACHE FILEPATH "The built metrohack.menu.geode")
cmake_path(ABSOLUTE_PATH METROHACK_MOD BASE_DIRECTORY ${CMAKE_BINARY_DIR}/../.. NORMALIZE)
if (NOT EXISTS ${METROHACK_MOD} OR IS_DIRECTORY ${METROHACK_MOD})
    message(FATAL_ERROR "Pass the built mod: -DMETROHACK_MOD=path/to/metrohack.menu.geode")
endif()

file(READ ${CMAKE_CURRENT_SOURCE_DIR}/../mod.json MOD_JSON)
string(JSON VERSION GET ${MOD_JSON} version)
string(REGEX MATCH "[0-9]+\\.[0-9]+\\.[0-9]+" VERSION ${VERSION})
string(REPLACE "." "," VERSION_COMMAS ${VERSION})
configure_file(installer.rc.in ${CMAKE_BINARY_DIR}/installer.rc @ONLY)
set_source_files_properties(${CMAKE_BINARY_DIR}/installer.rc PROPERTIES OBJECT_DEPENDS "${METROHACK_MOD};${CMAKE_CURRENT_SOURCE_DIR}/logo.ico")

# The website's address, for update checks. Empty turns them off.
file(STRINGS ${CMAKE_CURRENT_SOURCE_DIR}/../site/address.txt SITE_ADDRESS LIMIT_COUNT 1)
set(METROHACK_SITE "${SITE_ADDRESS}" CACHE STRING "Address of the website, without a final slash")
if (NOT METROHACK_SITE MATCHES "^(https://[a-z0-9./-]*[a-z0-9]|http://127\\.0\\.0\\.1:[0-9]+)?$")
    message(FATAL_ERROR "The website's address must start with https:// and have no final slash: ${METROHACK_SITE}")
endif()

add_executable(MetroHack-Installer WIN32 main.cpp app.manifest ${CMAKE_BINARY_DIR}/installer.rc)
target_compile_definitions(MetroHack-Installer PRIVATE UNICODE _UNICODE METRO_VERSION="${VERSION}" METROHACK_SITE=L"${METROHACK_SITE}")
target_include_directories(MetroHack-Installer PRIVATE ..)
if (MSVC)
    target_compile_options(MetroHack-Installer PRIVATE /utf-8)
endif()
target_link_libraries(MetroHack-Installer PRIVATE user32 gdi32 gdiplus shell32 ole32 advapi32 dwmapi winhttp bcrypt)
