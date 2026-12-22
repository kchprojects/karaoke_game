add_executable(karaoke_scoring_tests scoring_test.cpp midi_loader_test.cpp)
target_link_libraries(karaoke_scoring_tests PRIVATE
    karaoke::scoring
    Catch2::Catch2WithMain
    karaoke_warnings
)
include(Catch)
catch_discover_tests(karaoke_scoring_tests)