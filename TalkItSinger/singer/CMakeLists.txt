# singer: the singing model, without JUCE (docs/ARCHITECTURE.md, section 3):
# phoneme names, lyrics to syllables, syllable rendering, one voice, Russian
# lyrics through ruvoice.
add_library(singer STATIC
    src/Phonemes.cpp
    src/Lyrics.cpp
    src/SyllableRenderer.cpp
    src/Voice.cpp
    src/RussianText.cpp)
target_include_directories(singer PUBLIC include)
target_link_libraries(singer PUBLIC tispeech_static ruvoice)
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(singer PRIVATE -Wall -Wextra -Wshadow -Wconversion -Wno-sign-conversion)
endif()
