# Pure C++20 DSP: no JUCE, no allocation after prepare(). Tested without any framework code.
add_library(dspws_dsp STATIC
    Gain.cpp)
add_library(dspws::dsp ALIAS dspws_dsp)

target_include_directories(dspws_dsp PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_compile_features(dspws_dsp PUBLIC cxx_std_20)
set_target_properties(dspws_dsp PROPERTIES POSITION_INDEPENDENT_CODE ON)
dspws_set_warnings(dspws_dsp)
