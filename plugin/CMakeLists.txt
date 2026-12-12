# The Plugin Shell: the JUCE layer around the DSP Engine. JUCE is fetched in the root CMakeLists.txt, before plugkit.
# Its CLAP, linking, stripping and signing are plugkit's (plugkit's README.md, "Building a plugin").

# clap-juce-extensions at the commit plugkit pins, with plugkit's patch, for clap_juce_extensions_plugin() below.
plugkit_fetch_clap_juce_extensions()
add_compile_options(${delay1_compile_options})

# The codes and IDs are permanent once released: hosts find the plugin and its sessions by them.
juce_add_plugin(delay1
    PRODUCT_NAME "delay1"
    COMPANY_NAME "Patrick Bourget"
    BUNDLE_ID "com.pbourget.delay1"
    PLUGIN_MANUFACTURER_CODE Pmbg
    PLUGIN_CODE Dl01
    FORMATS VST3 AU AAX Standalone
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    VST3_CATEGORIES Fx
    AU_MAIN_TYPE kAudioUnitType_Effect
    AAX_CATEGORY AAX_ePlugInCategory_Effect
    COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(delay1 PRIVATE
    Body.cpp
    Controls.cpp
    Parameters.cpp
    PluginEditor.cpp
    PluginProcessor.cpp
    Visualizer.cpp)

# The Factory Presets, bundled into the plugin: every file in presets/factory, found again at each build
# (CONFIGURE_DEPENDS), so adding or removing one needs no edit here.
file(GLOB delay1_factory_preset_files CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/presets/factory/*.delay1preset")
juce_add_binary_data(delay1_factory_presets
    NAMESPACE FactoryPresets
    HEADER_NAME FactoryPresets.h
    SOURCES ${delay1_factory_preset_files})

# The plugin reads and writes no audio or image file, and opens no web page: every codec and browser JUCE would
# otherwise compile in is off.
target_compile_definitions(delay1 PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_USE_FLAC=0
    JUCE_USE_OGGVORBIS=0
    JUCE_USE_OPUS=0
    JUCE_USE_MP3AUDIOFORMAT=0
    JUCE_USE_WINDOWS_MEDIA_FORMAT=0
    JUCE_USE_WEBP=0)

target_link_libraries(delay1
    PRIVATE
        delay1::engine
        delay1_factory_presets
        juce::juce_audio_utils
        # From the plugin target only, which compiles its sources (plugkit's README.md, "Linking plugkit-ui").
        plugkit::ui
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)

if(DELAY1_LTO)
    target_link_libraries(delay1 PUBLIC juce::juce_recommended_lto_flags)
endif()

clap_juce_extensions_plugin(TARGET delay1
    CLAP_ID "com.pbourget.delay1"
    CLAP_FEATURES audio-effect mono stereo)

# Each format's binary is linked without the code nothing reaches from its entry points; a shipping build
# (DELAY1_STRIP) keeps its debug information beside the bundle (a .dSYM on macOS, a PDB on Windows) and strips the
# binary, which is then signed ad hoc, and the whole bundle after it (plugkit's README.md, "Building a plugin").
plugkit_finish_plugin(delay1 STRIP "${DELAY1_STRIP}")
