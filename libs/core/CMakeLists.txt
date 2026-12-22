configure_file(
    ${CMAKE_CURRENT_SOURCE_DIR}/version.hpp.in
    ${CMAKE_CURRENT_BINARY_DIR}/generated/karaoke/core/version.hpp
    @ONLY
)

add_library(karaoke_core STATIC
    src/core.cpp
    src/pitch.cpp
    src/yin_detector.cpp
    src/logging.cpp
)
add_library(karaoke::core ALIAS karaoke_core)
target_include_directories(karaoke_core PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}/generated>
)
target_link_libraries(karaoke_core PRIVATE karaoke_warnings spdlog::spdlog)