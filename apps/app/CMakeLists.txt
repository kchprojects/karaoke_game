add_executable(karaoke_game main.cpp)
target_link_libraries(karaoke_game PRIVATE
    karaoke::ui_widgets
    karaoke::session
    karaoke::analysis_client
    karaoke::audio
    karaoke::scoring
    karaoke::library
    karaoke::ingest
    karaoke::core
    karaoke_warnings
)