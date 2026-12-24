cmake_minimum_required(VERSION 3.22)
project(RadiophonicStudio VERSION 0.1.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
enable_testing()

option(RS_BUILD_JUCE "Build the app, plugin and JUCE tests" ON)

# DSP: plain C++, no JUCE.
add_library(radiophonic_dsp INTERFACE)
target_include_directories(radiophonic_dsp INTERFACE dsp)

find_package(Threads REQUIRED)
add_executable(tape_tests tests/tape_tests.cpp)
target_link_libraries(tape_tests PRIVATE radiophonic_dsp Threads::Threads)
if(MSVC)
  target_compile_options(tape_tests PRIVATE /W4)
endif()
# Each group is a separate test, so ctest -j can run them side by side.
foreach(group strip replay speed reverse splice loop echo feedback record realtime threads sound)
  add_test(NAME tape_${group} COMMAND tape_tests ${group})
endforeach()

add_executable(tape_demo tests/demo.cpp)
target_link_libraries(tape_demo PRIVATE radiophonic_dsp)

if(RS_BUILD_JUCE)
  include(FetchContent)
  FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 9.0.7
    GIT_SHALLOW ON)
  FetchContent_MakeAvailable(JUCE)

  set(RS_COMMON_DEFS JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)

  juce_add_gui_app(RadiophonicStudioApp
    PRODUCT_NAME "Radiophonic Studio"
    COMPANY_NAME "Radiophonic Studio Project"
    BUNDLE_ID "local.radiophonicstudio.app")
  target_sources(RadiophonicStudioApp PRIVATE app/Main.cpp)
  # ASIO headers ship with JUCE; Steinberg's licence applies to distributed builds.
  target_compile_definitions(RadiophonicStudioApp PRIVATE ${RS_COMMON_DEFS} JUCE_ASIO=1
    JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:RadiophonicStudioApp,JUCE_PRODUCT_NAME>"
    JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:RadiophonicStudioApp,JUCE_VERSION>")
  target_link_libraries(RadiophonicStudioApp PRIVATE radiophonic_dsp juce::juce_audio_utils
    juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

  juce_add_plugin(RadiophonicStudio
    PRODUCT_NAME "Radiophonic Studio"
    COMPANY_NAME "Radiophonic Studio Project"
    BUNDLE_ID "local.radiophonicstudio.plugin"
    PLUGIN_MANUFACTURER_CODE Rsto
    PLUGIN_CODE Rst1
    FORMATS VST3
    VST3_CATEGORIES Fx
    COPY_PLUGIN_AFTER_BUILD FALSE)
  target_sources(RadiophonicStudio PRIVATE plugin/Processor.cpp)
  target_compile_definitions(RadiophonicStudio PUBLIC ${RS_COMMON_DEFS} JUCE_VST3_CAN_REPLACE_VST2=0)
  target_link_libraries(RadiophonicStudio
    PRIVATE radiophonic_dsp juce::juce_audio_utils
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

  # Lists audio drivers and MIDI inputs without opening any of them.
  juce_add_console_app(list_devices PRODUCT_NAME "list_devices")
  target_sources(list_devices PRIVATE tests/list_devices.cpp)
  target_compile_definitions(list_devices PRIVATE ${RS_COMMON_DEFS} JUCE_ASIO=1)
  target_link_libraries(list_devices PRIVATE juce::juce_audio_devices juce::juce_recommended_config_flags)
endif()
