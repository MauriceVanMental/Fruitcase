# Applies every *.patch file in PATCH_DIR (git diffs, in name order) to the current directory (the fetched JUCE
# checkout). Starts from a clean checkout each time, so switching branches with different patches just works.
# Used as a FetchContent PATCH_COMMAND: cmake -DPATCH_DIR=<dir> -P apply_patch.cmake
find_package(Git REQUIRED)
execute_process(COMMAND "${GIT_EXECUTABLE}" checkout -- . RESULT_VARIABLE rc)
if(NOT rc EQUAL 0)
    message(FATAL_ERROR "Could not reset the checkout before patching")
endif()
file(GLOB patches "${PATCH_DIR}/*.patch")
list(SORT patches)
foreach(patch IN LISTS patches)
    execute_process(COMMAND "${GIT_EXECUTABLE}" apply "${patch}" RESULT_VARIABLE rc)
    if(NOT rc EQUAL 0)
        message(FATAL_ERROR "Could not apply ${patch}")
    endif()
endforeach()
