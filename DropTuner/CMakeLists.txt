cmake_minimum_required(VERSION 3.22)
project(DropTuner VERSION 0.1.0)
set(CMAKE_CXX_STANDARD 17)
include(FetchContent)
FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.4 GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)
juce_add_plugin(DropTuner PLUGIN_MANUFACTURER_CODE Drpt PLUGIN_CODE Dtn1
    FORMATS VST3 PRODUCT_NAME "Drop Tuner")
target_sources(DropTuner PRIVATE Source/Plugin.cpp)
target_compile_definitions(DropTuner PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(DropTuner PRIVATE juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags)
