cmake_minimum_required(VERSION 3.20)
set(WJR_VERSION 0.2.0)
project(wjr VERSION ${WJR_VERSION} LANGUAGES CXX)
include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

if(NOT(CMAKE_SIZEOF_VOID_P EQUAL 8))
   message(FATAL_ERROR "Not support non 64-bit currently, CMake will exit.")
endif()

if(CMAKE_SYSTEM_PROCESSOR MATCHES "(x86)|(X86)|(amd64)|(AMD64)")
   set(WJR_ARCH x86)
   message(STATUS "Target architecture: x86")
else()
   message(WARNING "Target architecture: ${CMAKE_SYSTEM_PROCESSOR} is not tested.")
endif()

if(NOT CMAKE_BUILD_TYPE)
   set(CMAKE_BUILD_TYPE "Release" CACHE STRING
      "Choose the type of build, options are: Debug Release RelWithDebInfo MinSizeRel."
      FORCE)
endif()

option(WJR_BUILD_CORE_ONLY "Build only the portable foundation and explicitly enabled optional modules." OFF)
if(NOT WJR_BUILD_CORE_ONLY)
   include(CheckLanguage)
   check_language(ASM_NASM)

   if(CMAKE_ASM_NASM_COMPILER)
      option(WJR_ENABLE_ASSEMBLY "Link with assembly by using NASM." ON)
   else()
      option(WJR_ENABLE_ASSEMBLY "Link with assembly by using NASM." OFF)
   endif()
endif()

option(WJR_DISABLE_EXCEPTIONS "Disable exceptions." OFF)
option(WJR_PUBLIC_FLAGS "Set compile flags as public. Useful in tests" OFF)
option(WJR_LIGHT_ASSERT "Use lightweight assertions." OFF)
option(WJR_MINIMAL_ASSERT "Terminate failed assertions without diagnostic arguments." OFF)
option(WJR_BUILD_TESTS "Build tests." OFF)
option(WJR_ENABLE_TEST_SHARDING "Run the main unit tests in two GoogleTest shards." OFF)
option(WJR_BUILD_BENCHMARKS "Build benchmarks." OFF)
option(WJR_ENABLE_XSIMD "Enable the experimental xsimd backend module." OFF)
option(WJR_ENABLE_ASSERT_BACKTRACE "Enable assert backtrace." OFF)
option(WJR_ENABLE_ASAN "Enable AddressSanitizer." OFF)
option(WJR_ENABLE_NP "Enable the experimental tensor data model." OFF)
option(WJR_ENABLE_NP_CBLAS "Enable the optional OpenBLAS LP64 tensor adapter." OFF)
option(WJR_ENABLE_TBB "Enable the optional prebuilt oneTBB chunk adapter." OFF)
option(WJR_ENABLE_MIMALLOC "Enable explicit allocators using an installed mimalloc package." OFF)
if(WJR_BUILD_CORE_ONLY AND WJR_BUILD_BENCHMARKS)
   message(FATAL_ERROR "The benchmarks target requires the full WJR build.")
endif()
if(WJR_ENABLE_NP_CBLAS AND NOT WJR_ENABLE_NP)
   message(FATAL_ERROR "WJR_ENABLE_NP_CBLAS requires WJR_ENABLE_NP=ON.")
endif()

if(WJR_ENABLE_ASAN)
   include(CheckIncludeFileCXX)
   check_include_file_cxx("sanitizer/asan_interface.h" WJR_HAVE_ASAN_INTERFACE_H)
   if(NOT WJR_HAVE_ASAN_INTERFACE_H)
      message(WARNING "WJR_ENABLE_ASAN is ON but <sanitizer/asan_interface.h> was not found. "
                      "AddressSanitizer will be disabled.")
      set(WJR_ENABLE_ASAN OFF CACHE BOOL "" FORCE)
   endif()
endif()

set(WJR_DEBUG_LEVEL_DEBUG "1" CACHE STRING "Debug level in debug mode(default = 1).")
set(WJR_DEBUG_LEVEL_RELEASE "0" CACHE STRING "Debug level in release mode(default = 0).")

if(WJR_DISABLE_EXCEPTIONS)
   message(STATUS "Disable exceptions.")
endif()

if(NOT CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
   option(WJR_ENABLE_INSTALL "Enable install rule" OFF)
else()
   option(WJR_ENABLE_INSTALL "Enable install rule" ON)
endif()

option(WJR_ENABLE_COVERAGE "Enable coverage for tests." OFF)

list(APPEND CMAKE_MODULE_PATH ${CMAKE_CURRENT_LIST_DIR}/cmake)
include(wjrBuildOptions)

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/bin)

#
# third-party
#
if(WJR_ENABLE_INSTALL)
   set(FMT_INSTALL ON)
   set(ENABLE_INSTALL ON)
endif()

if(NOT WJR_BUILD_CORE_ONLY)
   if(NOT TARGET fmt::fmt)
      find_package(fmt 11.2.1 EXACT QUIET CONFIG)
   endif()

   if(NOT TARGET fmt::fmt)
      set(FMT_TEST OFF CACHE BOOL "Disable fmt tests")
      add_subdirectory(third-party/fmt)
   endif()
endif()

include(FetchContent)

#
# initialize flags
# todo : More SIMD flags for MSVC.
#
set(WJR_INCLUDE_DIR ${PROJECT_SOURCE_DIR}/include)
set(WJR_LIB_DIR ${PROJECT_SOURCE_DIR}/src)

if(NOT WJR_BUILD_CORE_ONLY AND WJR_ENABLE_ASSEMBLY AND WJR_ARCH)
   enable_language(ASM_NASM)

   set(CMAKE_ASM_NASM_SOURCE_FILE_EXTENSIONS asm)
   set(CMAKE_ASM_FLAGS "${CMAKE_ASM_FLAGS} -x assembler-with-cpp")

   set(WJR_ENABLE_ARCH_ASSEMBLY ON)
   list(APPEND WJR_COMPILE_DEFINITIONS WJR_ENABLE_ASSEMBLY)
   message(STATUS "Enable assembly : ASM_NASM")
endif()

include(wjrHelpers)

set_property(GLOBAL PROPERTY WJR_ALL_TARGETS "")
set(WJR_CORE_TARGETS wjr-config wjr-isa wjr-assert wjr-iterator wjr-memory wjr-ring_buffer)

#
# library : preprocessor
#

#
# library : config
#
add_subdirectory(src/config)

if(WJR_ENABLE_MIMALLOC)
   add_subdirectory(src/allocators/mimalloc)
endif()

if(WJR_ENABLE_NP)
   add_subdirectory(src/np)
endif()
if(WJR_ENABLE_NP_CBLAS)
   add_subdirectory(src/np/cblas)
endif()

if(WJR_ENABLE_XSIMD)
   add_subdirectory(src/simd)
endif()

#
# library : utility
#
add_subdirectory(src/utility)

if(WJR_ENABLE_TBB)
   add_subdirectory(src/concurrency/tbb)
endif()

#
# library : iterator
#
add_subdirectory(src/iterator)

#
# library : arch
#
if(NOT WJR_BUILD_CORE_ONLY)
   add_subdirectory(src/arch)
endif()

#
# library : memory
#
add_subdirectory(src/memory)

if(NOT WJR_BUILD_CORE_ONLY)
   add_subdirectory(src/math)
   add_subdirectory(src/format)
   add_subdirectory(src/biginteger)
   add_subdirectory(src/json)
endif()

#
# library : container
#
add_subdirectory(src/container)

#
# library : wjr
#
if(NOT WJR_BUILD_CORE_ONLY)
   wjr_cc_library(
      NAME
      wjr

      DEPS
      wjr::json
      wjr::ring_buffer

      FINAL
   )
endif()

# Build tests
if(WJR_BUILD_TESTS)
   message(STATUS "Build tests.")

   enable_testing()
   if(WJR_BUILD_CORE_ONLY)
      add_executable(tests test/consumer/portable.cpp)
      target_link_libraries(tests PRIVATE wjr::ring_buffer wjr::memory)
      add_test(NAME wjr_core_smoke COMMAND tests)
   else()
      add_subdirectory(test)
   endif()
endif()

# Build benchmarks
if(WJR_BUILD_BENCHMARKS)
   message(STATUS "Build benchmarks.")

   add_subdirectory(benchmarks)
endif()

# install
if(WJR_ENABLE_INSTALL)
   list(APPEND SYSTEM_INSTALL_DIRS "/usr/local" "/usr" "/opt/" "/opt/local" "c:/Program Files/${PROJECT_NAME}")

   if(NOT(DEFINED CMAKE_INSTALL_PREFIX OR CMAKE_INSTALL_PREFIX IN_LIST SYSTEM_INSTALL_DIRS))
      message(WARNING "\
  The default and system-level install directories are unsupported except in LTS \
  releases of wjr.  Please set CMAKE_INSTALL_PREFIX to install WJR in your \
  source or build tree directly.\
    ")
   endif()

   install(EXPORT ${PROJECT_NAME}CoreTargets
      DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/${PROJECT_NAME}"
   )
   if(NOT WJR_BUILD_CORE_ONLY)
      install(EXPORT ${PROJECT_NAME}Targets
         DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/${PROJECT_NAME}"
      )
   endif()

   configure_package_config_file(
      cmake/wjrConfig.cmake.in
      "${PROJECT_BINARY_DIR}/${PROJECT_NAME}Config.cmake"
      INSTALL_DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/${PROJECT_NAME}"
   )

   install(FILES "${PROJECT_BINARY_DIR}/${PROJECT_NAME}Config.cmake"
      DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/${PROJECT_NAME}"
   )

   if(WJR_VERSION)
      write_basic_package_version_file(
         "${PROJECT_BINARY_DIR}/${PROJECT_NAME}ConfigVersion.cmake"
         COMPATIBILITY ExactVersion
      )

      install(FILES "${PROJECT_BINARY_DIR}/${PROJECT_NAME}ConfigVersion.cmake"
         DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/${PROJECT_NAME}"
      )
   endif() # wjr_VERSION

   install(DIRECTORY include/wjr
      DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
      FILES_MATCHING
      PATTERN "*.hpp"
   )

   get_property(WJR_ALL_TARGETS GLOBAL PROPERTY WJR_ALL_TARGETS)

   # generate a file include all alias libraries
   file(WRITE "${PROJECT_BINARY_DIR}/${PROJECT_NAME}Alias.cmake" "# Generated by CMake\n\n")

   foreach(NAME IN LISTS WJR_ALL_TARGETS)
      if(NAME STREQUAL "wjr")
         set(TARGET_NAME "wjr")
      else()
         set(TARGET_NAME "wjr-${NAME}")
      endif()

      file(APPEND "${PROJECT_BINARY_DIR}/${PROJECT_NAME}Alias.cmake"
         "if(TARGET ${TARGET_NAME} AND NOT TARGET wjr::${NAME})\n  add_library(wjr::${NAME} ALIAS ${TARGET_NAME})\nendif()\n")
   endforeach()

   install(FILES "${PROJECT_BINARY_DIR}/${PROJECT_NAME}Alias.cmake"
      DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/${PROJECT_NAME}"
   )
endif() # WJR_ENABLE_INSTALL
