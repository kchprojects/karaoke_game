#include "karaoke/scoring/scoring.hpp"

#include <array>
#include <cmath>
#include <stdexcept>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

namespace {

using karaoke::core::Note;
using karaoke::core::Pitch;
using karaoke::core::PitchFrame;
using karaoke::core::ReferenceTrack;
using karaoke::scoring::DefaultScoringStrategy;

[[nodiscard]] ReferenceTrack one_note(const float midi = 69.0F, const double duration = 1.0) {
    return ReferenceTrack{"test", {Note{0.0, duration, Pitch{midi}}}};
}

void feed_full_note(DefaultScoringStrategy& scorer, const float midi, const float confidence = 1.0F) {
    scorer.consume(PitchFrame{0.0, Pitch{midi}, confidence});
    scorer.consume(PitchFrame{0.25, Pitch{midi}, confidence});
    scorer.consume(PitchFrame{0.50, Pitch{midi}, confidence});
    scorer.consume(PitchFrame{0.75, Pitch{midi}, confidence});
    scorer.consume(PitchFrame{1.0, Pitch{midi}, confidence});
    scorer.advance_to(1.0);
}

} // namespace

TEST_CASE("Scoring is octave invariant and rejects out-of-tolerance pitches") {
    DefaultScoringStrategy scorer;
    scorer.load_reference(one_note());
    feed_full_note(scorer, 81.0F);
    REQUIRE(scorer.score_events().size() == 1);
    CHECK(scorer.score_events()[0].score_percent == Catch::Approx(100.0F));

    scorer.load_reference(one_note());
    feed_full_note(scorer, 71.0F);
    CHECK(scorer.score_events()[0].presence_fraction == Catch::Approx(0.0F));
    CHECK(scorer.score_events()[0].score_percent == Catch::Approx(0.0F));
}

TEST_CASE("Exact pitch scores fully and advance accounts the last held frame") {
    DefaultScoringStrategy scorer;
    scorer.load_reference(one_note());
    scorer.consume(PitchFrame{0.0, Pitch{69.0F}, 1.0F});
    scorer.consume(PitchFrame{0.25, Pitch{69.0F}, 1.0F});
    scorer.consume(PitchFrame{0.5, Pitch{69.0F}, 1.0F});
    scorer.advance_to(1.0);
    REQUIRE(scorer.score_events().size() == 1);
    CHECK(scorer.score_events()[0].presence_fraction == Catch::Approx(1.0F));
    CHECK(scorer.score_events()[0].score_percent == Catch::Approx(100.0F));
}

TEST_CASE("Scoring gates unvoiced and low confidence frames and ignores silence") {
    DefaultScoringStrategy scorer;
    scorer.load_reference(ReferenceTrack{"test", {Note{0.5, 0.5, Pitch{69.0F}}}});
    scorer.consume(PitchFrame::unvoiced(0.0));
    scorer.consume(PitchFrame{0.25, Pitch{69.0F}, 0.2F});
    scorer.consume(PitchFrame::unvoiced(0.5));
    scorer.consume(PitchFrame{0.75, Pitch{72.0F}, 1.0F});
    scorer.advance_to(1.0);
    REQUIRE(scorer.score_events().size() == 1);
    CHECK(scorer.score_events()[0].score_percent == Catch::Approx(0.0F));
}

TEST_CASE("Onset bonus is tolerant and late onset loses bonus") {
    DefaultScoringStrategy scorer;
    scorer.load_reference(one_note());
    scorer.consume(PitchFrame::unvoiced(0.0));
    scorer.consume(PitchFrame{0.1, Pitch{69.0F}, 1.0F});
    scorer.consume(PitchFrame{0.35, Pitch{69.0F}, 1.0F});
    scorer.consume(PitchFrame{0.6, Pitch{69.0F}, 1.0F});
    scorer.consume(PitchFrame{0.85, Pitch{69.0F}, 1.0F});
    scorer.consume(PitchFrame{1.0, Pitch{69.0F}, 1.0F});
    scorer.advance_to(1.0);
    REQUIRE(scorer.score_events().size() == 1);
    CHECK(scorer.score_events()[0].onset_fraction == Catch::Approx(1.0F));
    CHECK(scorer.score_events()[0].score_percent > 80.0F);

    scorer.load_reference(one_note());
    scorer.consume(PitchFrame::unvoiced(0.0));
    scorer.consume(PitchFrame{0.5, Pitch{69.0F}, 1.0F});
    scorer.consume(PitchFrame{0.75, Pitch{69.0F}, 1.0F});
    scorer.consume(PitchFrame{1.0, Pitch{69.0F}, 1.0F});
    scorer.advance_to(1.0);
    REQUIRE(scorer.score_events().size() == 1);
    CHECK(scorer.score_events()[0].onset_fraction == Catch::Approx(0.0F));

    scorer.load_reference(one_note());
    scorer.consume(PitchFrame{-0.1, Pitch{69.0F}, 1.0F});
    scorer.consume(PitchFrame{0.25, Pitch{69.0F}, 1.0F});
    scorer.consume(PitchFrame{0.5, Pitch{69.0F}, 1.0F});
    scorer.consume(PitchFrame{0.75, Pitch{69.0F}, 1.0F});
    scorer.advance_to(1.0);
    REQUIRE(scorer.score_events().size() == 1);
    CHECK(scorer.score_events()[0].onset_fraction == Catch::Approx(1.0F));

    scorer.load_reference(one_note());
    scorer.consume(PitchFrame{-0.5, Pitch{69.0F}, 1.0F});
    scorer.consume(PitchFrame{0.0, Pitch{69.0F}, 1.0F});
    scorer.consume(PitchFrame{0.5, Pitch{69.0F}, 1.0F});
    scorer.advance_to(1.0);
    REQUIRE(scorer.score_events().size() == 1);
    CHECK(scorer.score_events()[0].onset_fraction == Catch::Approx(0.0F));
}

TEST_CASE("Finished-note score is duration weighted and rewind frames cannot rescore") {
    DefaultScoringStrategy scorer;
    scorer.load_reference(ReferenceTrack{"weighted", {
        Note{0.0, 0.5, Pitch{69.0F}}, Note{0.5, 1.5, Pitch{72.0F}}}});
    scorer.consume(PitchFrame{0.0, Pitch{69.0F}, 1.0F});
    scorer.consume(PitchFrame{0.25, Pitch{69.0F}, 1.0F});
    scorer.advance_to(0.5);
    REQUIRE(scorer.score_events().size() == 1);
    const double first_score = scorer.running_score_percent();
    scorer.consume(PitchFrame{0.2, Pitch{72.0F}, 1.0F});
    CHECK(scorer.score_events().size() == 1);
    CHECK(scorer.running_score_percent() == Catch::Approx(first_score));
    scorer.reset();
    CHECK(scorer.score_events().empty());
    CHECK(scorer.running_score_percent() == Catch::Approx(0.0));
}

TEST_CASE("Running total is duration weighted and reference silence has no penalty") {
    DefaultScoringStrategy scorer;
    scorer.load_reference(ReferenceTrack{"weighted", {
        Note{0.0, 1.0, Pitch{69.0F}}, Note{2.0, 2.0, Pitch{72.0F}}}});
    scorer.consume(PitchFrame{0.0, Pitch{69.0F}, 1.0F});
    scorer.consume(PitchFrame{0.5, Pitch{69.0F}, 1.0F});
    scorer.consume(PitchFrame{1.0, Pitch{69.0F}, 1.0F});
    scorer.consume(PitchFrame{1.5, Pitch{69.0F}, 1.0F}); // singing in reference silence is ignored
    scorer.consume(PitchFrame::unvoiced(2.0));
    scorer.consume(PitchFrame::unvoiced(3.0));
    scorer.advance_to(4.0);
    REQUIRE(scorer.score_events().size() == 2);
    CHECK(scorer.score_events()[0].score_percent == Catch::Approx(100.0F));
    CHECK(scorer.score_events()[1].score_percent == Catch::Approx(0.0F));
    CHECK(scorer.running_score_percent() == Catch::Approx(100.0 / 3.0));
}

TEST_CASE("Scoring validates configuration and ordered reference notes") {
    DefaultScoringStrategy scorer;
    auto invalid_config = scorer.config();
    invalid_config.tolerance_cents = -1.0F;
    CHECK_THROWS_AS(scorer.set_config(invalid_config), std::invalid_argument);
    CHECK_THROWS_AS(scorer.load_reference(ReferenceTrack{"bad", {
        Note{0.5, 1.0, Pitch{60.0F}}, Note{0.0, 1.0, Pitch{62.0F}}}}), std::invalid_argument);
}

TEST_CASE("Built-in references are ordered and segmentation splits held pitch changes") {
    const auto scale = karaoke::scoring::make_c_major_scale();
    REQUIRE(scale.notes.size() == 8);
    CHECK(scale.notes.front().pitch.midi() == Catch::Approx(60.0F));
    const std::array contour{
        PitchFrame{0.00, Pitch{60.0F}, 0.9F}, PitchFrame{0.02, Pitch{60.0F}, 0.9F},
        PitchFrame{0.04, Pitch{60.0F}, 0.9F}, PitchFrame{0.06, Pitch{60.0F}, 0.9F},
        PitchFrame{0.08, Pitch{60.0F}, 0.9F}, PitchFrame{0.10, Pitch{60.0F}, 0.9F},
        PitchFrame{0.12, Pitch{62.0F}, 0.9F}, PitchFrame{0.14, Pitch{62.0F}, 0.9F},
        PitchFrame{0.16, Pitch{62.0F}, 0.9F}, PitchFrame{0.18, Pitch{62.0F}, 0.9F},
        PitchFrame{0.20, Pitch{62.0F}, 0.9F}, PitchFrame{0.22, Pitch{62.0F}, 0.9F},
        PitchFrame{0.24, Pitch{62.0F}, 0.9F}, PitchFrame::unvoiced(0.5)};
    const auto notes = karaoke::scoring::segment_contour(contour);
    REQUIRE(notes.size() == 2);
    CHECK(notes[0].pitch.midi() == Catch::Approx(60.0F));
    CHECK(notes[1].pitch.midi() == Catch::Approx(62.0F));
    CHECK(karaoke::scoring::make_short_melody().notes.size() == 8);
}