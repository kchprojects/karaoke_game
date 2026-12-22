add_library(karaoke_warnings INTERFACE)

target_compile_options(karaoke_warnings INTERFACE
    -Wall
    -Wextra
    -Wpedantic
    -Wshadow
    -Wconversion
    -Wsign-conversion
    -Wnon-virtual-dtor
    -Wold-style-cast
    -Woverloaded-virtual
)

if(KARAOKE_WARNINGS_AS_ERRORS)
    target_compile_options(karaoke_warnings INTERFACE -Werror)
endif()