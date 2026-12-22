add_karaoke_module(scoring)
target_link_libraries(karaoke_scoring PUBLIC karaoke::core)
target_sources(karaoke_scoring PRIVATE
	${CMAKE_CURRENT_SOURCE_DIR}/src/midi_loader.cpp
)