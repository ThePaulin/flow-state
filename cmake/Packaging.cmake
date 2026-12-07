# The project() version is the single source for plugin and installer versions.
# Only actual JUCE format artifacts are installed; never copy the whole build.
if(APPLE)
    set(voice_midi_package_platform macos)
    if(CMAKE_OSX_ARCHITECTURES MATCHES ";")
        set(voice_midi_package_arch universal2)
        if(NOT CMAKE_OSX_ARCHITECTURES STREQUAL "arm64;x86_64" AND
           NOT CMAKE_OSX_ARCHITECTURES STREQUAL "x86_64;arm64")
            message(FATAL_ERROR "Installer architecture label requires arm64, x86_64 or universal2")
        endif()
    elseif(CMAKE_OSX_ARCHITECTURES)
        set(voice_midi_package_arch "${CMAKE_OSX_ARCHITECTURES}")
    else()
        set(voice_midi_package_arch "${CMAKE_SYSTEM_PROCESSOR}")
    endif()
    set(voice_midi_app_destination Applications)
    set(voice_midi_vst3_destination Library/Audio/Plug-Ins/VST3)
    set(voice_midi_docs_destination "Library/Application Support/Voice-to-MIDI")
    set(CPACK_GENERATOR productbuild)
    set(CPACK_PRODUCTBUILD_IDENTIFIER "dev.flowstate.voicemidi.installer")
elseif(WIN32)
    if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8 OR
       CMAKE_SYSTEM_PROCESSOR MATCHES "[Aa][Rr][Mm]" OR
       CMAKE_GENERATOR_PLATFORM MATCHES "[Aa][Rr][Mm]")
        message(FATAL_ERROR "Windows installers currently require an x64 build")
    endif()
    set(voice_midi_package_platform windows)
    set(voice_midi_package_arch x64)
    set(voice_midi_app_destination bin)
    set(voice_midi_vst3_destination VST3)
    set(voice_midi_docs_destination docs)
    set(CPACK_GENERATOR NSIS)
    set(CPACK_NSIS_INSTALL_ROOT "$PROGRAMFILES64")
    # The VST3 component has a different install root from the application.
    # CPack also uses this root when generating its uninstall file list.
    set(CPACK_NSIS_VST3_INSTALL_DIRECTORY "$COMMONFILES64")
    set(CPACK_NSIS_DISPLAY_NAME "Voice-to-MIDI")
    set(CPACK_NSIS_PACKAGE_NAME "Voice-to-MIDI ${PROJECT_VERSION}")
    set(CPACK_NSIS_INSTALLED_ICON_NAME "bin\\Voice-to-MIDI.exe")
    set(CPACK_NSIS_ENABLE_UNINSTALL_BEFORE_INSTALL ON)
    set(CPACK_PACKAGE_EXECUTABLES "Voice-to-MIDI" "Voice-to-MIDI")
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set(voice_midi_package_platform linux)
    if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64)$")
        set(voice_midi_package_arch x64)
        set(CPACK_DEBIAN_PACKAGE_ARCHITECTURE amd64)
    elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "^(aarch64|arm64)$")
        set(voice_midi_package_arch arm64)
        set(CPACK_DEBIAN_PACKAGE_ARCHITECTURE arm64)
    else()
        message(FATAL_ERROR "Linux installers currently require x64 or arm64")
    endif()
    set(voice_midi_app_destination bin)
    set(voice_midi_vst3_destination lib/vst3)
    set(voice_midi_docs_destination share/doc/voice-to-midi)
    set(CPACK_GENERATOR "DEB;STGZ")
    set(CPACK_DEBIAN_PACKAGE_NAME voice-to-midi)
    set(CPACK_DEBIAN_PACKAGE_MAINTAINER "Flow State Development")
    set(CPACK_DEBIAN_PACKAGE_SECTION sound)
    set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
    install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/cmake/packaging/voice-to-midi.desktop"
        DESTINATION share/applications COMPONENT Standalone)
else()
    message(FATAL_ERROR "Installers are only configured for macOS, Windows and Linux")
endif()

set(voice_midi_package_targets VoiceMidi_Standalone VoiceMidi_VST3)
set(CPACK_COMPONENTS_ALL Standalone VST3 PackagingDocs)
if(APPLE)
    install(DIRECTORY "$<TARGET_BUNDLE_DIR:VoiceMidi_Standalone>"
        DESTINATION "${voice_midi_app_destination}" USE_SOURCE_PERMISSIONS COMPONENT Standalone)
else()
    install(PROGRAMS "$<TARGET_FILE:VoiceMidi_Standalone>"
        DESTINATION "${voice_midi_app_destination}" COMPONENT Standalone)
endif()
install(DIRECTORY "$<GENEX_EVAL:$<TARGET_PROPERTY:VoiceMidi_VST3,JUCE_PLUGIN_ARTEFACT_FILE>>"
    DESTINATION "${voice_midi_vst3_destination}" USE_SOURCE_PERMISSIONS COMPONENT VST3)
if(TARGET VoiceMidi_AU)
    list(APPEND voice_midi_package_targets VoiceMidi_AU)
    list(APPEND CPACK_COMPONENTS_ALL AU)
    install(DIRECTORY "$<TARGET_BUNDLE_DIR:VoiceMidi_AU>"
        DESTINATION Library/Audio/Plug-Ins/Components USE_SOURCE_PERMISSIONS COMPONENT AU)
endif()
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    # DEB/STGZ create a single payload by default and would otherwise install
    # component ALL, including JUCE's own SDK install rules. Select the three
    # product components explicitly without creating separate binary packages.
    set(CPACK_INSTALL_CMAKE_PROJECTS "")
    foreach(voice_midi_component IN LISTS CPACK_COMPONENTS_ALL)
        list(APPEND CPACK_INSTALL_CMAKE_PROJECTS
            "${CMAKE_CURRENT_BINARY_DIR}" "${PROJECT_NAME}" "${voice_midi_component}" "/")
    endforeach()
endif()
install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/THIRD_PARTY_NOTICES.md"
    "${CMAKE_CURRENT_SOURCE_DIR}/docs/USER_GUIDE.md"
    "${CMAKE_CURRENT_SOURCE_DIR}/release/README.md"
    DESTINATION "${voice_midi_docs_destination}" COMPONENT PackagingDocs)
install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/docs/licenses"
    DESTINATION "${voice_midi_docs_destination}" COMPONENT PackagingDocs)
# Preserve license texts for the codecs, graphics and font code in the pinned
# JUCE modules, rather than shipping only the upstream license index.
foreach(voice_midi_license IN ITEMS
    "juce_audio_formats/codecs/flac/Flac Licence.txt"
    "juce_audio_formats/codecs/oggvorbis/Ogg Vorbis Licence.txt"
    "juce_graphics/image_formats/jpglib/README"
    "juce_graphics/image_formats/pnglib/LICENSE"
    "juce_core/zip/zlib/README"
    "juce_graphics/fonts/harfbuzz/COPYING"
    "juce_graphics/unicode/sheenbidi/LICENSE")
    get_filename_component(voice_midi_license_parent "${voice_midi_license}" DIRECTORY)
    install(FILES "${juce_SOURCE_DIR}/modules/${voice_midi_license}"
        DESTINATION "${voice_midi_docs_destination}/licenses/juce/${voice_midi_license_parent}"
        COMPONENT PackagingDocs)
endforeach()

configure_file("${CMAKE_CURRENT_SOURCE_DIR}/cmake/packaging/version.json.in"
    "${CMAKE_CURRENT_BINARY_DIR}/installer-version.json" @ONLY)
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/installer-version.json"
    DESTINATION "${voice_midi_docs_destination}" COMPONENT PackagingDocs)

set(CPACK_PACKAGE_NAME "Voice-to-MIDI")
set(CPACK_PACKAGE_VENDOR "Flow State Development")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_PACKAGE_VERSION_MAJOR "${PROJECT_VERSION_MAJOR}")
set(CPACK_PACKAGE_VERSION_MINOR "${PROJECT_VERSION_MINOR}")
set(CPACK_PACKAGE_VERSION_PATCH "${PROJECT_VERSION_PATCH}")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Local monophonic voice-to-MIDI composition plugin and Standalone")
set(CPACK_PACKAGE_INSTALL_DIRECTORY "Voice-to-MIDI")
set(CPACK_PACKAGE_INSTALL_REGISTRY_KEY "Voice-to-MIDI")
set(voice_midi_package_name "Voice-to-MIDI-${PROJECT_VERSION}-${voice_midi_package_platform}-${voice_midi_package_arch}")
set(CPACK_PACKAGE_FILE_NAME "${voice_midi_package_name}")
set(CPACK_PACKAGE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/installers")
# This notice does not select a product license or present CMake's default
# license as if it licensed this product.
set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_CURRENT_SOURCE_DIR}/cmake/packaging/NOTICE.txt")
set(CPACK_RESOURCE_FILE_README "${CMAKE_CURRENT_SOURCE_DIR}/cmake/packaging/NOTICE.txt")
set(CPACK_RESOURCE_FILE_WELCOME "${CMAKE_CURRENT_SOURCE_DIR}/cmake/packaging/NOTICE.txt")
set(CPACK_COMPONENT_PACKAGINGDOCS_REQUIRED TRUE)
set(CPACK_COMPONENT_VST3_REQUIRED TRUE)
set(CPACK_COMPONENT_STANDALONE_DISPLAY_NAME "Standalone application")
set(CPACK_COMPONENT_VST3_DISPLAY_NAME "VST3 plugin")
set(CPACK_COMPONENT_AU_DISPLAY_NAME "Audio Unit plugin")
set(CPACK_COMPONENT_PACKAGINGDOCS_DISPLAY_NAME "User guide and third-party notices")
set(CPACK_PROJECT_CONFIG_FILE "${CMAKE_CURRENT_SOURCE_DIR}/cmake/packaging/PackageConfig.cmake")
set(CPACK_VOICE_MIDI_BUILD_TYPE "${CMAKE_BUILD_TYPE}")
set(CPACK_VOICE_MIDI_MULTI_CONFIG "${CMAKE_CONFIGURATION_TYPES}")
# CPack re-reads generated CMake code. Preserve NSIS backslashes through that
# second parse instead of emitting invalid escape sequences such as \V.
set(CPACK_VERBATIM_VARIABLES TRUE)
include(CPack)

add_custom_target(installers
    COMMAND "${CMAKE_COMMAND}"
        "-DVOICE_MIDI_CPACK=${CMAKE_CPACK_COMMAND}"
        "-DVOICE_MIDI_BUILD_DIR=${CMAKE_CURRENT_BINARY_DIR}"
        "-DVOICE_MIDI_SOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}"
        "-DVOICE_MIDI_PLATFORM=${voice_midi_package_platform}"
        "-DVOICE_MIDI_PACKAGE_NAME=${voice_midi_package_name}"
        "-DVOICE_MIDI_CONFIG=$<CONFIG>"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/packaging/BuildInstallers.cmake"
    DEPENDS ${voice_midi_package_targets}
    COMMENT "Building ${PROJECT_VERSION} installers in release/${voice_midi_package_platform}"
    VERBATIM USES_TERMINAL)

if(BUILD_TESTING AND Python3_Interpreter_FOUND)
    add_test(NAME Integration.Packaging
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/Tests/Integration/PackagingTests.py"
        --cmake "${CMAKE_COMMAND}" --build-dir "${CMAKE_CURRENT_BINARY_DIR}"
        --config "$<CONFIG>" --platform "${voice_midi_package_platform}"
        --version "${PROJECT_VERSION}" --au "$<BOOL:${VOICE_MIDI_ENABLE_AU}>")
    set_tests_properties(Integration.Packaging PROPERTIES TIMEOUT 60)
endif()
