cmake_minimum_required(VERSION 3.22)

project(karaoke_game VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(KARAOKE_BUILD_TESTS "Build the karaoke_game test suite" ON)
option(KARAOKE_WARNINGS_AS_ERRORS "Treat project compiler warnings as errors" ON)
set(KARAOKE_SANITIZER "" CACHE STRING "Optional sanitizer: address-undefined or thread")
set_property(CACHE KARAOKE_SANITIZER PROPERTY STRINGS "" address-undefined thread)

if(KARAOKE_SANITIZER STREQUAL "address-undefined")
    add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address,undefined)
elseif(KARAOKE_SANITIZER STREQUAL "thread")
    add_compile_options(-fsanitize=thread -fno-omit-frame-pointer)
    add_link_options(-fsanitize=thread)
elseif(NOT KARAOKE_SANITIZER STREQUAL "")
    message(FATAL_ERROR "Unsupported KARAOKE_SANITIZER='${KARAOKE_SANITIZER}'")
endif()

include(cmake/CompilerWarnings.cmake)
include(cmake/ThirdParty.cmake)

function(add_karaoke_module module_name)
    add_library(karaoke_${module_name} STATIC src/${module_name}.cpp)
    add_library(karaoke::${module_name} ALIAS karaoke_${module_name})
    target_include_directories(karaoke_${module_name} PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    )
    target_link_libraries(karaoke_${module_name} PRIVATE karaoke_warnings)
endfunction()

add_subdirectory(external/Catch2)
foreach(catch_target IN ITEMS Catch2 Catch2WithMain)
    if(TARGET ${catch_target})
        get_target_property(catch_includes ${catch_target} INTERFACE_INCLUDE_DIRECTORIES)
        if(catch_includes)
            set_property(TARGET ${catch_target} PROPERTY
                INTERFACE_SYSTEM_INCLUDE_DIRECTORIES "${catch_includes}")
        endif()
    endif()
endforeach()

add_subdirectory(libs/core)
add_subdirectory(libs/ingest)
add_subdirectory(libs/library)
add_subdirectory(libs/audio)
add_subdirectory(libs/scoring)
add_subdirectory(libs/analysis_core)
add_subdirectory(libs/analysis_client)
add_subdirectory(libs/session)
add_subdirectory(libs/ui_widgets)

add_subdirectory(apps/app)
add_subdirectory(apps/separator_worker)
add_subdirectory(apps/analysis_cli)

if(KARAOKE_BUILD_TESTS)
    include(CTest)
    add_subdirectory(tests)
endif()