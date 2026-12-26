cmake_minimum_required(VERSION 3.22)

project(LeviaDigitalCompressor VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# macOS Universal Binary support (Intel x86_64 + Apple Silicon arm64)
if (APPLE AND NOT CMAKE_OSX_ARCHITECTURES)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Build macOS Universal binary" FORCE)
endif()

# Options
option(LEVIA_BUILD_TESTS       "Build automated DSP, plugin validation, and UI preview targets" ON)
option(LEVIA_BUILD_STANDALONE  "Build Standalone target (requires audio device SDK / ALSA on Linux)" ON)
option(LEVIA_ENABLE_LTO        "Enable Link-Time Optimization for release builds" ON)
set(JUCE_SOURCE_DIR "" CACHE PATH "Optional local path to JUCE 8 source directory (skips FetchContent)")
set(VST2_SDK_PATH   "" CACHE PATH "Optional path to Steinberg VST2 SDK to enable legacy VST2 (.dll / .vst) format")
set(AAX_SDK_PATH    "" CACHE PATH "Optional path to Avid AAX SDK to enable AAX plugin format")

# --- Acquire JUCE 8.0.9 ---
if (JUCE_SOURCE_DIR AND EXISTS "${JUCE_SOURCE_DIR}/CMakeLists.txt")
    message(STATUS "Using local JUCE from: ${JUCE_SOURCE_DIR}")
    add_subdirectory("${JUCE_SOURCE_DIR}" "${CMAKE_BINARY_DIR}/juce_build" EXCLUDE_FROM_ALL)
else()
    include(FetchContent)
    FetchContent_Declare(
        JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        8.0.9
        GIT_SHALLOW    TRUE
    )
    FetchContent_MakeAvailable(JUCE)
endif()

# --- Determine Enabled Plugin Formats ---
set(LEVIA_FORMATS VST3)
if (APPLE)
    list(APPEND LEVIA_FORMATS AU)
endif()
if (LEVIA_BUILD_STANDALONE)
    list(APPEND LEVIA_FORMATS Standalone)
endif()
if (VST2_SDK_PATH AND EXISTS "${VST2_SDK_PATH}")
    juce_set_vst2_sdk_path("${VST2_SDK_PATH}")
    list(APPEND LEVIA_FORMATS VST)
    message(STATUS "Legacy VST2 (.dll / .vst) format enabled via VST2_SDK_PATH=${VST2_SDK_PATH}")
endif()
if (AAX_SDK_PATH AND EXISTS "${AAX_SDK_PATH}")
    juce_set_aax_sdk_path("${AAX_SDK_PATH}")
    list(APPEND LEVIA_FORMATS AAX)
    message(STATUS "AAX format enabled via AAX_SDK_PATH=${AAX_SDK_PATH}")
endif()

# --- Core Plugin Sources ---
set(LEVIA_DSP_SOURCES
    Source/DSP/DSPUtils.h
    Source/DSP/Detector.h
    Source/DSP/Detector.cpp
    Source/DSP/GainComputer.h
    Source/DSP/GainComputer.cpp
    Source/DSP/TubeStage.h
    Source/DSP/TubeStage.cpp
    Source/DSP/Oversampler.h
    Source/DSP/Oversampler.cpp
    Source/DSP/OutputStage.h
    Source/DSP/OutputStage.cpp
)

set(LEVIA_PARAM_SOURCES
    Source/Parameters/ParameterIDs.h
    Source/Parameters/PresetManager.h
    Source/Parameters/PresetManager.cpp
)

set(LEVIA_UI_SOURCES
    Source/UI/LeviaLookAndFeel.h
    Source/UI/LeviaLookAndFeel.cpp
    Source/UI/VUMeterComponent.h
    Source/UI/VUMeterComponent.cpp
    Source/UI/LevelMeterComponent.h
    Source/UI/LevelMeterComponent.cpp
    Source/UI/ExtendedPanelComponent.h
    Source/UI/ExtendedPanelComponent.cpp
    Source/UI/PluginEditor.h
    Source/UI/PluginEditor.cpp
)

set(LEVIA_PLUGIN_SOURCES
    Source/PluginProcessor.h
    Source/PluginProcessor.cpp
    ${LEVIA_DSP_SOURCES}
    ${LEVIA_PARAM_SOURCES}
    ${LEVIA_UI_SOURCES}
)

# --- Embedded Geometric Sans Fonts (Outfit SemiBold & Light, SIL OFL 1.1) ---
juce_add_binary_data(LeviaFontData
    HEADER_NAME LeviaFontData.h
    NAMESPACE   LeviaFontData
    SOURCES
        Resources/Fonts/Outfit-SemiBold.ttf
        Resources/Fonts/Outfit-Light.ttf
)
set_target_properties(LeviaFontData PROPERTIES POSITION_INDEPENDENT_CODE ON)

# --- Main JUCE Audio Plugin Target ---
juce_add_plugin(LeviaDigitalCompressor
    COMPANY_NAME                "Levia"
    COMPANY_WEBSITE             "https://levia.audio"
    BUNDLE_ID                   "audio.levia.digitalcompressor"
    PLUGIN_MANUFACTURER_CODE    Lvia
    PLUGIN_CODE                 LvDc
    FORMATS                     ${LEVIA_FORMATS}
    PRODUCT_NAME                "Levia Digital Compressor"
    IS_SYNTH                    FALSE
    NEEDS_MIDI_INPUT            FALSE
    NEEDS_MIDI_OUTPUT           FALSE
    IS_MIDI_EFFECT              FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD     FALSE
    VST3_CATEGORIES             "Fx" "Dynamics"
    AU_MAIN_TYPE                "kAudioUnitType_Effect"
    AAX_CATEGORY                "AAX_ePlugInCategory_Dynamics"
)

target_sources(LeviaDigitalCompressor PRIVATE ${LEVIA_PLUGIN_SOURCES})

target_include_directories(LeviaDigitalCompressor PRIVATE Source)

target_compile_definitions(LeviaDigitalCompressor
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_REPORT_JUCE_APP_USAGE=0
        JUCE_MODAL_LOOPS_PERMITTED=0
)

if (MSVC)
    target_compile_definitions(LeviaDigitalCompressor PUBLIC NOMINMAX)
endif()

if (UNIX AND NOT APPLE)
    target_compile_definitions(LeviaDigitalCompressor PUBLIC
        JUCE_USE_XRANDR=0
        JUCE_USE_XINERAMA=0
        JUCE_USE_XCURSOR=0
    )
endif()

target_link_libraries(LeviaDigitalCompressor
    PRIVATE
        LeviaFontData
        juce::juce_audio_processors
        juce::juce_dsp
        juce::juce_gui_extra
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)

# High-speed real-time math optimizations while preserving IEEE NaN/Inf detection (std::isfinite)
if (MSVC)
    target_compile_options(LeviaDigitalCompressor PRIVATE $<$<CONFIG:Release>:/O2 /Oi /Ot>)
else()
    target_compile_options(LeviaDigitalCompressor PRIVATE $<$<CONFIG:Release>:-fno-math-errno -fno-trapping-math>)
endif()

if (LEVIA_BUILD_STANDALONE)
    target_link_libraries(LeviaDigitalCompressor PRIVATE juce::juce_audio_utils)
endif()

if (LEVIA_ENABLE_LTO)
    target_link_libraries(LeviaDigitalCompressor PUBLIC juce::juce_recommended_lto_flags)
endif()

# --- Optional Automated Verification & UI Preview Targets ---
if (LEVIA_BUILD_TESTS)
    enable_testing()

    function(levia_configure_test_target tgt)
        target_include_directories(${tgt} PRIVATE
            Source
            $<TARGET_PROPERTY:LeviaDigitalCompressor,INCLUDE_DIRECTORIES>
        )
        target_compile_definitions(${tgt} PRIVATE
            $<TARGET_PROPERTY:LeviaDigitalCompressor,COMPILE_DEFINITIONS>
        )
        target_link_libraries(${tgt} PRIVATE LeviaDigitalCompressor)
    endfunction()

    # 1. Standalone DSP Verification Suite
    add_executable(LeviaDSPTests Tests/DSPVerificationTests.cpp)
    levia_configure_test_target(LeviaDSPTests)
    add_test(NAME LeviaDSPTests COMMAND LeviaDSPTests)

    # 2. Pluginval-style Strictness-10 Processor Validation & CPU Benchmark Suite
    add_executable(LeviaPluginValidation Tests/PluginValidationTests.cpp)
    levia_configure_test_target(LeviaPluginValidation)
    add_test(NAME LeviaPluginValidation COMMAND LeviaPluginValidation)

    # 3. Headless Software Renderer for Visual Verification of the Real JUCE PluginEditor
    add_executable(LeviaRenderUIPreview Tests/RenderUIPreview.cpp)
    levia_configure_test_target(LeviaRenderUIPreview)
endif()
