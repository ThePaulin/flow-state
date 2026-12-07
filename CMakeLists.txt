cmake_minimum_required(VERSION 3.22)
project(VoiceMidi VERSION 0.1.1 LANGUAGES C CXX)

# Ship the MSVC runtime in each binary, including the VST3 loaded by another
# process. Installing DLLs beside the Standalone would not serve DAW hosts.
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
include(CTest)
find_package(Threads REQUIRED)
option(VOICE_MIDI_BUILD_PLUGIN "Build the JUCE plugin and Standalone" ON)
option(VOICE_MIDI_ENABLE_AU "Build AU (macOS only)" OFF)
option(VOICE_MIDI_ADHOC_SIGN_LOCAL_BUNDLES "Ad-hoc sign local macOS bundles; disable for managed distribution signing" ${APPLE})
option(VOICE_MIDI_SANITIZERS "Enable ASan/UBSan for the portable core tests" OFF)
option(VOICE_MIDI_BUILD_TOOLS "Build the offline diagnostic CLI" ON)

add_library(VoiceMidiCore STATIC
    Source/Core/MusicalTime.cpp
    Source/Core/Clip.cpp
    Source/Core/Session.cpp
    Source/State/SessionCodec.cpp
    Source/State/CompositionWorker.cpp
    Source/Midi/PreviewEngine.cpp
    Source/Midi/MidiExporter.cpp
    Source/Capture/CaptureController.cpp
    Source/DSP/Analyzer.cpp
    Source/DSP/LiveMidiEngine.cpp
    Source/DSP/AnalysisWorker.cpp
    Source/Theory/Scale.cpp)
target_sources(VoiceMidiCore PRIVATE Source/Theory/Voicing.cpp)
target_include_directories(VoiceMidiCore PUBLIC Source)
target_compile_features(VoiceMidiCore PUBLIC cxx_std_20)
target_link_libraries(VoiceMidiCore PUBLIC Threads::Threads)
set_target_properties(VoiceMidiCore PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(MSVC)
    target_compile_options(VoiceMidiCore PRIVATE /W4 /permissive-)
else()
    target_compile_options(VoiceMidiCore PRIVATE -Wall -Wextra -Wpedantic -Wconversion)
endif()

if(VOICE_MIDI_SANITIZERS)
    if(MSVC OR VOICE_MIDI_BUILD_PLUGIN)
        message(FATAL_ERROR "Use Clang/GCC and VOICE_MIDI_BUILD_PLUGIN=OFF for core sanitizers")
    endif()
    target_compile_options(VoiceMidiCore PUBLIC -fsanitize=address,undefined -fno-omit-frame-pointer)
    target_link_options(VoiceMidiCore PUBLIC -fsanitize=address,undefined)
endif()

if(BUILD_TESTING)
    add_executable(VoiceMidiTests Tests/Unit/CoreTests.cpp)
    target_link_libraries(VoiceMidiTests PRIVATE VoiceMidiCore)
    foreach(suite timing scales clips)
        add_test(NAME Core.${suite} COMMAND VoiceMidiTests ${suite})
        set_tests_properties(Core.${suite} PROPERTIES TIMEOUT 30)
    endforeach()
    add_executable(VoiceMidiCaptureTests Tests/Unit/CaptureTests.cpp)
    target_link_libraries(VoiceMidiCaptureTests PRIVATE VoiceMidiCore)
    add_test(NAME Core.capture COMMAND VoiceMidiCaptureTests)
    set_tests_properties(Core.capture PROPERTIES TIMEOUT 30)
    add_executable(VoiceMidiLiveTests Tests/Unit/LiveMidiTests.cpp)
    target_link_libraries(VoiceMidiLiveTests PRIVATE VoiceMidiCore)
    add_test(NAME Core.liveMidi COMMAND VoiceMidiLiveTests)
    set_tests_properties(Core.liveMidi PROPERTIES TIMEOUT 30)
    add_executable(VoiceMidiDspTests Tests/Unit/DspTests.cpp)
    target_link_libraries(VoiceMidiDspTests PRIVATE VoiceMidiCore)
    add_test(NAME Core.dsp COMMAND VoiceMidiDspTests)
    set_tests_properties(Core.dsp PROPERTIES TIMEOUT 120)
    add_executable(VoiceMidiWorkflowTests Tests/Unit/WorkflowTests.cpp)
    target_link_libraries(VoiceMidiWorkflowTests PRIVATE VoiceMidiCore)
    target_compile_definitions(VoiceMidiWorkflowTests PRIVATE VOICE_MIDI_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/Tests/Fixtures")
    add_test(NAME Core.workflow COMMAND VoiceMidiWorkflowTests)
    set_tests_properties(Core.workflow PROPERTIES TIMEOUT 30)
    add_executable(VoiceMidiMidiTests Tests/Unit/MidiTests.cpp)
    target_link_libraries(VoiceMidiMidiTests PRIVATE VoiceMidiCore)
    add_test(NAME Core.midi COMMAND VoiceMidiMidiTests "${CMAKE_CURRENT_BINARY_DIR}/midi-fixtures")
    find_package(Python3 COMPONENTS Interpreter QUIET)
    if(Python3_Interpreter_FOUND)
        add_test(NAME Integration.NoteScorer COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/Tests/Integration/ScorerTests.py")
        set_tests_properties(Integration.NoteScorer PROPERTIES TIMEOUT 30)
        add_test(NAME Integration.MidiParser COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/Tools/verify_midi.py" "${CMAKE_CURRENT_BINARY_DIR}/midi-fixtures")
        set_tests_properties(Integration.MidiParser PROPERTIES DEPENDS Core.midi)
    endif()
endif()

if(VOICE_MIDI_BUILD_TOOLS)
    add_executable(VoiceMidiAnalyze Tools/Analyze.cpp)
    target_link_libraries(VoiceMidiAnalyze PRIVATE VoiceMidiCore)
    add_executable(VoiceMidiFixture Tools/Fixture.cpp)
    target_link_libraries(VoiceMidiFixture PRIVATE VoiceMidiCore)
endif()

if(VOICE_MIDI_BUILD_PLUGIN)
    include(cmake/JuceDependency.cmake)
    set(voice_midi_formats VST3 Standalone)
    if(VOICE_MIDI_ENABLE_AU)
        if(NOT APPLE)
            message(FATAL_ERROR "AU requires an Apple SDK")
        endif()
        list(APPEND voice_midi_formats AU)
    endif()
    juce_add_plugin(VoiceMidi
        COMPANY_NAME "Flow State Development"
        BUNDLE_ID "dev.flowstate.voicemidi"
        PLUGIN_MANUFACTURER_CODE Flst
        PLUGIN_CODE Vtmi
        PRODUCT_NAME "Voice-to-MIDI"
        DESCRIPTION "Local monophonic voice-to-MIDI composition"
        FORMATS ${voice_midi_formats}
        IS_SYNTH FALSE
        IS_MIDI_EFFECT FALSE
        NEEDS_MIDI_INPUT FALSE
        NEEDS_MIDI_OUTPUT TRUE
        EDITOR_WANTS_KEYBOARD_FOCUS TRUE
        VST3_CATEGORIES Fx Tools
        COPY_PLUGIN_AFTER_BUILD FALSE
        MICROPHONE_PERMISSION_ENABLED TRUE
        MICROPHONE_PERMISSION_TEXT "Voice-to-MIDI uses your selected audio input for voice capture.")
    target_sources(VoiceMidi PRIVATE Source/Plugin/PluginProcessor.cpp Source/Plugin/ExportWorker.cpp Source/UI/PluginEditor.cpp Source/UI/PianoRoll.cpp)
    target_sources(VoiceMidi_Standalone PRIVATE Source/Plugin/StandaloneApp.cpp)
    target_compile_definitions(VoiceMidi_Standalone PRIVATE JUCE_USE_CUSTOM_PLUGIN_STANDALONE_APP=1)
    target_compile_definitions(VoiceMidi PUBLIC
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
    target_link_libraries(VoiceMidi PRIVATE VoiceMidiCore juce::juce_audio_utils
        PUBLIC juce::juce_recommended_warning_flags)
    if(APPLE AND VOICE_MIDI_ADHOC_SIGN_LOCAL_BUNDLES)
        # Makefile/Ninja links can leave a stale ad-hoc Mach-O signature that
        # does not seal the generated bundle resources. Local AU discovery needs
        # a valid complete bundle. VST3's manifest is regenerated after JUCE's
        # earlier signature check, so seal it again after all resources exist.
        # This is development signing, not Developer ID
        # signing/notarization or permission to distribute a commercial product.
        foreach(voice_midi_local_bundle VoiceMidi_Standalone VoiceMidi_VST3 VoiceMidi_AU)
            if(TARGET ${voice_midi_local_bundle})
                add_custom_command(TARGET ${voice_midi_local_bundle} POST_BUILD
                    COMMAND /usr/bin/codesign --force --sign - "$<TARGET_BUNDLE_DIR:${voice_midi_local_bundle}>"
                    COMMENT "Ad-hoc signing local ${voice_midi_local_bundle} bundle"
                    VERBATIM)
            endif()
        endforeach()
    endif()

    if(BUILD_TESTING)
        add_executable(VoiceMidiProcessorTests)
        target_sources(VoiceMidiProcessorTests PRIVATE Tests/Integration/ProcessorTests.cpp)
        # Link the already compiled plugin modules rather than compiling JUCE twice.
        target_include_directories(VoiceMidiProcessorTests PRIVATE Source "${juce_SOURCE_DIR}/modules")
        target_link_libraries(VoiceMidiProcessorTests PRIVATE VoiceMidi)
        add_test(NAME Plugin.Processor COMMAND VoiceMidiProcessorTests)
        set_tests_properties(Plugin.Processor PROPERTIES TIMEOUT 30)
        # Explicitly run in a native graphical session; not part of headless CTest.
        add_executable(VoiceMidiEditorTests Tests/Integration/EditorTests.cpp)
        if(WIN32)
            # START_JUCE_APPLICATION supplies WinMain on Windows.
            set_target_properties(VoiceMidiEditorTests PROPERTIES WIN32_EXECUTABLE TRUE)
        endif()
        if(APPLE)
            enable_language(OBJCXX)
            target_sources(VoiceMidiEditorTests PRIVATE Tests/Integration/NativeAccessibility.mm)
            set_target_properties(VoiceMidiEditorTests PROPERTIES OBJCXX_STANDARD 20 OBJCXX_STANDARD_REQUIRED YES OBJCXX_EXTENSIONS OFF)
        endif()
        target_include_directories(VoiceMidiEditorTests PRIVATE Source "${juce_SOURCE_DIR}/modules")
        target_link_libraries(VoiceMidiEditorTests PRIVATE VoiceMidi)
    endif()
    if(VOICE_MIDI_BUILD_TOOLS)
        add_executable(VoiceMidiBenchmark Tools/Benchmark.cpp)
        target_include_directories(VoiceMidiBenchmark PRIVATE Source "${juce_SOURCE_DIR}/modules")
        target_link_libraries(VoiceMidiBenchmark PRIVATE VoiceMidi)
        if(APPLE)
            enable_language(OBJCXX)
            # Native GUI measurement currently uses macOS kernel footprint peaks.
            add_executable(VoiceMidiEditorBenchmark Tools/EditorBenchmark.cpp Tools/NativeEditorVisibility.mm)
            set_target_properties(VoiceMidiEditorBenchmark PROPERTIES OBJCXX_STANDARD 20 OBJCXX_STANDARD_REQUIRED YES OBJCXX_EXTENSIONS OFF)
            set_target_properties(VoiceMidiEditorBenchmark PROPERTIES
                MACOSX_BUNDLE TRUE
                MACOSX_BUNDLE_GUI_IDENTIFIER "dev.flowstate.voicemidi.editor-benchmark"
                MACOSX_BUNDLE_BUNDLE_NAME "VoiceMidi Editor Benchmark"
                MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
                MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
                MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/cmake/NativeBenchmark-Info.plist.in")
            target_include_directories(VoiceMidiEditorBenchmark PRIVATE Source "${juce_SOURCE_DIR}/modules")
            target_link_libraries(VoiceMidiEditorBenchmark PRIVATE VoiceMidi)
            if(VOICE_MIDI_ADHOC_SIGN_LOCAL_BUNDLES)
                add_custom_command(TARGET VoiceMidiEditorBenchmark POST_BUILD
                    COMMAND /usr/bin/codesign --force --sign - "$<TARGET_BUNDLE_DIR:VoiceMidiEditorBenchmark>"
                    VERBATIM)
            endif()
            # Preserve documented CLI invocation while also exposing an actual
            # app bundle to LaunchServices/desktop automation. Generated build file.
            add_custom_command(TARGET VoiceMidiEditorBenchmark POST_BUILD
                COMMAND "${CMAKE_COMMAND}" -E create_symlink "$<TARGET_FILE:VoiceMidiEditorBenchmark>" "${CMAKE_CURRENT_BINARY_DIR}/VoiceMidiEditorBenchmark"
                VERBATIM)
        endif()
        if(WIN32)
            target_link_libraries(VoiceMidiBenchmark PRIVATE psapi)
        endif()
    endif()
    include(cmake/Packaging.cmake)
endif()
