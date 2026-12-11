cmake_minimum_required(VERSION 3.20)
project(MeshMorpherMCP CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Static CRT (/MT): the bridge starts on a stock Windows machine with no VC++ runtime installed.
if(MSVC)
    cmake_policy(SET CMP0091 NEW)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

# The version comes from the plugin descriptor, or from version.txt next to this file when the
# bridge is built outside the Mesh Morpher repository.
set(MM_BRIDGE_VERSION "" CACHE STRING "Bridge version string")
if(NOT MM_BRIDGE_VERSION)
    set(MM_UPLUGIN "${CMAKE_CURRENT_SOURCE_DIR}/../../Plugins/MeshMorpherGraph/MeshMorpherGraph.uplugin")
    if(EXISTS "${MM_UPLUGIN}")
        file(READ "${MM_UPLUGIN}" MM_UPLUGIN_TEXT)
        string(REGEX MATCH "\"VersionName\"[ \t]*:[ \t]*\"([^\"]+)\"" MM_VERSION_MATCH "${MM_UPLUGIN_TEXT}")
        set(MM_BRIDGE_VERSION "${CMAKE_MATCH_1}")
    elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/version.txt")
        file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/version.txt" MM_BRIDGE_VERSION LIMIT_COUNT 1)
    endif()
endif()
if(NOT MM_BRIDGE_VERSION)
    set(MM_BRIDGE_VERSION "0.0.0")
endif()
message(STATUS "MeshMorpherMCP version ${MM_BRIDGE_VERSION}")

set(MM_BRIDGE_SOURCES
    src/main.cpp
    src/Util.cpp
    src/Log.cpp
    src/Options.cpp
    src/Discovery.cpp
    src/Sse.cpp
    src/StdioTransport.cpp
    src/Http.cpp
    src/Modern.cpp
    src/AppLink.cpp
    src/Launch.cpp
    src/BridgeTools.cpp
    src/Router.cpp
    src/SelfTest.cpp
)

add_executable(MeshMorpherMCP ${MM_BRIDGE_SOURCES})

# nlohmann/json 3.11.3, the same pin as Tools/Installer. A copy under third_party/ is used when present;
# otherwise the tag is fetched.
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/nlohmann/json.hpp")
    target_include_directories(MeshMorpherMCP PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/third_party")
else()
    include(FetchContent)
    FetchContent_Declare(nlohmann_json
        GIT_REPOSITORY https://github.com/nlohmann/json.git
        GIT_TAG        v3.11.3
        GIT_SHALLOW    TRUE
    )
    FetchContent_MakeAvailable(nlohmann_json)
    target_link_libraries(MeshMorpherMCP PRIVATE nlohmann_json::nlohmann_json)
endif()

target_include_directories(MeshMorpherMCP PRIVATE src)
target_compile_options(MeshMorpherMCP PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/W4 /MP /utf-8 /EHsc /permissive->)
target_compile_definitions(MeshMorpherMCP PRIVATE
    NOMINMAX
    WIN32_LEAN_AND_MEAN
    UNICODE
    _UNICODE
    _WIN32_WINNT=0x0A00
    MM_BRIDGE_VERSION="${MM_BRIDGE_VERSION}"
)
target_link_libraries(MeshMorpherMCP PRIVATE winhttp.lib advapi32.lib shell32.lib)
if(CMAKE_BUILD_TYPE STREQUAL "Release")
    target_compile_options(MeshMorpherMCP PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/O2 /GL>)
    target_link_options(MeshMorpherMCP PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/LTCG>)
endif()

enable_testing()
add_test(NAME selftest COMMAND MeshMorpherMCP --selftest)
