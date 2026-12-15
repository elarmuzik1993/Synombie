# Applies SYNOMBIE_SANITIZERS to every target configured after this file, third-party ones included:
# ThreadSanitizer in particular reports false positives unless everything is instrumented.
#
# Supported combinations (the CI matrix uses only these):
#   address;undefined  Clang or GCC on Linux, AppleClang on macOS
#   thread             Clang or GCC on Linux, AppleClang on macOS; never together with address
# MSVC supports only address (/fsanitize=address); it is not wired up yet (docs/ROADMAP.md).

if(NOT SYNOMBIE_SANITIZERS)
    return()
endif()

if(MSVC)
    message(FATAL_ERROR "SYNOMBIE_SANITIZERS is not supported with MSVC yet")
endif()

if("thread" IN_LIST SYNOMBIE_SANITIZERS AND "address" IN_LIST SYNOMBIE_SANITIZERS)
    message(FATAL_ERROR "ThreadSanitizer and AddressSanitizer cannot be combined")
endif()

list(JOIN SYNOMBIE_SANITIZERS "," _synombie_san)
message(STATUS "Sanitizers: ${_synombie_san}")

add_compile_options(-fsanitize=${_synombie_san} -fno-omit-frame-pointer -fno-sanitize-recover=all -g)
add_link_options(-fsanitize=${_synombie_san})
