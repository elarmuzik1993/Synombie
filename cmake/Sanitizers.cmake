# Applies DSPWS_SANITIZERS to every target configured after this file, third-party ones included:
# ThreadSanitizer in particular reports false positives unless everything is instrumented.
#
# Supported combinations (the CI matrix uses only these):
#   address;undefined  Clang or GCC on Linux, AppleClang on macOS
#   thread             Clang or GCC on Linux, AppleClang on macOS; never together with address
# MSVC supports only address (/fsanitize=address); it is not wired up yet (docs/ROADMAP.md).

if(NOT DSPWS_SANITIZERS)
    return()
endif()

if(MSVC)
    message(FATAL_ERROR "DSPWS_SANITIZERS is not supported with MSVC yet")
endif()

if("thread" IN_LIST DSPWS_SANITIZERS AND "address" IN_LIST DSPWS_SANITIZERS)
    message(FATAL_ERROR "ThreadSanitizer and AddressSanitizer cannot be combined")
endif()

list(JOIN DSPWS_SANITIZERS "," _dspws_san)
message(STATUS "Sanitizers: ${_dspws_san}")

add_compile_options(-fsanitize=${_dspws_san} -fno-omit-frame-pointer -fno-sanitize-recover=all -g)
add_link_options(-fsanitize=${_dspws_san})
