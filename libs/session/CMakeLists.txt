add_karaoke_module(session)
target_link_libraries(karaoke_session
    PUBLIC karaoke::core
    PRIVATE karaoke::audio karaoke::scoring karaoke::library
)