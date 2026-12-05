# singer-host-check: a minimal plugin host that loads the built plugin and
# checks one note (HostCheck.cpp). Not part of TalkItSinger_All.
juce_add_console_app(SingerHostCheck
    PRODUCT_NAME "singer-host-check"
    PLUGINHOST_AU TRUE)

target_sources(SingerHostCheck PRIVATE HostCheck.cpp)

target_compile_definitions(SingerHostCheck PRIVATE
    JUCE_PLUGINHOST_VST3=1
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0)

target_link_libraries(SingerHostCheck
    PRIVATE
        juce::juce_audio_processors
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)
