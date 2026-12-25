# Pure C++20 DSP: no JUCE, no allocation after prepare(). Tested without any framework code.
add_library(synombie_dsp STATIC
    Adsr.cpp
    Delay.cpp
    Drive.cpp
    Filter.cpp
    Gain.cpp
    Limiter.cpp
    Reverb.cpp
    SignalPath.cpp
    VoicePool.cpp
    Wavetable.cpp
    WavetableOscillator.cpp)
add_library(synombie::dsp ALIAS synombie_dsp)

target_include_directories(synombie_dsp PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_compile_features(synombie_dsp PUBLIC cxx_std_20)
set_target_properties(synombie_dsp PROPERTIES POSITION_INDEPENDENT_CODE ON)
synombie_set_warnings(synombie_dsp)
