cmake_minimum_required(VERSION 3.22)
project(OCR_RUPTURE VERSION 0.17.7 LANGUAGES C CXX)
# JUCE 9 requires C and C++ to be enabled by the TOP-LEVEL project.
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Standalone DSP verification without JUCE or DAW dependencies.
option(RUPTURE_DSP_ONLY "Build just the platform-independent DSP regression tests" OFF)
if(RUPTURE_DSP_ONLY)
    enable_testing()
    add_executable(RuptureDspTests tests/test_dsp.cpp)
    target_compile_features(RuptureDspTests PRIVATE cxx_std_20)
    add_test(NAME RUPTURE_DSP COMMAND RuptureDspTests)
    add_executable(RuptureControlTests tests/test_controls.cpp)
    target_compile_features(RuptureControlTests PRIVATE cxx_std_20)
    add_test(NAME RUPTURE_CONTROLS COMMAND RuptureControlTests)
    add_executable(RuptureStabilityTests tests/test_stability.cpp)
    target_compile_features(RuptureStabilityTests PRIVATE cxx_std_20)
    add_test(NAME RUPTURE_STABILITY COMMAND RuptureStabilityTests)
    add_executable(AnvilModuleTests tests/test_anvil.cpp)
    target_compile_features(AnvilModuleTests PRIVATE cxx_std_20)
    add_test(NAME ANVIL_MODULES COMMAND AnvilModuleTests)
    add_executable(AnvilMultibandTests tests/test_multiband_phase2.cpp)
    target_compile_features(AnvilMultibandTests PRIVATE cxx_std_20)
    add_test(NAME ANVIL_MULTIBAND_PHASE2 COMMAND AnvilMultibandTests)
    add_executable(AuditionBeatTests tests/test_audition.cpp)
    target_compile_features(AuditionBeatTests PRIVATE cxx_std_20)
    add_test(NAME ANVIL_AUDITION COMMAND AuditionBeatTests)
    add_executable(AnvilAudibleTests tests/test_v09_audible_modes.cpp)
    target_compile_features(AnvilAudibleTests PRIVATE cxx_std_20)
    add_test(NAME ANVIL_AUDIBLE COMMAND AnvilAudibleTests)
    add_executable(AnvilHitIQTests tests/test_hit_iq_phase3.cpp)
    target_compile_features(AnvilHitIQTests PRIVATE cxx_std_20)
    add_test(NAME ANVIL_HIT_IQ_PHASE3 COMMAND AnvilHitIQTests)
    add_executable(AnvilHitAdaptiveTests tests/test_hit_iq_phase4.cpp)
    target_compile_features(AnvilHitAdaptiveTests PRIVATE cxx_std_20)
    add_test(NAME ANVIL_HIT_IQ_PHASE4 COMMAND AnvilHitAdaptiveTests)
    add_executable(AnvilSubForgeTests tests/test_sub_forge_phase5.cpp)
    target_compile_features(AnvilSubForgeTests PRIVATE cxx_std_20)
    add_test(NAME ANVIL_SUB_FORGE_PHASE5 COMMAND AnvilSubForgeTests)
    add_executable(AnvilImpactGuardTests tests/test_impact_guard_phase6.cpp)
    target_compile_features(AnvilImpactGuardTests PRIVATE cxx_std_20)
    add_test(NAME ANVIL_IMPACT_GUARD_PHASE6 COMMAND AnvilImpactGuardTests)
    add_executable(AnvilTruePeakTests tests/test_true_peak_phase6.cpp)
    target_compile_features(AnvilTruePeakTests PRIVATE cxx_std_20)
    add_test(NAME ANVIL_TRUE_PEAK_PHASE6 COMMAND AnvilTruePeakTests)
    add_executable(AnvilResonanceTests tests/test_resonance_surgery_phase7.cpp)
    target_compile_features(AnvilResonanceTests PRIVATE cxx_std_20)
    add_test(NAME ANVIL_RESONANCE_PHASE7 COMMAND AnvilResonanceTests)
    add_executable(AnvilMonitorTests tests/test_monitor_phase8.cpp)
    target_compile_features(AnvilMonitorTests PRIVATE cxx_std_20)
    add_test(NAME ANVIL_MONITOR_PHASE8 COMMAND AnvilMonitorTests)
    add_executable(AnvilReactorVisualTests tests/test_reactor_visual.cpp)
    target_compile_features(AnvilReactorVisualTests PRIVATE cxx_std_20)
    add_test(NAME ANVIL_REACTOR_VISUAL COMMAND AnvilReactorVisualTests)
    add_executable(AnvilGritTests tests/test_sizzle_grit_v172.cpp)
    target_compile_features(AnvilGritTests PRIVATE cxx_std_20)
    add_test(NAME ANVIL_GRIT_LAB COMMAND AnvilGritTests)
    add_executable(AnvilGritPitchLockTests tests/test_grit_pitch_lock_v173.cpp)
    target_compile_features(AnvilGritPitchLockTests PRIVATE cxx_std_20)
    add_test(NAME ANVIL_GRIT_PITCH_LOCK COMMAND AnvilGritPitchLockTests)
    add_executable(AnvilGritReferenceTests tests/test_grit_reference_v174.cpp)
    target_compile_features(AnvilGritReferenceTests PRIVATE cxx_std_20)
    add_test(NAME ANVIL_GRIT_REFERENCE_808 COMMAND AnvilGritReferenceTests)
    add_executable(AnvilParallelSizzleTests tests/test_parallel_sizzle_v175.cpp)
    target_compile_features(AnvilParallelSizzleTests PRIVATE cxx_std_20)
    add_test(NAME ANVIL_PARALLEL_SIZZLE COMMAND AnvilParallelSizzleTests)
    add_executable(AnvilSizzleSourceTests tests/test_sizzle_source_response_v177.cpp)
    target_compile_features(AnvilSizzleSourceTests PRIVATE cxx_std_20)
    add_test(NAME ANVIL_SIZZLE_SOURCE_RESPONSE COMMAND AnvilSizzleSourceTests)
    return()
endif()

# User's standalone can audition an internal beat or a selected WAV without
# changing the plugin into a synth or requiring live microphone monitoring.
# JUCE can be supplied from a local folder. On a machine with an installed
# JUCE CMake package, that will be used automatically. Otherwise CMake fetches
# the public JUCE source during initial configure (internet required).
if(DEFINED JUCE_DIR AND EXISTS "${JUCE_DIR}/CMakeLists.txt")
    add_subdirectory("${JUCE_DIR}" "${CMAKE_BINARY_DIR}/juce")
else()
    find_package(JUCE CONFIG QUIET)
    if(NOT JUCE_FOUND)
        include(FetchContent)
        FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
                                  GIT_TAG 9.0.4 GIT_SHALLOW TRUE)
        FetchContent_MakeAvailable(JUCE)
    endif()
endif()

if(APPLE)
  set(RUPTURE_FORMATS VST3 AU Standalone)
else()
  set(RUPTURE_FORMATS VST3 Standalone)
endif()

juce_add_plugin(OcrRupture
    COMPANY_NAME "OCR Audio"
    BUNDLE_ID "com.ocrplugins.rupture"
    PLUGIN_MANUFACTURER_CODE Orpl
    PLUGIN_CODE Rup1
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    FORMATS ${RUPTURE_FORMATS}
    PRODUCT_NAME "OCR ANVIL X"
    COPY_PLUGIN_AFTER_BUILD FALSE
)

# Every asset is freshly generated with tools/render_hardware_materials.py.
# No original screenshot or cropped artwork is embedded in any binary.
file(GLOB ANVIL_SKIN_ASSETS CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/Assets/Procedural/*.png")
juce_add_binary_data(AnvilArtwork SOURCES ${ANVIL_SKIN_ASSETS})

target_sources(OcrRupture PRIVATE
    src/PluginProcessor.cpp
    src/PluginProcessor.h
    src/PluginEditor.cpp
    src/PluginEditor.h
    src/FactoryPresets.h
    src/dsp/RuptureEngine.h
    src/dsp/AnvilModules.h
    src/dsp/GritTexture.h
    src/dsp/ParallelSizzle.h
    src/dsp/ThreeBandDynamics.h
    src/dsp/AuditionBeat.h
    src/dsp/HitIQ.h
    src/dsp/HitIQAdaptive.h
    src/dsp/SubForge.h
    src/dsp/ImpactGuard.h
    src/dsp/TruePeakMonitor.h
    src/dsp/ResonanceSurgery.h
    src/dsp/MonitorMath.h
    src/dsp/ReactorTelemetry.h
)
target_compile_features(OcrRupture PRIVATE cxx_std_20)
target_compile_definitions(OcrRupture PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
)
target_link_libraries(OcrRupture PRIVATE
    AnvilArtwork
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_gui_extra
    juce::juce_recommended_config_flags
)

option(RUPTURE_BUILD_TESTS "Build independent DSP tests" ON)
if(RUPTURE_BUILD_TESTS)
    enable_testing()
    add_executable(RuptureDspTests tests/test_dsp.cpp)
    target_compile_features(RuptureDspTests PRIVATE cxx_std_20)
    add_test(NAME RUPTURE_DSP COMMAND RuptureDspTests)
    add_executable(RuptureControlTests tests/test_controls.cpp)
    target_compile_features(RuptureControlTests PRIVATE cxx_std_20)
    add_test(NAME RUPTURE_CONTROLS COMMAND RuptureControlTests)
    add_executable(RuptureStabilityTests tests/test_stability.cpp)
    target_compile_features(RuptureStabilityTests PRIVATE cxx_std_20)
    add_test(NAME RUPTURE_STABILITY COMMAND RuptureStabilityTests)
    add_executable(AnvilModuleTests tests/test_anvil.cpp)
    target_compile_features(AnvilModuleTests PRIVATE cxx_std_20)
    add_test(NAME ANVIL_MODULES COMMAND AnvilModuleTests)
    add_executable(AnvilMultibandTests tests/test_multiband_phase2.cpp)
    target_compile_features(AnvilMultibandTests PRIVATE cxx_std_20)
    add_test(NAME ANVIL_MULTIBAND_PHASE2 COMMAND AnvilMultibandTests)
    add_executable(AuditionBeatTests tests/test_audition.cpp)
    target_compile_features(AuditionBeatTests PRIVATE cxx_std_20)
    add_test(NAME ANVIL_AUDITION COMMAND AuditionBeatTests)
    add_executable(AnvilAudibleTests tests/test_v09_audible_modes.cpp)
    target_compile_features(AnvilAudibleTests PRIVATE cxx_std_20)
    add_test(NAME ANVIL_AUDIBLE COMMAND AnvilAudibleTests)
    add_executable(AnvilHitIQTests tests/test_hit_iq_phase3.cpp)
    target_compile_features(AnvilHitIQTests PRIVATE cxx_std_20)
    add_test(NAME ANVIL_HIT_IQ_PHASE3 COMMAND AnvilHitIQTests)
    add_executable(AnvilHitAdaptiveTests tests/test_hit_iq_phase4.cpp)
    target_compile_features(AnvilHitAdaptiveTests PRIVATE cxx_std_20)
    add_test(NAME ANVIL_HIT_IQ_PHASE4 COMMAND AnvilHitAdaptiveTests)
    add_executable(AnvilSubForgeTests tests/test_sub_forge_phase5.cpp)
    target_compile_features(AnvilSubForgeTests PRIVATE cxx_std_20)
    add_test(NAME ANVIL_SUB_FORGE_PHASE5 COMMAND AnvilSubForgeTests)
    add_executable(AnvilImpactGuardTests tests/test_impact_guard_phase6.cpp)
    target_compile_features(AnvilImpactGuardTests PRIVATE cxx_std_20)
    add_test(NAME ANVIL_IMPACT_GUARD_PHASE6 COMMAND AnvilImpactGuardTests)
    add_executable(AnvilTruePeakTests tests/test_true_peak_phase6.cpp)
    target_compile_features(AnvilTruePeakTests PRIVATE cxx_std_20)
    add_test(NAME ANVIL_TRUE_PEAK_PHASE6 COMMAND AnvilTruePeakTests)
    add_executable(AnvilResonanceTests tests/test_resonance_surgery_phase7.cpp)
    target_compile_features(AnvilResonanceTests PRIVATE cxx_std_20)
    add_test(NAME ANVIL_RESONANCE_PHASE7 COMMAND AnvilResonanceTests)
    add_executable(AnvilMonitorTests tests/test_monitor_phase8.cpp)
    target_compile_features(AnvilMonitorTests PRIVATE cxx_std_20)
    add_test(NAME ANVIL_MONITOR_PHASE8 COMMAND AnvilMonitorTests)
    add_executable(AnvilGritTests tests/test_sizzle_grit_v172.cpp)
    target_compile_features(AnvilGritTests PRIVATE cxx_std_20)
    add_test(NAME ANVIL_GRIT_LAB COMMAND AnvilGritTests)
    add_executable(AnvilGritPitchLockTests tests/test_grit_pitch_lock_v173.cpp)
    target_compile_features(AnvilGritPitchLockTests PRIVATE cxx_std_20)
    add_test(NAME ANVIL_GRIT_PITCH_LOCK COMMAND AnvilGritPitchLockTests)
    add_executable(AnvilGritReferenceTests tests/test_grit_reference_v174.cpp)
    target_compile_features(AnvilGritReferenceTests PRIVATE cxx_std_20)
    add_test(NAME ANVIL_GRIT_REFERENCE_808 COMMAND AnvilGritReferenceTests)
    add_executable(AnvilParallelSizzleTests tests/test_parallel_sizzle_v175.cpp)
    target_compile_features(AnvilParallelSizzleTests PRIVATE cxx_std_20)
    add_test(NAME ANVIL_PARALLEL_SIZZLE COMMAND AnvilParallelSizzleTests)
    add_executable(AnvilSizzleSourceTests tests/test_sizzle_source_response_v177.cpp)
    target_compile_features(AnvilSizzleSourceTests PRIVATE cxx_std_20)
    add_test(NAME ANVIL_SIZZLE_SOURCE_RESPONSE COMMAND AnvilSizzleSourceTests)
endif()

# Opt-in native APVTS/processor callback probe; requires a complete JUCE toolchain.
option(ANVIL_NATIVE_SIZZLE_PROBE "Build native Sizzle callback diagnostic" OFF)
if(ANVIL_NATIVE_SIZZLE_PROBE)
    juce_add_console_app(AnvilNativeSizzleProbe PRODUCT_NAME "ANVIL X Sizzle Callback Probe")
    target_sources(AnvilNativeSizzleProbe PRIVATE tests/native_sizzle_probe.cpp)
    target_compile_features(AnvilNativeSizzleProbe PRIVATE cxx_std_20)
    target_compile_definitions(AnvilNativeSizzleProbe PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries(AnvilNativeSizzleProbe PRIVATE OcrRupture AnvilArtwork juce::juce_audio_utils juce::juce_dsp juce::juce_gui_extra)
endif()
