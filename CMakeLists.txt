cmake_minimum_required(VERSION 3.22)

# JUCE 9 requires C in LANGUAGES alongside CXX.
project(Subtria VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(SUBTRIA_BUILD_PLUGIN "Build the JUCE VST3 plugin and plugin tests" ON)
option(SUBTRIA_BUILD_TESTS "Build offline verification test suites" ON)
set(SUBTRIA_JUCE_DIR "" CACHE PATH "Optional local path to JUCE checkout")
set(SUBTRIA_JUCE_TAG "9.0.7" CACHE STRING "JUCE git tag fetched when SUBTRIA_JUCE_DIR is unset")

# Pure C++20 DSP core with zero JUCE dependency.
add_library(subtria_dsp STATIC
    src/dsp/DelayLine.h
    src/dsp/FactoryPresets.h
    src/dsp/Filters.h
    src/dsp/Meter.h
    src/dsp/Parameters.h
    src/dsp/PreampStage.h
    src/dsp/ProcessorCore.cpp
    src/dsp/ProcessorCore.h
    src/dsp/SmoothedValue.h
    src/dsp/TripleBuffer.h
)

target_include_directories(subtria_dsp PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
set_target_properties(subtria_dsp PROPERTIES POSITION_INDEPENDENT_CODE ON)

if(MSVC)
    target_compile_options(subtria_dsp PRIVATE /W4 /permissive-)
else()
    target_compile_options(subtria_dsp PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(SUBTRIA_BUILD_TESTS)
    enable_testing()

    add_executable(subtria_dsp_tests
        tests/DspCoreTests.cpp
        tests/TestHelpers.h
    )
    target_link_libraries(subtria_dsp_tests PRIVATE subtria_dsp)
    if(MSVC)
        target_compile_options(subtria_dsp_tests PRIVATE /W4 /permissive-)
    else()
        target_compile_options(subtria_dsp_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME subtria_dsp_tests COMMAND subtria_dsp_tests)
endif()

if(SUBTRIA_BUILD_PLUGIN)
    if(SUBTRIA_JUCE_DIR)
        add_subdirectory("${SUBTRIA_JUCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/juce" EXCLUDE_FROM_ALL)
    else()
        include(FetchContent)
        FetchContent_Declare(
            JUCE
            GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
            GIT_TAG "${SUBTRIA_JUCE_TAG}"
            GIT_SHALLOW TRUE
        )
        FetchContent_MakeAvailable(JUCE)
    endif()

    set(SUBTRIA_LINUX_JUCE_DEFS)
    if(UNIX AND NOT APPLE)
        include(CheckIncludeFile)

        list(APPEND SUBTRIA_LINUX_JUCE_DEFS JUCE_USE_XRENDER=0)

        check_include_file("X11/extensions/Xrandr.h" SUBTRIA_HAS_XRANDR)
        if(NOT SUBTRIA_HAS_XRANDR)
            list(APPEND SUBTRIA_LINUX_JUCE_DEFS JUCE_USE_XRANDR=0)
        endif()

        check_include_file("X11/extensions/Xinerama.h" SUBTRIA_HAS_XINERAMA)
        if(NOT SUBTRIA_HAS_XINERAMA)
            list(APPEND SUBTRIA_LINUX_JUCE_DEFS JUCE_USE_XINERAMA=0)
        endif()

        check_include_file("X11/Xcursor/Xcursor.h" SUBTRIA_HAS_XCURSOR)
        if(NOT SUBTRIA_HAS_XCURSOR)
            list(APPEND SUBTRIA_LINUX_JUCE_DEFS JUCE_USE_XCURSOR=0)
        endif()

        check_include_file("X11/extensions/XInput2.h" SUBTRIA_HAS_XINPUT2)
        if(NOT SUBTRIA_HAS_XINPUT2)
            list(APPEND SUBTRIA_LINUX_JUCE_DEFS JUCE_USE_XINPUT=0)
        endif()
    endif()

    juce_add_plugin(Subtria
        COMPANY_NAME "Subtria"
        PLUGIN_MANUFACTURER_CODE Subt
        PLUGIN_CODE Sbt1
        FORMATS VST3
        PRODUCT_NAME "Subtria"
        IS_SYNTH FALSE
        NEEDS_MIDI_INPUT FALSE
        NEEDS_MIDI_OUTPUT FALSE
        IS_MIDI_EFFECT FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS FALSE
        COPY_PLUGIN_AFTER_BUILD FALSE
        VST3_CATEGORIES Fx Dynamics
        NEEDS_WEB_BROWSER FALSE
        NEEDS_CURL FALSE
    )

    set(SUBTRIA_PLUGIN_SOURCES
        src/plugin/ParameterLayout.h
        src/plugin/PluginEditor.cpp
        src/plugin/PluginEditor.h
        src/plugin/PluginProcessor.cpp
        src/plugin/PluginProcessor.h
        src/plugin/StateSerializer.cpp
        src/plugin/StateSerializer.h
    )

    target_sources(Subtria PRIVATE ${SUBTRIA_PLUGIN_SOURCES})

    if(MSVC)
        set_source_files_properties(
            src/plugin/PluginEditor.cpp
            src/plugin/PluginProcessor.cpp
            src/plugin/StateSerializer.cpp
            PROPERTIES COMPILE_OPTIONS "/W4;/permissive-"
        )
    else()
        set_source_files_properties(
            src/plugin/PluginEditor.cpp
            src/plugin/PluginProcessor.cpp
            src/plugin/StateSerializer.cpp
            PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra;-Wpedantic"
        )
    endif()

    target_compile_definitions(Subtria
        PUBLIC
            JUCE_WEB_BROWSER=0
            JUCE_USE_CURL=0
            JUCE_VST3_CAN_REPLACE_VST2=0
            ${SUBTRIA_LINUX_JUCE_DEFS}
    )

    target_link_libraries(Subtria
        PRIVATE
            subtria_dsp
            juce::juce_audio_processors
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags
    )

    if(SUBTRIA_BUILD_TESTS)
        add_executable(subtria_plugin_tests
            tests/PluginProcessorTests.cpp
            tests/TestHelpers.h
        )
        target_compile_definitions(subtria_plugin_tests
            PRIVATE
                JUCE_WEB_BROWSER=0
                JUCE_USE_CURL=0
                JUCE_VST3_CAN_REPLACE_VST2=0
                ${SUBTRIA_LINUX_JUCE_DEFS}
        )
        target_link_libraries(subtria_plugin_tests
            PRIVATE
                Subtria
                subtria_dsp
                juce::juce_audio_processors
        )
        if(MSVC)
            set_source_files_properties(
                tests/PluginProcessorTests.cpp
                PROPERTIES COMPILE_OPTIONS "/W4;/permissive-"
            )
        else()
            set_source_files_properties(
                tests/PluginProcessorTests.cpp
                PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra;-Wpedantic"
            )
        endif()
        add_test(NAME subtria_plugin_tests COMMAND subtria_plugin_tests)
    endif()
endif()
