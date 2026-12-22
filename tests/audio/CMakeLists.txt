add_executable(karaoke_audio_tests audio_test.cpp)
target_link_libraries(karaoke_audio_tests PRIVATE
    karaoke::audio
    Catch2::Catch2WithMain
    karaoke_warnings
)
include(Catch)
catch_discover_tests(karaoke_audio_tests)