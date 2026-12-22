add_karaoke_module(audio)
target_link_libraries(karaoke_audio PUBLIC karaoke::core)
target_sources(karaoke_audio PRIVATE
	${CMAKE_CURRENT_SOURCE_DIR}/src/audio_processor.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/audio_engine.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/pitch_tracker.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/miniaudio_impl.cpp
)
target_include_directories(karaoke_audio SYSTEM PRIVATE ${CMAKE_SOURCE_DIR}/external/miniaudio)
set_source_files_properties(${CMAKE_CURRENT_SOURCE_DIR}/src/miniaudio_impl.cpp
	PROPERTIES COMPILE_OPTIONS "-w")