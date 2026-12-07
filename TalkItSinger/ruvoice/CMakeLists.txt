# ruvoice: Russian text to SoftVoice phonemes, a C++ port of TiSpeech.Russian
# without JUCE (docs/ARCHITECTURE.md, D3). Its data files are embedded.
set(RUVOICE_RESOURCES "${CMAKE_CURRENT_SOURCE_DIR}/../../TiSpeech.Russian/Resources")
set(RUVOICE_GENERATED "${CMAKE_CURRENT_BINARY_DIR}/RuVoiceResources.cpp")
set(RUVOICE_DATA
    "${RUVOICE_RESOURCES}/ru_stress.dict"
    "${RUVOICE_RESOURCES}/ru_suffixes.dict"
    "${RUVOICE_RESOURCES}/ru_nouns.dict"
    "${RUVOICE_RESOURCES}/ru_homographs.dict"
    "${RUVOICE_RESOURCES}/ru_stress_seed.txt")
add_custom_command(OUTPUT "${RUVOICE_GENERATED}"
    COMMAND "${CMAKE_COMMAND}" "-DRES_DIR=${RUVOICE_RESOURCES}" "-DOUT=${RUVOICE_GENERATED}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/EmbedResources.cmake"
    DEPENDS ${RUVOICE_DATA} "${CMAKE_CURRENT_SOURCE_DIR}/EmbedResources.cmake"
    COMMENT "Embedding the Russian dictionaries")

find_package(ZLIB REQUIRED)

add_library(ruvoice STATIC
    src/Text.cpp
    src/Dictionaries.cpp
    src/Grammar.cpp
    src/Phonetics.cpp
    src/FrontEnd.cpp
    "${RUVOICE_GENERATED}")
target_include_directories(ruvoice PUBLIC include PRIVATE src)
target_link_libraries(ruvoice PRIVATE ZLIB::ZLIB)
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(ruvoice PRIVATE -Wall -Wextra -Wshadow)
endif()
