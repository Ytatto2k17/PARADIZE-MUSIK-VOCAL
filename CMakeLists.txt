cmake_minimum_required(VERSION 3.22)
project(ParadizeVocal VERSION 0.1.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
include(FetchContent)
FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.4 GIT_SHALLOW ON)
FetchContent_MakeAvailable(JUCE)
juce_add_plugin(ParadizeVocal
    COMPANY_NAME "Paradize" PRODUCT_NAME "PARADIZE MUSIK VOCAL"
    PLUGIN_MANUFACTURER_CODE Prdz PLUGIN_CODE PzVx FORMATS VST3 Standalone
    VST3_CATEGORIES Fx)
target_sources(ParadizeVocal PRIVATE Source/Plugin.cpp)
target_compile_definitions(ParadizeVocal PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(ParadizeVocal PRIVATE juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
add_executable(pz_tests tests/test_vocal.cpp)
enable_testing()
add_test(NAME vocal COMMAND pz_tests)
