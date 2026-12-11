cmake_minimum_required(VERSION 3.22)

# Universal Binary macOS (Apple Silicon M1/M2/M3/M4 + Intel)
if(APPLE)
    if(NOT CMAKE_OSX_DEPLOYMENT_TARGET)
        set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS deployment target")
    endif()
    if(NOT CMAKE_OSX_ARCHITECTURES)
        set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "macOS Universal architectures")
    endif()
endif()

project(MeowSuite VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Utilise un dossier JUCE local s'il est present, sinon telecharge JUCE 9.0.7 automatiquement
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/JUCE/CMakeLists.txt")
    add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/JUCE" EXCLUDE_FROM_ALL)
else()
    include(FetchContent)
    FetchContent_Declare(
        JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 9.0.7
        GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable(JUCE)
endif()

function(add_meow_plugin target_name folder_name plugin_display_name plugin_code plugin_desc)
    set(vst3_cats ${ARGN})

    juce_add_plugin(${target_name}
        COMPANY_NAME "MEOW"
        BUNDLE_ID "com.meow.${target_name}"
        IS_SYNTH FALSE
        NEEDS_MIDI_INPUT FALSE
        NEEDS_MIDI_OUTPUT FALSE
        IS_MIDI_EFFECT FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS FALSE
        COPY_PLUGIN_AFTER_BUILD FALSE
        PLUGIN_MANUFACTURER_CODE Meow
        PLUGIN_CODE ${plugin_code}
        FORMATS VST3 AU
        PRODUCT_NAME "${target_name}"
        PLUGIN_NAME "${plugin_display_name}"
        DESCRIPTION "${plugin_desc}"
        VST3_CATEGORIES ${vst3_cats}
        AU_MAIN_TYPE kAudioUnitType_Effect
        AU_SANDBOX_SAFE TRUE
        NEEDS_WEB_BROWSER FALSE
        NEEDS_CURL FALSE
    )

    juce_generate_juce_header(${target_name})

    target_sources(${target_name}
        PRIVATE
            "${folder_name}/Source/PluginProcessor.cpp"
            "${folder_name}/Source/PluginProcessor.h"
            "${folder_name}/Source/PluginEditor.cpp"
            "${folder_name}/Source/PluginEditor.h"
    )

    target_include_directories(${target_name}
        PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}/MeowShared"
    )

    target_compile_definitions(${target_name}
        PUBLIC
            JUCE_STRICT_REFCOUNTEDPOINTER=1
            JUCE_VST3_CAN_REPLACE_VST2=0
            JUCE_WEB_BROWSER=0
            JUCE_USE_CURL=0
    )

    target_link_libraries(${target_name}
        PRIVATE
            juce::juce_audio_utils
            juce::juce_dsp
            juce::juce_gui_extra
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_lto_flags
    )
endfunction()

# Les 7 plugins de la SUITE MEOW
add_meow_plugin(MeowEq       MeowEq       "MEOW EQ"       Meq1 "MEOW Parametric and Linear Phase EQ"            Fx EQ)
add_meow_plugin(MeowComp     MeowComp     "MEOW COMP"     Mcp1 "MEOW Multi-Character VCA/Opto Compressor"       Fx Dynamics)
add_meow_plugin(MeowSpectrum MeowSpectrum "MEOW SPECTRUM" Mspc "MEOW Real-Time FFT Spectrum Analyzer"           Fx Analyzer)
add_meow_plugin(MeowLimiter  MeowLimiter  "MEOW LIMITER"  Mlm1 "MEOW True Peak Mastering Limiter"               Fx Dynamics Mastering)
add_meow_plugin(MeowClipper  MeowClipper  "MEOW CLIPPER"  Mcl1 "MEOW Oversampled Soft/Hard Clipper"             Fx Distortion Mastering)
add_meow_plugin(MeowDeEsser  MeowDeEsser  "MEOW DE-ESSER" Mds1 "MEOW Intelligent Split/Wideband De-Esser"       Fx Dynamics)
add_meow_plugin(MeowGate     MeowGate     "MEOW GATE"     Mgt1 "MEOW Precision Noise Gate / Expander / Ducker"  Fx Dynamics)
