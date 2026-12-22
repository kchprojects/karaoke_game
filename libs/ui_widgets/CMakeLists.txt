add_karaoke_module(ui_widgets)
target_link_libraries(karaoke_ui_widgets PUBLIC karaoke::core)
target_sources(karaoke_ui_widgets PRIVATE
	${CMAKE_CURRENT_SOURCE_DIR}/src/widget_registry.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/log_widget.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/synthetic_tone_widget.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/audio_widgets.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/pitch_detector_widget.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/pitch_lane_widget.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/scoring_widgets.cpp
)
target_link_libraries(karaoke_ui_widgets PUBLIC karaoke_imgui karaoke_implot)