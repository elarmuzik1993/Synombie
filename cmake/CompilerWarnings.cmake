# Warnings for our own code, as errors; never for JUCE or any other dependency.
#
# synombie_set_warnings(<target>): a target that is all our code (dsp, unit tests): strict warnings,
#   as errors through the target's COMPILE_WARNING_AS_ERROR.
# synombie_add_own_sources(<file>...): records source files of ours that JUCE-dependent targets
#   compile (the engine and ui INTERFACE layers).
# synombie_set_juce_warnings(<target>): a target that compiles JUCE's modules next to our code
#   (the plugin, the engine tests), which links juce::juce_recommended_warning_flags itself:
#   warnings become errors only in our files (its own sources and the recorded ones).
# Dependency headers included by our files never warn: they are SYSTEM (cmake/Dependencies.cmake).
#
# SYNOMBIE_WARNINGS_AS_ERRORS=OFF (or cmake --compile-no-warning-as-error, for the pure targets)
# keeps the warnings but lets the build pass, e.g. to try a newer compiler.

option(SYNOMBIE_WARNINGS_AS_ERRORS "Treat warnings in our own code as errors" ON)

function(synombie_set_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive-)
    else()
        target_compile_options(${target} PRIVATE
            -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion
            -Wnon-virtual-dtor -Wold-style-cast -Woverloaded-virtual -Wdouble-promotion)
    endif()
    set_target_properties(${target} PROPERTIES COMPILE_WARNING_AS_ERROR ${SYNOMBIE_WARNINGS_AS_ERRORS})
endfunction()

function(synombie_add_own_sources)
    foreach(file IN LISTS ARGN)
        cmake_path(ABSOLUTE_PATH file BASE_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" NORMALIZE)
        set_property(GLOBAL APPEND PROPERTY SYNOMBIE_OWN_SOURCES "${file}")
    endforeach()
endfunction()

function(synombie_set_juce_warnings target)
    if(NOT SYNOMBIE_WARNINGS_AS_ERRORS)
        return()
    endif()

    get_target_property(target_dir ${target} SOURCE_DIR)
    get_target_property(direct ${target} SOURCES)
    set(own "")
    foreach(file IN LISTS direct)
        cmake_path(ABSOLUTE_PATH file BASE_DIRECTORY "${target_dir}" NORMALIZE)
        # Ours: in the source tree, but not a dependency clone or a generated file.
        cmake_path(IS_PREFIX PROJECT_SOURCE_DIR "${file}" NORMALIZE ours)
        cmake_path(IS_PREFIX PROJECT_BINARY_DIR "${file}" NORMALIZE generated)
        set(dependency FALSE)
        if(CPM_SOURCE_CACHE)
            cmake_path(IS_PREFIX CPM_SOURCE_CACHE "${file}" NORMALIZE dependency)
        endif()
        if(ours AND NOT generated AND NOT dependency)
            list(APPEND own "${file}")
        endif()
    endforeach()
    get_property(layers GLOBAL PROPERTY SYNOMBIE_OWN_SOURCES)
    list(APPEND own ${layers})

    # Source properties live in a directory scope: set them where the target is defined. Files
    # the target does not compile are unaffected.
    set_source_files_properties(${own} TARGET_DIRECTORY ${target}
        PROPERTIES COMPILE_OPTIONS "$<IF:$<CXX_COMPILER_ID:MSVC>,/WX,-Werror>")
endfunction()
