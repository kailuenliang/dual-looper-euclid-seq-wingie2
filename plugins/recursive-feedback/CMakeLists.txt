cmake_minimum_required(VERSION 3.22)

set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Oldest macOS the plugin runs on")
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Apple Silicon and Intel")
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

project(RecursiveFeedback VERSION 2.0.0 LANGUAGES C CXX)
if(APPLE)
  enable_language(OBJC OBJCXX)
endif()
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# JUCE is downloaded on the first build.  Already have it?  -DJUCE_DIR_LOCAL=/path/to/JUCE
set(JUCE_DIR_LOCAL "" CACHE PATH "Use this copy of JUCE instead of downloading it")
if(JUCE_DIR_LOCAL)
  add_subdirectory(${JUCE_DIR_LOCAL} juce EXCLUDE_FROM_ALL)
else()
  include(FetchContent)
  FetchContent_Declare(juce GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 9.0.7 GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(juce)
endif()

set(FORMATS VST3 Standalone)
if(APPLE)
  list(APPEND FORMATS AU)
endif()

juce_add_plugin(RecursiveFeedback
  PRODUCT_NAME "Recursive Feedback"
  COMPANY_NAME "kailuenliang"
  COMPANY_WEBSITE "https://github.com/kailuenliang/dual-looper-euclid-seq-wingie2"
  BUNDLE_ID com.kailuenliang.recursivefeedback
  PLUGIN_MANUFACTURER_CODE Kail
  PLUGIN_CODE RcFb
  DESCRIPTION "Self-regulating feedback loops: delay, ring mod, reverb, filter, VCA"
  FORMATS ${FORMATS}
  VST3_CATEGORIES Fx Delay
  IS_SYNTH FALSE
  NEEDS_MIDI_INPUT TRUE
  NEEDS_MIDI_OUTPUT FALSE
  MICROPHONE_PERMISSION_ENABLED TRUE
  MICROPHONE_PERMISSION_TEXT "Recursive Feedback uses the microphone as the sound that goes into the loops."
  COPY_PLUGIN_AFTER_BUILD FALSE)

juce_add_binary_data(RecursiveFeedbackFonts SOURCES
  fonts/Urbanist-ExtraLight.ttf fonts/InterTight-500.ttf fonts/InterTight-700.ttf)

target_sources(RecursiveFeedback PRIVATE source/Processor.cpp source/Editor.cpp)
target_compile_definitions(RecursiveFeedback PUBLIC
  JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
target_link_libraries(RecursiveFeedback
  PRIVATE RecursiveFeedbackFonts juce::juce_audio_utils
  PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

# engine_test: engine against the Wingie2 code.  plugin_test: the whole plugin, plus screenshots.
add_executable(engine_test EXCLUDE_FROM_ALL tests/engine_test.cpp)
juce_add_console_app(plugin_test)
set_target_properties(plugin_test PROPERTIES EXCLUDE_FROM_ALL TRUE)
target_sources(plugin_test PRIVATE tests/plugin_test.cpp source/Processor.cpp source/Editor.cpp)
target_compile_definitions(plugin_test PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
  JucePlugin_Name="Recursive Feedback" JucePlugin_VersionString="2.0.0")
target_link_libraries(plugin_test PRIVATE RecursiveFeedbackFonts juce::juce_audio_utils
  juce::juce_recommended_config_flags)
