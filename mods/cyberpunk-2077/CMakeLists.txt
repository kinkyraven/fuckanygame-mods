cmake_minimum_required(VERSION 3.24)

set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS mod.json)
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/mod.json" MOD_JSON)
string(JSON MOD_VERSION GET "${MOD_JSON}" version)
project(SexModsCyberpunk VERSION ${MOD_VERSION} LANGUAGES CXX)

option(SEXMODS_BUILD_PLUGIN "Build SexMods.dll" ON)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

set(FAG_SDK "${CMAKE_CURRENT_SOURCE_DIR}/../../sdk/cpp")
add_library(sexmods_rules STATIC src/Rules.cpp)
target_include_directories(sexmods_rules PUBLIC src)
if(MSVC)
    target_compile_options(sexmods_rules PRIVATE /W4 /WX /utf-8)
endif()

enable_testing()
add_executable(rules_test tests/rules_test.cpp)
target_link_libraries(rules_test PRIVATE sexmods_rules)
target_include_directories(rules_test PRIVATE "${FAG_SDK}")
target_compile_definitions(rules_test PRIVATE GOLDEN_LINES="${CMAKE_CURRENT_SOURCE_DIR}/tests/golden.txt")
add_test(NAME cyberpunk_rules COMMAND rules_test)

if(SEXMODS_BUILD_PLUGIN)
    include(FetchContent)
    set(RED4EXT_HEADER_ONLY ON CACHE BOOL "" FORCE)
    FetchContent_Declare(RED4extSDK
        GIT_REPOSITORY https://github.com/wopss/RED4ext.SDK.git
        GIT_TAG ad7277714ad30d6885d7050c5ba24fa0102f6920
        GIT_SUBMODULES ""
        EXCLUDE_FROM_ALL)
    FetchContent_Declare(RedLib
        GIT_REPOSITORY https://github.com/psiberx/cp2077-red-lib.git
        GIT_TAG 6822105d15d1b8bd1e6aae5e57827835e585cfe8
        GIT_SUBMODULES ""
        EXCLUDE_FROM_ALL)
    FetchContent_MakeAvailable(RED4extSDK RedLib)

    add_library(SexMods SHARED src/Main.cpp src/Natives.cpp)
    target_include_directories(SexMods PRIVATE "${FAG_SDK}")
    target_link_libraries(SexMods PRIVATE sexmods_rules RED4ext::SDK RedLib ws2_32)
    target_compile_definitions(SexMods PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN
        SEXMODS_VERSION_MAJOR=${PROJECT_VERSION_MAJOR}
        SEXMODS_VERSION_MINOR=${PROJECT_VERSION_MINOR}
        SEXMODS_VERSION_PATCH=${PROJECT_VERSION_PATCH})
    if(MSVC)
        target_compile_options(SexMods PRIVATE /W4 /utf-8)
    endif()

    # Exercise the real entry point with inert bridge and RTTI callbacks.
    add_executable(load_test src/Main.cpp tests/load_test.cpp)
    target_include_directories(load_test PRIVATE tests/stubs src "${FAG_SDK}")
    target_link_libraries(load_test PRIVATE RED4ext::SDK)
    target_compile_definitions(load_test PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN
        SEXMODS_VERSION_MAJOR=${PROJECT_VERSION_MAJOR}
        SEXMODS_VERSION_MINOR=${PROJECT_VERSION_MINOR}
        SEXMODS_VERSION_PATCH=${PROJECT_VERSION_PATCH})
    file(COPY scripts DESTINATION "${CMAKE_CURRENT_BINARY_DIR}")
    add_test(NAME cyberpunk_load COMMAND load_test)
endif()
