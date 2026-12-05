cmake_minimum_required(VERSION 3.22)
project(TransFX VERSION 0.1.0)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

if(DEFINED JUCE_DIR_LOCAL)
  add_subdirectory(${JUCE_DIR_LOCAL} juce)
else()
  include(FetchContent)
  FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
                       GIT_TAG 9.0.6 GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(JUCE)
endif()

juce_add_plugin(TransFX
  PRODUCT_NAME "TransFX"
  COMPANY_NAME "MiEstudio"
  PLUGIN_MANUFACTURER_CODE Mies
  PLUGIN_CODE Tfx1
  FORMATS VST3
  VST3_CATEGORIES Fx)

target_sources(TransFX PRIVATE Source/Plugin.cpp)
target_compile_definitions(TransFX PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(TransFX PRIVATE juce::juce_audio_processors
  PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
