#include "karaoke/scoring/scoring.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <stdexcept>
#include <utility>

namespace karaoke::scoring {

namespace {

[[nodiscard]] float octave_invariant_distance_cents(const core::Pitch lhs,
                                                    const core::Pitch rhs) noexcept {
    float semitones = std::fmod(std::abs(lhs.midi() - rhs.midi()), 12.0F);
    semitones = std::min(semitones, 12.0F - semitones);
    return semitones * 100.0F;
}

[[nodiscard]] float onset_score(const std::optional<double> onset, const core::Note& note,
                                const ScoringConfig& config) noexcept {
    if (!onset) {
        return 0.0F;
    }
    const double offset = std::abs(*onset - note.start_seconds);
    if (offset <= config.onset_full_seconds) {
        return 1.0F;
    }
    if (offset >= config.onset_zero_seconds) {
        return 0.0F;
    }
    return static_cast<float>((config.onset_zero_seconds - offset) /
                              (config.onset_zero_seconds - config.onset_full_seconds));
}

} // namespace

DefaultScoringStrategy::DefaultScoringStrategy(ScoringConfig config) : config_(config) {
    validate_config();
}

void DefaultScoringStrategy::validate_config() const {
    if (!std::isfinite(config_.tolerance_cents) || config_.tolerance_cents < 0.0F ||
        !std::isfinite(config_.confidence_threshold) || config_.confidence_threshold < 0.0F ||
        config_.confidence_threshold > 1.0F || !std::isfinite(config_.presence_weight) ||
        !std::isfinite(config_.onset_weight) || config_.presence_weight < 0.0F ||
        config_.onset_weight < 0.0F || config_.presence_weight + config_.onset_weight <= 0.0F ||
        !std::isfinite(config_.onset_full_seconds) || config_.onset_full_seconds < 0.0 ||
        !std::isfinite(config_.onset_zero_seconds) ||
        config_.onset_zero_seconds <= config_.onset_full_seconds) {
        throw std::invalid_argument("Invalid scoring configuration");
    }
}

void DefaultScoringStrategy::set_config(const ScoringConfig config) {
    const auto previous = config_;
    config_ = config;
    try {
        validate_config();
    } catch (...) {
        config_ = previous;
        throw;
    }
}

void DefaultScoringStrategy::load_reference(core::ReferenceTrack reference) {
    double previous_end = 0.0;
    for (const auto& note : reference.notes) {
        if (!std::isfinite(note.start_seconds) || !std::isfinite(note.duration_seconds) ||
            !std::isfinite(note.pitch.midi()) || note.start_seconds < 0.0 ||
            note.duration_seconds <= 0.0 || !std::isfinite(note.end_seconds()) ||
            note.start_seconds < previous_end) {
            throw std::invalid_argument("Reference notes must be finite, positive, ordered, and non-overlapping");
        }
        previous_end = note.end_seconds();
    }
    reference_ = std::move(reference);
    states_.assign(reference_.notes.size(), NoteState{});
    reset();
}

bool DefaultScoringStrategy::is_in_tune(const core::PitchFrame& frame,
                                        const core::Note& note) const noexcept {
    return frame.pitch.has_value() && frame.confidence >= config_.confidence_threshold &&
           octave_invariant_distance_cents(*frame.pitch, note.pitch) <= config_.tolerance_cents;
}

void DefaultScoringStrategy::accumulate_interval(const double start, const double end,
                                                 const core::PitchFrame& frame) {
    if (!(end > start) || !frame.pitch || frame.confidence < config_.confidence_threshold) {
        return;
    }
    for (std::size_t index = 0; index < reference_.notes.size(); ++index) {
        auto& state = states_[index];
        const auto& note = reference_.notes[index];
        if (state.finished || octave_invariant_distance_cents(*frame.pitch, note.pitch) >
                                  config_.tolerance_cents) {
            continue;
        }
        const double overlap_start = std::max({start, note.start_seconds, state.accounted_until});
        const double overlap_end = std::min(end, note.end_seconds());
        if (overlap_end <= overlap_start) {
            continue;
        }
        state.in_tune_seconds += overlap_end - overlap_start;
        state.accounted_until = overlap_end;
        if (!state.first_in_tune_seconds) {
            state.first_in_tune_seconds = overlap_start;
        }
    }
}

void DefaultScoringStrategy::consume(const core::PitchFrame& frame) {
    if (!std::isfinite(frame.t) || frame.t <= latest_frame_time_) {
        return;
    }
    if (previous_frame_) {
        accumulate_interval(previous_frame_->t, frame.t, *previous_frame_);
    }
    for (std::size_t index = 0; index < reference_.notes.size(); ++index) {
        if (!states_[index].first_in_tune_seconds && is_in_tune(frame, reference_.notes[index]) &&
            frame.t < reference_.notes[index].end_seconds()) {
            states_[index].first_in_tune_seconds = frame.t;
        }
    }
    previous_frame_ = frame;
    latest_frame_time_ = frame.t;
}

void DefaultScoringStrategy::advance_to(const double song_time_seconds) {
    if (std::isfinite(song_time_seconds) && song_time_seconds >= 0.0) {
        if (previous_frame_ && song_time_seconds > previous_frame_->t) {
            accumulate_interval(previous_frame_->t, song_time_seconds, *previous_frame_);
        }
        finish_due_notes(song_time_seconds);
    }
}

void DefaultScoringStrategy::finish_due_notes(const double song_time_seconds) {
    for (std::size_t index = 0; index < reference_.notes.size(); ++index) {
        if (!states_[index].finished && reference_.notes[index].end_seconds() <= song_time_seconds) {
            finish_note(index);
        }
    }
}

void DefaultScoringStrategy::finish_note(const std::size_t index) {
    auto& state = states_[index];
    const auto& note = reference_.notes[index];
    const float presence = static_cast<float>(std::clamp(
        state.in_tune_seconds / note.duration_seconds, 0.0, 1.0));
    const float onset = onset_score(state.first_in_tune_seconds, note, config_);
    const float weight_sum = config_.presence_weight + config_.onset_weight;
    const float score = (presence * config_.presence_weight + onset * config_.onset_weight) /
                        weight_sum;
    events_.push_back(ScoreEvent{index, note, score * 100.0F, presence, onset});
    running_weighted_score_ += static_cast<double>(score) * note.duration_seconds;
    finished_duration_ += note.duration_seconds;
    state.finished = true;
}

void DefaultScoringStrategy::reset() noexcept {
    for (auto& state : states_) {
        state = NoteState{};
    }
    events_.clear();
    previous_frame_.reset();
    latest_frame_time_ = -1.0;
    running_weighted_score_ = 0.0;
    finished_duration_ = 0.0;
}

void DefaultScoringStrategy::break_frame_continuity() noexcept {
    previous_frame_.reset();
}

double DefaultScoringStrategy::running_score_percent() const noexcept {
    return finished_duration_ > 0.0 ? 100.0 * running_weighted_score_ / finished_duration_ : 0.0;
}

std::span<const ScoreEvent> DefaultScoringStrategy::score_events() const noexcept { return events_; }

std::span<const core::Note> DefaultScoringStrategy::reference_notes() const noexcept {
    return reference_.notes;
}

std::optional<float> DefaultScoringStrategy::progress_for_note(const std::size_t index) const noexcept {
    if (index >= states_.size()) {
        return std::nullopt;
    }
    const auto duration = reference_.notes[index].duration_seconds;
    return static_cast<float>(std::clamp(states_[index].in_tune_seconds / duration, 0.0, 1.0));
}

std::vector<core::Note> segment_contour(const std::span<const core::PitchFrame> contour,
                                        const double silence_split_seconds,
                                        const double pitch_change_semitones,
                                        const double pitch_change_hold_seconds,
                                        const double minimum_note_seconds) {
    if (silence_split_seconds < 0.0 || pitch_change_semitones <= 0.0 ||
        pitch_change_hold_seconds < 0.0 || minimum_note_seconds < 0.0) {
        throw std::invalid_argument("Invalid note segmentation configuration");
    }
    std::vector<core::Note> notes;
    if (contour.empty()) {
        return notes;
    }
    double start = -1.0;
    double last_voiced = -1.0;
    double pitch_sum = 0.0;
    std::size_t pitch_count = 0;
    double candidate_start = -1.0;
    double candidate_sum = 0.0;
    std::size_t candidate_count = 0;

    const auto emit = [&](const double end, const double sum, const std::size_t count) {
        if (start >= 0.0 && count > 0U && end - start >= minimum_note_seconds) {
            notes.push_back(core::Note{start, end - start,
                                       core::Pitch{static_cast<float>(sum / static_cast<double>(count))}});
        }
    };
    const auto reset_note = [&] {
        start = -1.0;
        last_voiced = -1.0;
        pitch_sum = 0.0;
        pitch_count = 0;
        candidate_start = -1.0;
        candidate_sum = 0.0;
        candidate_count = 0;
    };

    for (const auto& frame : contour) {
        if (!std::isfinite(frame.t)) {
            continue;
        }
        if (!frame.pitch || frame.confidence < 0.45F) {
            if (start >= 0.0 && last_voiced >= 0.0 && frame.t - last_voiced > silence_split_seconds) {
                emit(last_voiced, pitch_sum, pitch_count);
                reset_note();
            }
            continue;
        }
        if (start < 0.0) {
            start = frame.t;
            last_voiced = frame.t;
            pitch_sum = frame.pitch->midi();
            pitch_count = 1;
            continue;
        }
        if (frame.t - last_voiced > silence_split_seconds) {
            emit(last_voiced, pitch_sum, pitch_count);
            reset_note();
            start = frame.t;
            last_voiced = frame.t;
            pitch_sum = frame.pitch->midi();
            pitch_count = 1;
            continue;
        }
        const double current_mean = pitch_sum / static_cast<double>(std::max<std::size_t>(pitch_count, 1U));
        bool split_note = false;
        if (std::abs(static_cast<double>(frame.pitch->midi()) - current_mean) >= pitch_change_semitones) {
            if (candidate_start < 0.0) {
                candidate_start = frame.t;
                candidate_sum = frame.pitch->midi();
                candidate_count = 1;
            } else {
                candidate_sum += frame.pitch->midi();
                ++candidate_count;
            }
            if (frame.t - candidate_start >= pitch_change_hold_seconds) {
                emit(candidate_start, pitch_sum, pitch_count);
                start = candidate_start;
                pitch_sum = candidate_sum;
                pitch_count = candidate_count;
                candidate_start = -1.0;
                candidate_sum = 0.0;
                candidate_count = 0;
                split_note = true;
            }
        } else if (candidate_start >= 0.0) {
            pitch_sum += candidate_sum;
            pitch_count += candidate_count;
            candidate_start = -1.0;
            candidate_sum = 0.0;
            candidate_count = 0;
        }
        if (candidate_start < 0.0 && !split_note) {
            pitch_sum += frame.pitch->midi();
            ++pitch_count;
        }
        last_voiced = frame.t;
    }
    if (start >= 0.0) {
        emit(last_voiced, pitch_sum, pitch_count);
    }
    return notes;
}

core::ReferenceTrack make_c_major_scale() {
    constexpr float first_midi = 60.0F;
    constexpr double note_duration = 0.45;
    constexpr double gap = 0.05;
    constexpr int offsets[]{0, 2, 4, 5, 7, 9, 11, 12};
    core::ReferenceTrack track{"C major scale", {}};
    track.notes.reserve(std::size(offsets));
    for (std::size_t index = 0; index < std::size(offsets); ++index) {
        track.notes.push_back(core::Note{static_cast<double>(index) * (note_duration + gap),
                                         note_duration,
                                         core::Pitch{first_midi + static_cast<float>(offsets[index])}});
    }
    return track;
}

core::ReferenceTrack make_short_melody() {
    constexpr int offsets[]{0, 2, 4, 7, 4, 2, 0, -3};
    core::ReferenceTrack track{"Short melody", {}};
    track.notes.reserve(std::size(offsets));
    for (std::size_t index = 0; index < std::size(offsets); ++index) {
        track.notes.push_back(core::Note{static_cast<double>(index) * 0.55, 0.45,
                                         core::Pitch{60.0F + static_cast<float>(offsets[index])}});
    }
    return track;
}

std::string_view module_name() noexcept {
    return "scoring";
}

} // namespace karaoke::scoring