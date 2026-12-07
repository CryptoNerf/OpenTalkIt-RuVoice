juce_add_plugin(TalkItSinger
    PRODUCT_NAME "TalkIt Singer"
    COMPANY_NAME "OpenTalkIt RuVoice"
    BUNDLE_ID io.github.cryptonerf.talkitsinger
    PLUGIN_MANUFACTURER_CODE Otrv
    PLUGIN_CODE Tksg
    FORMATS AU VST3 Standalone
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
    VST3_CATEGORIES Instrument Synth
    # Installs into ~/Library/Audio/Plug-Ins after each build, for testing in a DAW.
    COPY_PLUGIN_AFTER_BUILD TRUE)

target_sources(TalkItSinger PRIVATE
    PluginProcessor.cpp
    PluginEditor.cpp
    Y2kLook.cpp)

target_compile_definitions(TalkItSinger PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(TalkItSinger
    PRIVATE
        singer
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)
