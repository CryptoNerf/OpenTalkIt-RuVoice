# tispeech_static: the TalkIt_OSS engine with its C API, as a static library
# linked into the plugin, so the plugin is one file with no libtispeech beside
# it. It mirrors TalkIt_OSS's tispeech_shared target without editing that
# project: the same source (capi.c), the same internal libraries, the same
# language definitions, with the bundled extracted speech data.

set(TALKIT_OSS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../TalkIt_OSS")

set(TISPEECH_USE_EXTRACTED_DATA ON CACHE BOOL "" FORCE)
set(TISPEECH_VERIFY_ORIGINAL OFF CACHE BOOL "" FORCE)
foreach(dll TISPEECH_BASE_DLL TISPEECH_ENG_DLL TISPEECH_SPAN_DLL)
    set(${dll} "" CACHE FILEPATH "" FORCE)
endforeach()

# EXCLUDE_FROM_ALL: only what tispeech_static needs gets built, not the
# engine's own tools and tests.
add_subdirectory("${TALKIT_OSS_DIR}" talkit_oss EXCLUDE_FROM_ALL)

add_library(tispeech_static STATIC "${TALKIT_OSS_DIR}/src/capi.c")
target_include_directories(tispeech_static PUBLIC "${TALKIT_OSS_DIR}/include")
target_link_libraries(tispeech_static PRIVATE tispeech_narrate)

if(TARGET tispeech_lang_eng AND TARGET tispeech_frontend_eng)
    target_link_libraries(tispeech_static PRIVATE tispeech_lang_eng tispeech_frontend_eng)
    target_compile_definitions(tispeech_static PRIVATE TISPEECH_HAVE_ENG=1)
endif()
if(TARGET tispeech_lang_span)
    if(NOT TARGET tispeech_frontend_span)
        target_link_libraries(tispeech_static PRIVATE tispeech_lang_span)
    endif()
    target_compile_definitions(tispeech_static PRIVATE TISPEECH_HAVE_SPAN=1)
endif()
if(TARGET tispeech_synth_eng)
    target_link_libraries(tispeech_static PRIVATE tispeech_synth_eng)
    target_compile_definitions(tispeech_static PRIVATE TISPEECH_HAVE_SYNTH_ENG=1)
endif()
if(TARGET tispeech_frontend_span)
    target_link_libraries(tispeech_static PRIVATE tispeech_frontend_span tispeech_span_desc)
    target_compile_definitions(tispeech_static PRIVATE TISPEECH_HAVE_FRONTEND_SPAN=1)
    if(TARGET tispeech_synth_eng)
        target_compile_definitions(tispeech_static PRIVATE TISPEECH_HAVE_SYNTH_SPAN=1)
    endif()
endif()
