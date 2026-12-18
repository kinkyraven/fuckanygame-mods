cmake_minimum_required(VERSION 3.24)

# mod.json holds the one version number.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS mod.json)
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/mod.json" MOD_JSON)
string(JSON MOD_VERSION GET "${MOD_JSON}" version)

project(SexMods VERSION ${MOD_VERSION} LANGUAGES CXX)

# OFF builds only the tests, which need neither vcpkg nor CommonLibSSE-NG.
option(SEXMODS_BUILD_PLUGIN "Build SexMods.dll" ON)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Static CRT, so players need no VC++ redistributable. Matches the x64-windows-static triplet.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

set(FAG_SDK "${CMAKE_CURRENT_SOURCE_DIR}/../../sdk/cpp")

add_library(sexmods_rules STATIC src/Rules.cpp)
target_include_directories(sexmods_rules PUBLIC src)

enable_testing()

add_executable(rules_test tests/rules_test.cpp)
target_include_directories(rules_test PRIVATE "${FAG_SDK}")
target_link_libraries(rules_test PRIVATE sexmods_rules ws2_32)
target_compile_definitions(rules_test PRIVATE
    GOLDEN_LINES="${CMAKE_CURRENT_SOURCE_DIR}/tests/golden-lines.txt")
add_test(NAME rules COMMAND rules_test)

add_executable(optional_events_test tests/optional_events_test.cpp)
target_include_directories(optional_events_test PRIVATE src "${FAG_SDK}")
add_test(NAME optional_events COMMAND optional_events_test)

# The sender also has to build as C++20, which the Cyberpunk mod uses.
add_executable(fag_stim_test "${FAG_SDK}/tests/fag_stim_test.cpp")
set_target_properties(fag_stim_test PROPERTIES CXX_STANDARD 20)
target_include_directories(fag_stim_test PRIVATE "${FAG_SDK}")
target_link_libraries(fag_stim_test PRIVATE ws2_32)
add_test(NAME fag_stim COMMAND fag_stim_test)

if(SEXMODS_BUILD_PLUGIN)
    include(FetchContent)

    set(ENABLE_SKYRIM_SE ON CACHE BOOL "" FORCE)
    set(ENABLE_SKYRIM_AE ON CACHE BOOL "" FORCE)
    set(ENABLE_SKYRIM_VR OFF CACHE BOOL "" FORCE)
    set(BUILD_TESTS OFF CACHE BOOL "" FORCE)
    # Patch safety only checks trampoline writes, and this plugin writes one vtable entry.
    set(SKSE_SUPPORT_PATCH_SAFETY OFF CACHE BOOL "" FORCE)
    set(COMMONLIB_ENABLE_IPO OFF CACHE BOOL "" FORCE)

    # v12.0.0. Fetched, not a submodule, so this repo needs no .gitmodules.
    # Its openvr submodule is only for VR, so it is skipped.
    FetchContent_Declare(CommonLibSSE
        GIT_REPOSITORY https://github.com/alandtse/CommonLibSSE-NG.git
        GIT_TAG a66dd5516dc55634856e5f779750455e2f9e8794
        GIT_SUBMODULES ""
        EXCLUDE_FROM_ALL)
    FetchContent_MakeAvailable(CommonLibSSE)
    include("${commonlibsse_SOURCE_DIR}/cmake/CommonLibSSE.cmake")

    add_commonlibsse_plugin(SexMods
        AUTHOR "KinkyRaven"
        USE_ADDRESS_LIBRARY
        SOURCES src/Plugin.cpp src/Sender.cpp src/OptionalMods.cpp)
    target_precompile_headers(SexMods PRIVATE src/PCH.h)
    # Sender.cpp is Winsock only, so it stays clear of CommonLib's headers.
    set_source_files_properties(src/Sender.cpp PROPERTIES SKIP_PRECOMPILE_HEADERS ON)
    target_include_directories(SexMods PRIVATE "${FAG_SDK}")
    target_link_libraries(SexMods PRIVATE sexmods_rules ws2_32)
endif()
