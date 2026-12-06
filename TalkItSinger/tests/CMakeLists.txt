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

# singer-tests: the singing model without JUCE (SingerTests.cpp). ctest runs it.
add_executable(SingerTests SingerTests.cpp)
set_target_properties(SingerTests PROPERTIES OUTPUT_NAME singer-tests)
target_link_libraries(SingerTests PRIVATE singer)
add_test(NAME singer COMMAND SingerTests)

# singer-demo: sings a melody to a WAV file without a DAW (SingerDemo.cpp).
add_executable(SingerDemo SingerDemo.cpp)
set_target_properties(SingerDemo PROPERTIES OUTPUT_NAME singer-demo)
target_link_libraries(SingerDemo PRIVATE singer)
