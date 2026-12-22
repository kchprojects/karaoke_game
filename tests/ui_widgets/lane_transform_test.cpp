#include "karaoke/ui_widgets/lane_transform.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

TEST_CASE("Horizontal-time lane places future right and high pitch higher") {
    constexpr karaoke::ui_widgets::LaneRect rect{10.0F, 20.0F, 800.0F, 600.0F};
    const karaoke::core::Pitch c4{60.0F};
    const karaoke::core::Pitch g4{67.0F};
    const auto now = karaoke::ui_widgets::LaneTransform::to_screen(
        10.0, c4, 10.0, rect, 8.0, karaoke::ui_widgets::LaneOrientation::time_horizontal);
    const auto future = karaoke::ui_widgets::LaneTransform::to_screen(
        11.0, c4, 10.0, rect, 8.0, karaoke::ui_widgets::LaneOrientation::time_horizontal);
    const auto high = karaoke::ui_widgets::LaneTransform::to_screen(
        10.0, g4, 10.0, rect, 8.0, karaoke::ui_widgets::LaneOrientation::time_horizontal);
    CHECK(now.x == Catch::Approx(210.0F));
    CHECK(future.x > now.x);
    CHECK(high.y < now.y);
    CHECK(karaoke::ui_widgets::LaneTransform::now_coordinate(
              rect, 0.25, karaoke::ui_widgets::LaneOrientation::time_horizontal) ==
          Catch::Approx(210.0F));
}

TEST_CASE("Vertical-time lane puts future up and low pitch on the left") {
    constexpr karaoke::ui_widgets::LaneRect rect{10.0F, 20.0F, 800.0F, 600.0F};
    const karaoke::core::Pitch c4{60.0F};
    const karaoke::core::Pitch g4{67.0F};
    const auto now = karaoke::ui_widgets::LaneTransform::to_screen(
        10.0, c4, 10.0, rect, 8.0, karaoke::ui_widgets::LaneOrientation::future_vertical);
    const auto future = karaoke::ui_widgets::LaneTransform::to_screen(
        11.0, c4, 10.0, rect, 8.0, karaoke::ui_widgets::LaneOrientation::future_vertical);
    const auto high = karaoke::ui_widgets::LaneTransform::to_screen(
        10.0, g4, 10.0, rect, 8.0, karaoke::ui_widgets::LaneOrientation::future_vertical);
    CHECK(future.y < now.y);
    CHECK(now.y == Catch::Approx(470.0F));
    CHECK(high.x > now.x);
    CHECK(karaoke::ui_widgets::LaneTransform::now_coordinate(
              rect, 0.25, karaoke::ui_widgets::LaneOrientation::future_vertical) ==
          Catch::Approx(470.0F));
}

TEST_CASE("Pitch folding and trail splitting handle octave wraps") {
    const karaoke::core::Pitch c3{48.0F};
    const karaoke::core::Pitch c5{72.0F};
    const karaoke::core::Pitch d5{74.0F};
    const karaoke::core::Pitch b4{71.0F};
    CHECK(karaoke::ui_widgets::LaneTransform::fold_pitch(c3) == Catch::Approx(0.0));
    CHECK(karaoke::ui_widgets::LaneTransform::fold_pitch(c5) == Catch::Approx(0.0));
    CHECK(karaoke::ui_widgets::LaneTransform::fold_pitch(d5) == Catch::Approx(2.0));
    CHECK(karaoke::ui_widgets::LaneTransform::should_split_trail(b4, c5));
    CHECK_FALSE(karaoke::ui_widgets::LaneTransform::should_split_trail(c5, d5));
}

TEST_CASE("Unfolded pitch mode maps five octaves without octave wrapping") {
    constexpr karaoke::ui_widgets::LaneRect rect{10.0F, 20.0F, 800.0F, 600.0F};
    const karaoke::core::Pitch a1{33.0F};
    const karaoke::core::Pitch a4{69.0F};
    const karaoke::core::Pitch a6{93.0F};

    CHECK(karaoke::ui_widgets::LaneTransform::pitch_fraction(a1, false) == Catch::Approx(0.0));
    CHECK(karaoke::ui_widgets::LaneTransform::pitch_fraction(a4, false) == Catch::Approx(0.6));
    CHECK(karaoke::ui_widgets::LaneTransform::pitch_fraction(a6, false) == Catch::Approx(1.0));
    CHECK_FALSE(karaoke::ui_widgets::LaneTransform::should_split_trail(a1, a6, false));

    const auto low_horizontal = karaoke::ui_widgets::LaneTransform::to_screen(
        10.0, a1, 10.0, rect, 8.0,
        karaoke::ui_widgets::LaneOrientation::time_horizontal, 0.25, false);
    const auto high_horizontal = karaoke::ui_widgets::LaneTransform::to_screen(
        10.0, a6, 10.0, rect, 8.0,
        karaoke::ui_widgets::LaneOrientation::time_horizontal, 0.25, false);
    CHECK(low_horizontal.y == Catch::Approx(rect.top + rect.height));
    CHECK(high_horizontal.y == Catch::Approx(rect.top));

    const auto low_vertical = karaoke::ui_widgets::LaneTransform::to_screen(
        10.0, a1, 10.0, rect, 8.0,
        karaoke::ui_widgets::LaneOrientation::future_vertical, 0.25, false);
    const auto high_vertical = karaoke::ui_widgets::LaneTransform::to_screen(
        10.0, a6, 10.0, rect, 8.0,
        karaoke::ui_widgets::LaneOrientation::future_vertical, 0.25, false);
    CHECK(low_vertical.x == Catch::Approx(rect.left));
    CHECK(high_vertical.x == Catch::Approx(rect.left + rect.width));
}

TEST_CASE("Unfolded octave sliders select and position a custom pitch range") {
    const double low_midi = karaoke::ui_widgets::LaneTransform::midi_for_a_octave(2);
    const double high_midi = karaoke::ui_widgets::LaneTransform::midi_for_a_octave(5);
    CHECK(low_midi == Catch::Approx(45.0));
    CHECK(high_midi == Catch::Approx(81.0));
    CHECK(karaoke::ui_widgets::LaneTransform::pitch_fraction(
              karaoke::core::Pitch{45.0F}, false, low_midi, high_midi) == Catch::Approx(0.0));
    CHECK(karaoke::ui_widgets::LaneTransform::pitch_fraction(
              karaoke::core::Pitch{63.0F}, false, low_midi, high_midi) == Catch::Approx(0.5));
    CHECK(karaoke::ui_widgets::LaneTransform::pitch_fraction(
              karaoke::core::Pitch{81.0F}, false, low_midi, high_midi) == Catch::Approx(1.0));
}

TEST_CASE("Confidence gating rejects unvoiced and weak frames") {
    const karaoke::core::PitchFrame voiced{0.5, karaoke::core::Pitch{69.0F}, 0.8F};
    const karaoke::core::PitchFrame weak{0.6, karaoke::core::Pitch{69.0F}, 0.2F};
    const auto unvoiced = karaoke::core::PitchFrame::unvoiced(0.7);
    CHECK(karaoke::ui_widgets::LaneTransform::passes_confidence_gate(voiced, 0.5F));
    CHECK_FALSE(karaoke::ui_widgets::LaneTransform::passes_confidence_gate(weak, 0.5F));
    CHECK_FALSE(karaoke::ui_widgets::LaneTransform::passes_confidence_gate(unvoiced, 0.0F));
}