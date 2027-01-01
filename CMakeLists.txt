cmake_minimum_required(VERSION 3.22)
project(Crimson VERSION 0.2.0)
set(CMAKE_CXX_STANDARD 17)
include(FetchContent)
FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.4 GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

# the synth
juce_add_plugin(Crimson PRODUCT_NAME "Crimson" PLUGIN_MANUFACTURER_CODE Crmz PLUGIN_CODE Crm1
    FORMATS VST3 AU Standalone IS_SYNTH TRUE NEEDS_MIDI_INPUT TRUE)
target_compile_definitions(Crimson PUBLIC CRIMSON_FX=0)

# its effects on their own, for any mixer track. Both plugins come from the same Plugin.cpp
juce_add_plugin(CrimsonFX PRODUCT_NAME "Crimson FX" COMPANY_NAME "Crimson" PLUGIN_MANUFACTURER_CODE Crmz PLUGIN_CODE Crf1
    FORMATS VST3 AU IS_SYNTH FALSE NEEDS_MIDI_INPUT FALSE VST3_CATEGORIES Fx)
target_compile_definitions(CrimsonFX PUBLIC CRIMSON_FX=1)

foreach(plugin Crimson CrimsonFX)
    target_sources(${plugin} PRIVATE Source/Plugin.cpp)
    target_compile_definitions(${plugin} PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
    target_link_libraries(${plugin} PRIVATE juce::juce_audio_utils juce::juce_dsp PUBLIC juce::juce_recommended_config_flags)
endforeach()

# put the effect next to the synth, so the GitHub download holds both
foreach(format VST3 AU)
    if(TARGET CrimsonFX_${format})
        get_target_property(bundle CrimsonFX_${format} JUCE_PLUGIN_ARTEFACT_FILE)
        get_filename_component(bundleName "${bundle}" NAME)
        add_custom_command(TARGET CrimsonFX_${format} POST_BUILD VERBATIM
            COMMAND ${CMAKE_COMMAND} -E copy_directory "${bundle}" "${CMAKE_BINARY_DIR}/Crimson_artefacts/$<CONFIG>/${format}/${bundleName}")
    endif()
endforeach()
