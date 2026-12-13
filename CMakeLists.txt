cmake_minimum_required(VERSION 3.22)
project(CityPop VERSION 1.0.0)
set(CMAKE_CXX_STANDARD 17)
include(FetchContent)
FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.4 GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)
juce_add_plugin(CityPop PRODUCT_NAME "CityPop" COMPANY_NAME "Casa"
    PLUGIN_MANUFACTURER_CODE Casa PLUGIN_CODE Ctpp FORMATS VST3
    IS_SYNTH TRUE NEEDS_MIDI_INPUT TRUE)
target_sources(CityPop PRIVATE CityPop.cpp)
target_compile_definitions(CityPop PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(CityPop PRIVATE juce::juce_audio_utils PUBLIC juce::juce_recommended_config_flags)
