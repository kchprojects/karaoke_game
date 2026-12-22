add_executable(karaoke_ui_widgets_tests lane_transform_test.cpp)
target_link_libraries(karaoke_ui_widgets_tests PRIVATE
    karaoke::ui_widgets
    Catch2::Catch2WithMain
    karaoke_warnings
)
include(Catch)
catch_discover_tests(karaoke_ui_widgets_tests)