set(SPDLOG_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(SPDLOG_BUILD_EXAMPLE OFF CACHE BOOL "" FORCE)
set(SPDLOG_BUILD_BENCH OFF CACHE BOOL "" FORCE)
set(SPDLOG_BUILD_SHARED OFF CACHE BOOL "" FORCE)
add_subdirectory(external/spdlog EXCLUDE_FROM_ALL)
get_target_property(spdlog_includes spdlog INTERFACE_INCLUDE_DIRECTORIES)
if(spdlog_includes)
    set_property(TARGET spdlog PROPERTY
        INTERFACE_SYSTEM_INCLUDE_DIRECTORIES "${spdlog_includes}")
endif()

set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_WAYLAND OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_X11 ON CACHE BOOL "" FORCE)
add_subdirectory(external/glfw EXCLUDE_FROM_ALL)
get_target_property(glfw_includes glfw INTERFACE_INCLUDE_DIRECTORIES)
if(glfw_includes)
    set_property(TARGET glfw PROPERTY
        INTERFACE_SYSTEM_INCLUDE_DIRECTORIES "${glfw_includes}")
endif()

find_package(OpenGL REQUIRED)
find_package(GLEW REQUIRED)

add_library(karaoke_imgui STATIC
    external/imgui/imgui.cpp
    external/imgui/imgui_draw.cpp
    external/imgui/imgui_tables.cpp
    external/imgui/imgui_widgets.cpp
    external/imgui/backends/imgui_impl_glfw.cpp
    external/imgui/backends/imgui_impl_opengl3.cpp
)
target_include_directories(karaoke_imgui SYSTEM PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/external/imgui
    ${CMAKE_CURRENT_SOURCE_DIR}/external/imgui/backends
)
target_link_libraries(karaoke_imgui PUBLIC glfw OpenGL::GL GLEW::GLEW)

add_library(karaoke_implot STATIC
    external/implot/implot.cpp
    external/implot/implot_items.cpp
)
target_include_directories(karaoke_implot SYSTEM PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/external/implot
)
target_link_libraries(karaoke_implot PUBLIC karaoke_imgui)