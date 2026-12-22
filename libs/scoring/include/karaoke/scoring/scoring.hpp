#pragma once

#include "karaoke/core/pitch.hpp"
#include "karaoke/core/reference_track.hpp"

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace karaoke::scoring {

struct ScoringConfig {
	float tolerance_cents{100.0F};
	float confidence_threshold{0.45F};
	float presence_weight{0.8F};
	float onset_weight{0.2F};
	double onset_full_seconds{0.150};
	double onset_zero_seconds{0.400};
};

struct ScoreEvent {
	std::size_t note_index{};
	core::Note note{0.0, 0.0, core::Pitch{0.0F}};
	float score_percent{};
	float presence_fraction{};
	float onset_fraction{};
};

class IScoringStrategy {
public:
	virtual ~IScoringStrategy() = default;
	virtual void load_reference(core::ReferenceTrack reference) = 0;
	virtual void consume(const core::PitchFrame& frame) = 0;
	virtual void advance_to(double song_time_seconds) = 0;
	virtual void reset() noexcept = 0;
	[[nodiscard]] virtual double running_score_percent() const noexcept = 0;
	[[nodiscard]] virtual std::span<const ScoreEvent> score_events() const noexcept = 0;
};

class DefaultScoringStrategy final : public IScoringStrategy {
public:
	explicit DefaultScoringStrategy(ScoringConfig config = {});

	void load_reference(core::ReferenceTrack reference) override;
	void consume(const core::PitchFrame& frame) override;
	void advance_to(double song_time_seconds) override;
	void reset() noexcept override;
	void break_frame_continuity() noexcept;
	[[nodiscard]] double running_score_percent() const noexcept override;
	[[nodiscard]] std::span<const ScoreEvent> score_events() const noexcept override;

	[[nodiscard]] const ScoringConfig& config() const noexcept { return config_; }
	void set_config(ScoringConfig config);
	[[nodiscard]] std::span<const core::Note> reference_notes() const noexcept;
	[[nodiscard]] std::optional<float> progress_for_note(std::size_t index) const noexcept;

private:
	struct NoteState {
		double in_tune_seconds{};
		double accounted_until{};
		std::optional<double> first_in_tune_seconds;
		bool finished{};
	};

	[[nodiscard]] bool is_in_tune(const core::PitchFrame& frame,
								  const core::Note& note) const noexcept;
	void accumulate_interval(double start, double end, const core::PitchFrame& frame);
	void finish_due_notes(double song_time_seconds);
	void finish_note(std::size_t index);
	void validate_config() const;

	ScoringConfig config_;
	core::ReferenceTrack reference_;
	std::vector<NoteState> states_;
	std::vector<ScoreEvent> events_;
	std::optional<core::PitchFrame> previous_frame_;
	double latest_frame_time_{-1.0};
	double running_weighted_score_{};
	double finished_duration_{};
};

[[nodiscard]] std::vector<core::Note> segment_contour(
	std::span<const core::PitchFrame> contour, double silence_split_seconds = 0.100,
	double pitch_change_semitones = 0.8, double pitch_change_hold_seconds = 0.060,
	double minimum_note_seconds = 0.100);

[[nodiscard]] core::ReferenceTrack make_c_major_scale();
[[nodiscard]] core::ReferenceTrack make_short_melody();

[[nodiscard]] std::string_view module_name() noexcept;

} // namespace karaoke::scoring