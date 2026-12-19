cmake_minimum_required(VERSION 3.14)

project(ptween VERSION 2.0.0 DESCRIPTION "A small, header-only tweening library" LANGUAGES CXX)

if(CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
  set(PTWEEN_IS_TOP_LEVEL ON)
else()
  set(PTWEEN_IS_TOP_LEVEL OFF)
endif()

option(PTWEEN_BUILD_TESTS "Build the pTween tests" ${PTWEEN_IS_TOP_LEVEL})
option(PTWEEN_BUILD_EXAMPLES "Build the pTween examples" ${PTWEEN_IS_TOP_LEVEL})
option(PTWEEN_INSTALL "Generate the pTween install target" ${PTWEEN_IS_TOP_LEVEL})

include(GNUInstallDirs)

add_library(ptween INTERFACE)
add_library(ptween::ptween ALIAS ptween)
target_include_directories(ptween INTERFACE
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
target_compile_features(ptween INTERFACE cxx_std_17)

if(PTWEEN_BUILD_TESTS)
  enable_testing()
  add_executable(ptween_tests tests/tests.cpp)
  target_link_libraries(ptween_tests PRIVATE ptween::ptween)
  if(MSVC)
    target_compile_options(ptween_tests PRIVATE /W4 /permissive-)
  else()
    target_compile_options(ptween_tests PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Werror)
  endif()
  add_test(NAME ptween_tests COMMAND ptween_tests)
endif()

if(PTWEEN_BUILD_EXAMPLES)
  add_executable(ptween_example examples/basic.cpp)
  target_link_libraries(ptween_example PRIVATE ptween::ptween)
endif()

if(PTWEEN_INSTALL)
  include(CMakePackageConfigHelpers)
  install(TARGETS ptween EXPORT ptweenTargets)
  install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
  install(EXPORT ptweenTargets
    NAMESPACE ptween::
    DESTINATION ${CMAKE_INSTALL_DATADIR}/ptween/cmake)
  configure_package_config_file(cmake/ptweenConfig.cmake.in
    ${CMAKE_CURRENT_BINARY_DIR}/ptweenConfig.cmake
    INSTALL_DESTINATION ${CMAKE_INSTALL_DATADIR}/ptween/cmake)
  write_basic_package_version_file(${CMAKE_CURRENT_BINARY_DIR}/ptweenConfigVersion.cmake
    COMPATIBILITY SameMajorVersion
    ARCH_INDEPENDENT)
  install(FILES
    ${CMAKE_CURRENT_BINARY_DIR}/ptweenConfig.cmake
    ${CMAKE_CURRENT_BINARY_DIR}/ptweenConfigVersion.cmake
    DESTINATION ${CMAKE_INSTALL_DATADIR}/ptween/cmake)
endif()
