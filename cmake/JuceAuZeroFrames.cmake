# Local correction to the pinned JUCE AU wrapper. AUBase caches by sample time;
# rendering zero frames must not make the following positive render look cached.
# Refuse changed vendor input rather than silently patching an unrelated version.
if(APPLE)
    set(voice_midi_au_file "${juce_SOURCE_DIR}/modules/juce_audio_plugin_client/juce_audio_plugin_client_AU_1.mm")
    file(SHA256 "${voice_midi_au_file}" voice_midi_au_hash)
    set(voice_midi_au_original d6b4d9016335df4d92b829bba4d7ca99f60588a0a00b145033befeb66956d095)
    set(voice_midi_au_corrected 69cdf5aec094e9f546088e827b3dfb17cf934d70de4c4eefee7d73a1c7600e13)
    file(READ "${voice_midi_au_file}" voice_midi_au_source)
    set(voice_midi_au_anchor "        lastTimeStamp = inTimeStamp;")
    set(voice_midi_au_replacement "        // Flow State: zero frames must not cache a completed render time.
        if (nFrames == 0)
        {
            ResetRenderTime();
            return noErr;
        }

        lastTimeStamp = inTimeStamp;")
    if(voice_midi_au_hash STREQUAL voice_midi_au_original)
        string(REPLACE "${voice_midi_au_anchor}" "${voice_midi_au_replacement}" voice_midi_au_patched "${voice_midi_au_source}")
        file(WRITE "${voice_midi_au_file}" "${voice_midi_au_patched}")
        file(SHA256 "${voice_midi_au_file}" voice_midi_au_after)
        if(NOT voice_midi_au_after STREQUAL voice_midi_au_corrected)
            message(FATAL_ERROR "Unexpected patched JUCE AU hash")
        endif()
        message(STATUS "Applied pinned JUCE AU zero-frame correction")
    elseif(NOT voice_midi_au_hash STREQUAL voice_midi_au_corrected)
        message(FATAL_ERROR "Unexpected JUCE AU source; review the pinned zero-frame correction")
    endif()
endif()
