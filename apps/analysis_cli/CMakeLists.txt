add_executable(analysis_cli main.cpp)
target_link_libraries(analysis_cli PRIVATE
    karaoke::analysis_client
    karaoke::analysis_core
    karaoke_warnings
)