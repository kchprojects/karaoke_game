add_karaoke_module(analysis_client)
target_link_libraries(karaoke_analysis_client
    PUBLIC karaoke::core
    PRIVATE karaoke::library karaoke::ingest karaoke::analysis_core
)