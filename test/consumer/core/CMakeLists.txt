cmake_minimum_required(VERSION 3.20)
project(wjr_core_consumer LANGUAGES CXX)

set(CMAKE_DISABLE_FIND_PACKAGE_fmt TRUE)
set(CMAKE_DISABLE_FIND_PACKAGE_CpuFeatures TRUE)
set(_WJR_PREFIX_BEFORE "${CMAKE_PREFIX_PATH}")
find_package(wjr CONFIG REQUIRED COMPONENTS core OPTIONAL_COMPONENTS wjr_unavailable)
if(wjr_wjr_unavailable_FOUND)
    message(FATAL_ERROR "An unavailable optional component was reported as found.")
endif()

if(WJR_TEST_CORE_ONLY_INSTALL)
    find_package(wjr QUIET CONFIG)
    if(wjr_FOUND OR NOT wjr_NOT_FOUND_MESSAGE MATCHES "COMPONENTS core")
        message(FATAL_ERROR "The core-only package did not diagnose full-package discovery.")
    endif()
endif()
find_package(wjr CONFIG REQUIRED COMPONENTS core)

foreach(_WJR_MODULE IN ITEMS config assert iterator memory ring_buffer)
    if(NOT TARGET wjr::${_WJR_MODULE})
        message(FATAL_ERROR "Missing WJR core target wjr::${_WJR_MODULE}.")
    endif()
endforeach()

enable_testing()

add_executable(wjr_portable_consumer ../portable.cpp)
target_link_libraries(wjr_portable_consumer PRIVATE wjr::ring_buffer wjr::memory)
add_test(NAME wjr_portable_consumer COMMAND wjr_portable_consumer)
file(GENERATE
    OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/portable-options-$<CONFIG>-$<COMPILE_LANGUAGE>.cmake"
    CONTENT "set(WJR_OPTIONS [==[$<TARGET_PROPERTY:wjr_portable_consumer,COMPILE_OPTIONS>]==])
include([==[${CMAKE_CURRENT_SOURCE_DIR}/../check_portable.cmake]==])
"
    TARGET wjr_portable_consumer
)
add_test(NAME wjr_portable_options
    COMMAND ${CMAKE_COMMAND}
    -P "${CMAKE_CURRENT_BINARY_DIR}/portable-options-$<CONFIG>-CXX.cmake"
)

foreach(component IN ITEMS np tbb simd_xsimd np_cblas)
    string(TOUPPER "${component}" test_suffix)
    if(WJR_TEST_${test_suffix})
        find_package(wjr CONFIG REQUIRED COMPONENTS core "${component}")
        find_package(wjr CONFIG REQUIRED COMPONENTS core "${component}")
        add_executable(wjr_core_${component}_consumer "../${component}.cpp")
        target_link_libraries(wjr_core_${component}_consumer PRIVATE wjr::${component})
        add_test(NAME wjr_core_${component}_consumer COMMAND wjr_core_${component}_consumer)
    endif()
endforeach()

if(TARGET wjr::wjr OR TARGET wjr::json OR TARGET wjr::biginteger OR
   TARGET fmt::fmt OR TARGET CpuFeatures::cpu_features)
    message(FATAL_ERROR "WJR core imported a full-build target or dependency.")
endif()
if(NOT "${CMAKE_PREFIX_PATH}" STREQUAL "${_WJR_PREFIX_BEFORE}")
    message(FATAL_ERROR "Finding WJR core changed the consumer's CMAKE_PREFIX_PATH.")
endif()
