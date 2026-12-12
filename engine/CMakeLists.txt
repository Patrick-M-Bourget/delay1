# The DSP Engine: plain C++. It includes and links nothing of JUCE's (tests/CMakeLists.txt checks it).
add_compile_options(${delay1_compile_options})
add_library(delay1_engine STATIC
    src/Engine.cpp
    src/Settings.cpp
    src/Tap.cpp
)
add_library(delay1::engine ALIAS delay1_engine)

target_include_directories(delay1_engine PUBLIC include PRIVATE src)
target_compile_features(delay1_engine PUBLIC cxx_std_20)
# plugkit's shared Engine pieces: the Smoother, the run grid, subnormal flushing, the settings hand-off and the
# units. Public, as a plugin's Engine headers usually read plugkit's types.
target_link_libraries(delay1_engine PUBLIC plugkit::dsp)

if(MSVC)
    target_compile_options(delay1_engine PRIVATE /W4)
else()
    target_compile_options(delay1_engine PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion)
endif()
set_target_properties(delay1_engine PROPERTIES POSITION_INDEPENDENT_CODE ON)
