cmake_minimum_required(VERSION 3.22)

project(ELV8 VERSION 0.5.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

option(ELV8_BUILD_TESTS "Build the tests" ON)
option(ELV8_BUILD_PLUGIN "Build the plugin itself" ON)
set(JUCE_SOURCE_DIR "" CACHE PATH "Optional path to a local JUCE checkout. Leave empty to download JUCE 8 automatically.")

if(JUCE_SOURCE_DIR)
    add_subdirectory(${JUCE_SOURCE_DIR} JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.10
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

set(ELV8_DSP_SOURCES Source/dsp/Engine.cpp)

if(ELV8_BUILD_PLUGIN)
    set(ELV8_FORMATS VST3 Standalone)
    if(APPLE)
        list(APPEND ELV8_FORMATS AU)
    endif()

    juce_add_plugin(ELV8
        PRODUCT_NAME "ELV8"
        COMPANY_NAME "McEastlandAudio"
        BUNDLE_ID com.mceastlandaudio.elv8
        PLUGIN_MANUFACTURER_CODE McEm
        # 0.4 made ELV8 an instrument. Its plugin code changed with it (Elv8 was the 0.1-0.3 audio effect), so a host sees
        # a new instrument rather than an effect that turned into something else.
        PLUGIN_CODE ElvI
        FORMATS ${ELV8_FORMATS}
        IS_SYNTH TRUE
        NEEDS_MIDI_INPUT TRUE
        NEEDS_MIDI_OUTPUT FALSE
        IS_MIDI_EFFECT FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS FALSE
        VST3_CATEGORIES Instrument
        AU_MAIN_TYPE kAudioUnitType_MusicDevice
        ICON_BIG Resources/icon/ELV8-icon-1024.png
        ICON_SMALL Resources/icon/ELV8-icon-256.png
        COPY_PLUGIN_AFTER_BUILD FALSE)

    # Inter typeface (SIL Open Font License, see Resources/fonts/OFL.txt), embedded so ELV8 looks the same on every computer.
    juce_add_binary_data(Elv8Fonts SOURCES
        Resources/fonts/Inter-Light.otf
        Resources/fonts/Inter-Regular.otf
        Resources/fonts/Inter-Medium.otf
        Resources/fonts/Inter-Bold.otf
        Resources/fonts/Inter-ExtraBold.otf
        Resources/fonts/InterDisplay-Black.otf)

    target_sources(ELV8 PRIVATE
        ${ELV8_DSP_SOURCES}
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp
        Source/gui/Elv8LookAndFeel.cpp
        Source/gui/Widgets.cpp
        Source/gui/Display.cpp
        Source/gui/Panels.cpp
        Source/gui/PresetBar.cpp
        Source/gui/AboutSplash.cpp)

    target_include_directories(ELV8 PRIVATE Source)

    target_compile_definitions(ELV8 PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0)

    target_link_libraries(ELV8
        PRIVATE
            Elv8Fonts
            juce::juce_audio_utils
            juce::juce_audio_formats
            juce::juce_dsp
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_lto_flags
            juce::juce_recommended_warning_flags)
endif()

if(ELV8_BUILD_TESTS)
    enable_testing()
    juce_add_console_app(Elv8DspTests PRODUCT_NAME "Elv8DspTests")
    target_sources(Elv8DspTests PRIVATE Tests/DspTests.cpp ${ELV8_DSP_SOURCES})
    target_include_directories(Elv8DspTests PRIVATE Source)
    target_compile_definitions(Elv8DspTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_STANDALONE_APPLICATION=1)
    target_link_libraries(Elv8DspTests PRIVATE juce::juce_audio_basics juce::juce_dsp
        juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
    # the sound tests keep many engines on main's stack; Windows only gives a program 1 MB of stack unless asked
    if(MSVC)
        target_link_options(Elv8DspTests PRIVATE /STACK:16777216)
    endif()
    add_test(NAME Elv8DspTests COMMAND Elv8DspTests)

    if(ELV8_BUILD_PLUGIN)
        # Loads the built VST3 the way a DAW does (scan, instantiate, process, automate, save/restore, open editor).
        juce_add_console_app(Elv8HostTest PRODUCT_NAME "Elv8HostTest")
        target_sources(Elv8HostTest PRIVATE Tests/HostTest.cpp)
        target_include_directories(Elv8HostTest PRIVATE Source)
        target_compile_definitions(Elv8HostTest PRIVATE JUCE_PLUGINHOST_VST3=1 JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
        target_link_libraries(Elv8HostTest PRIVATE juce::juce_audio_processors juce::juce_audio_formats juce::juce_gui_basics
            juce::juce_recommended_config_flags)

        # Opens ELV8's own window and checks the About splash: the logo opens it, Esc or a click closes it. Linux only.
        if(NOT APPLE AND NOT WIN32)
            juce_add_console_app(Elv8AboutTest PRODUCT_NAME "Elv8AboutTest")
            target_sources(Elv8AboutTest PRIVATE Tests/AboutTest.cpp)
            target_include_directories(Elv8AboutTest PRIVATE Source $<TARGET_PROPERTY:ELV8,INCLUDE_DIRECTORIES>)
            target_compile_definitions(Elv8AboutTest PRIVATE $<TARGET_PROPERTY:ELV8,COMPILE_DEFINITIONS> ABOUT_PROCESSOR=Elv8AudioProcessor)
            target_link_libraries(Elv8AboutTest PRIVATE ELV8 Elv8Fonts juce::juce_recommended_config_flags)

            # Drags and clicks the MANUAL drum roll's blocks in the event window.
            juce_add_console_app(Elv8TimelineTest PRODUCT_NAME "Elv8TimelineTest")
            target_sources(Elv8TimelineTest PRIVATE Tests/TimelineTest.cpp)
            target_include_directories(Elv8TimelineTest PRIVATE Source $<TARGET_PROPERTY:ELV8,INCLUDE_DIRECTORIES>)
            target_compile_definitions(Elv8TimelineTest PRIVATE $<TARGET_PROPERTY:ELV8,COMPILE_DEFINITIONS>)
            target_link_libraries(Elv8TimelineTest PRIVATE ELV8 Elv8Fonts juce::juce_recommended_config_flags)
        endif()

        # Opens ELV8 in a window playing a sound through it, to look at the screen without a DAW.
        juce_add_console_app(Elv8UiPreview PRODUCT_NAME "Elv8UiPreview")
        target_sources(Elv8UiPreview PRIVATE Tests/UiPreview.cpp)
        target_compile_definitions(Elv8UiPreview PRIVATE JUCE_PLUGINHOST_VST3=1 JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
        target_link_libraries(Elv8UiPreview PRIVATE juce::juce_audio_processors juce::juce_gui_basics
            juce::juce_recommended_config_flags)
    endif()
endif()
