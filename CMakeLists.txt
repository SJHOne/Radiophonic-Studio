cmake_minimum_required(VERSION 3.22)
project(RadiophonicStudio VERSION 0.9.16 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
# Built in, so that an installed copy needs no Microsoft runtime package.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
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

add_executable(source_tests tests/source_tests.cpp)
target_link_libraries(source_tests PRIVATE radiophonic_dsp)
if(MSVC)
  target_compile_options(source_tests PRIVATE /W4)
endif()
foreach(group oscillator keying wobbulator gunfire repeatable)
  add_test(NAME source_${group} COMMAND source_tests ${group})
endforeach()

add_executable(treatment_tests tests/treatment_tests.cpp)
target_link_libraries(treatment_tests PRIVATE radiophonic_dsp)
foreach(group filters rings levels palace stabiliser repeatable)
  add_test(NAME treatment_${group} COMMAND treatment_tests ${group})
endforeach()

add_executable(echo_tests tests/echo_tests.cpp)
target_link_libraries(echo_tests PRIVATE radiophonic_dsp)
foreach(group plate drum room both)
  add_test(NAME echo_${group} COMMAND echo_tests ${group})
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

  set(RS_COMMON_DEFS JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 RS_VERSION="${PROJECT_VERSION}")

  # Raw sounds for the starter pieces: see sources/SOURCES.md.
  file(GLOB RS_SOUNDS CONFIGURE_DEPENDS sources/*.wav)
  juce_add_binary_data(sounds HEADER_NAME SoundData.h NAMESPACE sounddata SOURCES ${RS_SOUNDS})
  set_target_properties(sounds PROPERTIES POSITION_INDEPENDENT_CODE ON)

  # The tape bench without an interface, shared by the app, its tests and later the plugin.
  add_library(studio INTERFACE)
  target_sources(studio INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/studio/Studio.cpp ${CMAKE_CURRENT_SOURCE_DIR}/studio/Starters.cpp ${CMAKE_CURRENT_SOURCE_DIR}/studio/TakeOff.cpp ${CMAKE_CURRENT_SOURCE_DIR}/studio/Ambiences.cpp)
  target_include_directories(studio INTERFACE studio)
  target_link_libraries(studio INTERFACE radiophonic_dsp sounds juce::juce_audio_formats juce::juce_events)

  # VST3 plugin slots beside the tape machines. App only.
  add_library(rack INTERFACE)
  target_include_directories(rack INTERFACE host)
  target_compile_definitions(rack INTERFACE JUCE_PLUGINHOST_VST3=1)
  target_link_libraries(rack INTERFACE studio juce::juce_audio_utils)

  # The MCP server, by which an AI assistant can work the controls. App only.
  add_library(assistant INTERFACE)
  target_include_directories(assistant INTERFACE assistant)
  target_link_libraries(assistant INTERFACE studio)

  # Rendered artwork, made by art/render.py and art/pack.py.
  file(GLOB RS_IMAGES CONFIGURE_DEPENDS art/images/*)
  juce_add_binary_data(artwork HEADER_NAME ArtData.h NAMESPACE artdata SOURCES ${RS_IMAGES})

  # The loading window, for the app only. Its pictures and typeface are made by art/render.py and art/splash.py.
  file(GLOB RS_SPLASH CONFIGURE_DEPENDS art/splash/*.jpg art/splash/*.ttf)
  juce_add_binary_data(splash_art HEADER_NAME SplashData.h NAMESPACE splashdata SOURCES ${RS_SPLASH})

  # JUCE, the studio and the plugin rack, compiled once for all the test programs. The app and the plugins compile their own, with their own settings.
  add_library(test_kit STATIC)
  target_compile_definitions(test_kit PRIVATE ${RS_COMMON_DEFS} JUCE_STANDALONE_APPLICATION=1 JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_ASIO=1
    INTERFACE $<TARGET_PROPERTY:test_kit,COMPILE_DEFINITIONS>)
  target_include_directories(test_kit INTERFACE $<TARGET_PROPERTY:test_kit,INCLUDE_DIRECTORIES> assistant)
  target_link_libraries(test_kit PRIVATE rack artwork PUBLIC juce::juce_recommended_config_flags)

  juce_add_console_app(studio_tests PRODUCT_NAME "studio_tests")
  target_sources(studio_tests PRIVATE tests/studio_tests.cpp)
  target_link_libraries(studio_tests PRIVATE test_kit)
  foreach(group session machines kinds edits files character sources treating autosave console eight audition feedback spiral stand)
    add_test(NAME studio_${group} COMMAND studio_tests ${group})
  endforeach()

  # The assistant's tools and connection, by real requests over the wire. "serve" keeps it running for other clients to try.
  juce_add_console_app(assistant_tests PRODUCT_NAME "assistant_tests")
  target_sources(assistant_tests PRIVATE tests/assistant_tests.cpp)
  target_link_libraries(assistant_tests PRIVATE test_kit juce::juce_recommended_warning_flags)
  foreach(group connection protocols controls taping editing listening taking_back safety)
    add_test(NAME assistant_${group} COMMAND assistant_tests ${group})
  endforeach()

  # The starter tapes and pieces. With a folder as well, it writes each piece there as a WAV file.
  juce_add_console_app(starter_tests PRODUCT_NAME "starter_tests")
  target_sources(starter_tests PRIVATE tests/starter_tests.cpp)
  target_link_libraries(starter_tests PRIVATE test_kit)
  foreach(group tapes loops eight echo keys wind palace tunnel takeoff computer krotons)
    add_test(NAME starter_${group} COMMAND starter_tests ${group})
  endforeach()
  set_tests_properties(starter_takeoff PROPERTIES RUN_SERIAL ON)          # it works seven studios at once, and is timed

  # Two tunes for the web page. It has Starters.cpp inside it, for the sounds and the splicing.
  juce_add_console_app(web_tunes PRODUCT_NAME "web_tunes")
  target_sources(web_tunes PRIVATE tests/web_tunes.cpp)
  target_link_libraries(web_tunes PRIVATE test_kit)

  # How much processor each piece needs. Not a test: the answer depends on the PC and what else it is doing.
  juce_add_console_app(profile PRODUCT_NAME "profile")
  target_sources(profile PRIVATE tests/profile.cpp)
  target_link_libraries(profile PRIVATE test_kit)

  juce_add_gui_app(RadiophonicStudioApp
    PRODUCT_NAME "Radiophonic Studio"
    COMPANY_NAME "Radiophonic Studio Project"
    BUNDLE_ID "local.radiophonicstudio.app" ICON_BIG ${CMAKE_CURRENT_SOURCE_DIR}/art/icon.png)
  target_sources(RadiophonicStudioApp PRIVATE app/Main.cpp app/Splash.cpp)
  # ASIO headers ship with JUCE; Steinberg's licence applies to distributed builds.
  target_compile_definitions(RadiophonicStudioApp PRIVATE ${RS_COMMON_DEFS} JUCE_ASIO=1
    JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:RadiophonicStudioApp,JUCE_PRODUCT_NAME>"
    JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:RadiophonicStudioApp,JUCE_VERSION>")
  target_include_directories(RadiophonicStudioApp PRIVATE ui)
  target_link_libraries(RadiophonicStudioApp PRIVATE rack assistant artwork splash_art
    juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

  # The manual, made by manual/build.py, goes with each program: Help looks for it there.
  set(RS_MANUAL "${CMAKE_CURRENT_SOURCE_DIR}/manual/Radiophonic Studio Manual.pdf")
  add_custom_command(TARGET RadiophonicStudioApp POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different "${RS_MANUAL}" "$<TARGET_FILE_DIR:RadiophonicStudioApp>" VERBATIM)

  # The bench as a plugin, twice: an insert effect, and an instrument with an output for each machine.
  function(rs_add_bench target name code synth categories)
    juce_add_plugin(${target} PRODUCT_NAME "${name}" COMPANY_NAME "Radiophonic Studio Project"
      BUNDLE_ID "local.radiophonicstudio.${target}" PLUGIN_MANUFACTURER_CODE Rsto PLUGIN_CODE ${code} ICON_BIG ${CMAKE_CURRENT_SOURCE_DIR}/art/icon.png
      FORMATS VST3 VST3_CATEGORIES ${categories} IS_SYNTH ${synth} NEEDS_MIDI_INPUT TRUE COPY_PLUGIN_AFTER_BUILD FALSE)
    target_sources(${target} PRIVATE plugin/Processor.cpp)
    target_include_directories(${target} PRIVATE ui host)
    target_compile_definitions(${target} PUBLIC ${RS_COMMON_DEFS} JUCE_VST3_CAN_REPLACE_VST2=0)
    target_link_libraries(${target} PRIVATE studio artwork juce::juce_audio_utils
      PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
    add_custom_command(TARGET ${target}_VST3 POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different "${RS_MANUAL}" "$<TARGET_FILE_DIR:${target}_VST3>/../Resources/Radiophonic Studio Manual.pdf" VERBATIM)
  endfunction()
  rs_add_bench(RadiophonicStudio "Radiophonic Studio" Rst1 FALSE Fx)
  rs_add_bench(RadiophonicStudioInstrument "Radiophonic Studio Instrument" Rst2 TRUE Instrument)

  # Draws the window to PNG files without opening audio, for checking the layout.
  juce_add_gui_app(ui_snapshot PRODUCT_NAME "ui_snapshot")
  target_sources(ui_snapshot PRIVATE tests/ui_snapshot.cpp)
  target_include_directories(ui_snapshot PRIVATE ui)
  target_link_libraries(ui_snapshot PRIVATE test_kit)

  # Presses the real buttons and keys, with no audio device.
  juce_add_gui_app(ui_test PRODUCT_NAME "ui_test")
  target_sources(ui_test PRIVATE tests/ui_test.cpp)
  target_include_directories(ui_test PRIVATE ui)
  target_link_libraries(ui_test PRIVATE test_kit)

  # The loading window goes on moving while the program is busy, and goes away.
  juce_add_gui_app(splash_test PRODUCT_NAME "splash_test")
  target_sources(splash_test PRIVATE tests/splash_test.cpp app/Splash.cpp)
  target_include_directories(splash_test PRIVATE app)
  target_link_libraries(splash_test PRIVATE test_kit splash_art)
  add_test(NAME splash COMMAND splash_test "${CMAKE_BINARY_DIR}/splash_test")

  # A tiny synth that can be told to misbehave, and the plugin rack's tests.
  juce_add_plugin(TestSynth PRODUCT_NAME "Test Synth" COMPANY_NAME "Radiophonic Studio Project"
    BUNDLE_ID "local.radiophonicstudio.testsynth" PLUGIN_MANUFACTURER_CODE Rsto PLUGIN_CODE Rtst
    FORMATS VST3 IS_SYNTH TRUE NEEDS_MIDI_INPUT TRUE COPY_PLUGIN_AFTER_BUILD FALSE)
  target_sources(TestSynth PRIVATE tests/fixture/TestSynth.cpp)
  target_compile_definitions(TestSynth PUBLIC ${RS_COMMON_DEFS} JUCE_VST3_CAN_REPLACE_VST2=0)
  target_link_libraries(TestSynth PRIVATE juce::juce_audio_utils PUBLIC juce::juce_recommended_config_flags)
  juce_add_console_app(rack_tests PRODUCT_NAME "rack_tests")
  target_sources(rack_tests PRIVATE tests/rack_tests.cpp)
  target_link_libraries(rack_tests PRIVATE test_kit)
  add_dependencies(rack_tests TestSynth_VST3 RadiophonicStudio_VST3 RadiophonicStudioApp)
  get_target_property(TEST_SYNTH TestSynth_VST3 JUCE_PLUGIN_ARTEFACT_FILE)
  get_target_property(SHELL_PLUGIN RadiophonicStudio_VST3 JUCE_PLUGIN_ARTEFACT_FILE)
  add_dependencies(ui_test TestSynth_VST3)
  add_test(NAME ui COMMAND ui_test "${CMAKE_BINARY_DIR}/ui_test.txt" "${TEST_SYNTH}")
  foreach(group check session project effect)
    add_test(NAME rack_${group} COMMAND rack_tests ${group} $<TARGET_FILE:RadiophonicStudioApp> "${TEST_SYNTH}" "${SHELL_PLUGIN}")
  endforeach()

  # These have several threads that must keep up with one another, or are timed.
  set_tests_properties(ui splash tape_threads tape_realtime assistant_connection assistant_protocols assistant_controls assistant_taping assistant_editing assistant_listening assistant_taking_back assistant_safety
    starter_eight starter_krotons PROPERTIES RUN_SERIAL ON)

  # The plugin's own code in a pretend host.
  juce_add_console_app(plugin_tests PRODUCT_NAME "plugin_tests")
  target_sources(plugin_tests PRIVATE tests/plugin_tests.cpp plugin/Processor.cpp)
  target_include_directories(plugin_tests PRIVATE plugin ui)
  target_link_libraries(plugin_tests PRIVATE test_kit)
  foreach(group renders places echo saving playing sources eight)
    add_test(NAME plugin_${group} COMMAND plugin_tests ${group})
  endforeach()

  # Lists audio drivers and MIDI inputs without opening any of them.
  juce_add_console_app(list_devices PRODUCT_NAME "list_devices")
  target_sources(list_devices PRIVATE tests/list_devices.cpp)
  target_link_libraries(list_devices PRIVATE test_kit)
endif()
