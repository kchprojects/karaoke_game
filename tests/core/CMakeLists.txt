add_executable(karaoke_core_smoke_test smoke_test.cpp)
target_link_libraries(karaoke_core_smoke_test PRIVATE
    karaoke::core
    Catch2::Catch2WithMain
    karaoke_warnings
)

include(Catch)
catch_discover_tests(karaoke_core_smoke_test)

add_executable(karaoke_core_tests core_test.cpp)
target_link_libraries(karaoke_core_tests PRIVATE
    karaoke::core
    Catch2::Catch2WithMain
    karaoke_warnings
)
include(Catch)
catch_discover_tests(karaoke_core_tests)