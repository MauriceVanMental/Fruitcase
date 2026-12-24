set(FRUITCASE_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND FRUITCASE_FORMATS AU)
endif()

# One codebase, two products. FRUITCASE_IS_INSTRUMENT selects buses and behaviour.
function(fruitcase_add_product target name code is_synth)
    if(is_synth)
        set(vst3_cat Instrument Synth)
        set(au_type kAudioUnitType_MusicDevice)
        set(clap_feat instrument synthesizer)
    else()
        set(vst3_cat Fx)
        set(au_type kAudioUnitType_Effect)
        set(clap_feat audio-effect)
    endif()

    juce_add_plugin(${target}
        PRODUCT_NAME "${name}"
        COMPANY_NAME "Fruitcase"
        ICON_BIG "${PROJECT_SOURCE_DIR}/docs/images/icon.png"
        BUNDLE_ID "org.fruitcase.${target}"
        PLUGIN_MANUFACTURER_CODE Frtc
        PLUGIN_CODE ${code}
        FORMATS ${FRUITCASE_FORMATS}
        IS_SYNTH ${is_synth}
        NEEDS_MIDI_INPUT ${is_synth}
        NEEDS_MIDI_OUTPUT FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS TRUE
        COPY_PLUGIN_AFTER_BUILD FALSE
        VST3_CATEGORIES ${vst3_cat}
        AU_MAIN_TYPE ${au_type})

    target_sources(${target} PRIVATE
        PluginProcessor.cpp
        PluginEditor.cpp
        SlotParameter.cpp
        Trace.cpp
        ../update/UpdateInfo.cpp
        ../update/UpdateChecker.cpp)

    target_compile_definitions(${target} PUBLIC
        FRUITCASE_IS_INSTRUMENT=$<BOOL:${is_synth}>
        FRUITCASE_VERSION="${PROJECT_VERSION}"
        FRUITCASE_TRACE=$<BOOL:${FRUITCASE_TRACE}>
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0)

    target_link_libraries(${target}
        PRIVATE fruitcase_state fruitcase_flhost juce::juce_audio_utils juce::juce_cryptography
        PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

    clap_juce_extensions_plugin(TARGET ${target}
        CLAP_ID "org.fruitcase.${target}"
        CLAP_FEATURES ${clap_feat})

    if(MSVC) # map files let us symbolize crash/hang addresses from users' machines
        foreach(fmt VST3 CLAP Standalone)
            if(TARGET ${target}_${fmt})
                target_link_options(${target}_${fmt} PRIVATE /MAP)
            endif()
        endforeach()
    endif()
endfunction()

fruitcase_add_product(FruitcaseInstrument "Fruitcase Instrument" FcIn TRUE)
fruitcase_add_product(FruitcaseEffect     "Fruitcase Effect"     FcFx FALSE)
