cmake_minimum_required(VERSION 3.24)
project(ZPlane VERSION 0.1.0 LANGUAGES C CXX)
if(NOT WIN32)
    message(FATAL_ERROR "P003 host target: Windows x64 only.")
endif()
include(FetchContent)
FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 29396c22c93392d6738e021b83196283d6e4d850)
FetchContent_MakeAvailable(JUCE)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
execute_process(COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/patch_juce_offsets.py" "${juce_SOURCE_DIR}" COMMAND_ERROR_IS_FATAL ANY)
juce_add_plugin(ZPlane
    COMPANY_NAME "125A Systems"
    PLUGIN_MANUFACTURER_CODE A125
    PLUGIN_CODE Zpln
    FORMATS VST3
    PRODUCT_NAME "125A Z-Plane"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Fx Filter)
target_sources(ZPlane PRIVATE host/Plugin.cpp)
target_compile_features(ZPlane PRIVATE cxx_std_23)
target_compile_definitions(ZPlane PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 NOMINMAX WIN32_LEAN_AND_MEAN)
target_link_libraries(ZPlane PRIVATE juce::juce_audio_processors juce::juce_gui_basics juce::juce_recommended_config_flags)

add_library(ZPlaneSyntheticFixture SHARED tests/SyntheticBackend.cpp)
target_compile_features(ZPlaneSyntheticFixture PRIVATE cxx_std_20)
set_target_properties(ZPlaneSyntheticFixture PROPERTIES OUTPUT_NAME "ZPlaneEngine")

# Test executable links the exact production shared-code target; no private data.
add_executable(GuiOracle tests/GuiOracle.cpp)
target_link_libraries(GuiOracle PRIVATE ZPlane juce::juce_recommended_config_flags)
target_include_directories(GuiOracle PRIVATE "${juce_SOURCE_DIR}/modules")
target_compile_features(GuiOracle PRIVATE cxx_std_23)
target_compile_definitions(GuiOracle PRIVATE JUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 NOMINMAX WIN32_LEAN_AND_MEAN)

# Deliberately swapped gain transport fixture, used only for a detecting negative.
add_library(ZPlaneSwapGainFixture SHARED tests/SyntheticBackend.cpp)
target_compile_features(ZPlaneSwapGainFixture PRIVATE cxx_std_20)
target_compile_definitions(ZPlaneSwapGainFixture PRIVATE ZP_TEST_SWAP_GAINS=1)
set_target_properties(ZPlaneSwapGainFixture PROPERTIES OUTPUT_NAME "ZPlaneSwappedGainEngine")

# Portable production-header state framing preflight, including legacy/current formats.
add_executable(StateXmlOracle tests/StateXmlOracle.cpp)
target_include_directories(StateXmlOracle PRIVATE host)
target_compile_features(StateXmlOracle PRIVATE cxx_std_20)
