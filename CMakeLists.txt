cmake_minimum_required(VERSION 4.5 FATAL_ERROR)
project(ini DESCRIPTION "INI" VERSION 0.1.0 LANGUAGES CXX)
list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/res/cmake")

if(INI_IMPORT_TEST)
  add_subdirectory(res/import)
  return()
endif()

option(INI_BUILD_TOOLS "Build INI tools" ${PROJECT_IS_TOP_LEVEL})
option(INI_BUILD_TESTS "Build INI tests" ${PROJECT_IS_TOP_LEVEL})
option(INI_INSTALL "Install INI" ${PROJECT_IS_TOP_LEVEL})

add_library(ini lib/ini.cpp)
target_compile_features(ini PUBLIC cxx_std_23)

target_sources(ini PUBLIC
  FILE_SET headers TYPE HEADERS BASE_DIRS lib FILES lib/ini.hpp
  FILE_SET modules TYPE CXX_MODULES BASE_DIRS lib FILES lib/ini.ccm)

if(BUILD_SHARED_LIBS)
  target_compile_definitions(ini PUBLIC INI_SHARED)
  set_source_files_properties(lib/ini.ccm lib/ini.cpp PROPERTIES COMPILE_DEFINITIONS INI_EXPORTS)
endif()

if(BUILD_SHARED_LIBS AND WIN32)
  configure_file(res/ini.rc.in "${CMAKE_CURRENT_BINARY_DIR}/ini.rc" @ONLY NEWLINE_STYLE LF)
  target_sources(ini PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/ini.rc")
endif()

include(GNUInstallDirs)

target_include_directories(ini PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/lib>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/ini>)

find_package(utf8proc CONFIG QUIET)
if(TARGET utf8proc::utf8proc)
  add_library(ini::utf8proc INTERFACE IMPORTED)
  target_link_libraries(ini::utf8proc INTERFACE utf8proc::utf8proc)
else()
  find_path(UTF8PROC_INCLUDE NAMES utf8proc.h PATH_SUFFIXES utf8proc REQUIRED)
  find_library(UTF8PROC_LIBRARY NAMES utf8proc PATH_SUFFIXES debug REQUIRED)
  add_library(ini::utf8proc UNKNOWN IMPORTED)
  set_target_properties(ini::utf8proc PROPERTIES
    INTERFACE_INCLUDE_DIRECTORIES "${UTF8PROC_INCLUDE}"
    IMPORTED_LOCATION "${UTF8PROC_LIBRARY}")
endif()
target_link_libraries(ini PRIVATE ini::utf8proc)

add_library(ini::ini ALIAS ini)

if(INI_BUILD_TOOLS)
  add_executable(ini-format src/format.cpp)
  target_link_libraries(ini-format PRIVATE ini::ini)
endif()

if(INI_BUILD_TESTS)
  enable_testing()
  include(doctest)
  add_executable(ini-test src/test.cpp)
  target_link_libraries(ini-test PRIVATE ini::ini)
  doctest_add_tests(ini-test)
endif()

if(INI_INSTALL)
  include(CMakePackageConfigHelpers)

  install(TARGETS ini EXPORT ini-targets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    FILE_SET headers DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/ini
    FILE_SET modules DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/ini)

  install(EXPORT ini-targets
    FILE ini-targets.cmake NAMESPACE ini::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/ini
    CXX_MODULES_DIRECTORY cxx-modules)

  configure_package_config_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/res/ini-config.cmake.in"
    "${CMAKE_CURRENT_BINARY_DIR}/ini-config.cmake"
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/ini)

  write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/ini-config-version.cmake"
    VERSION ${PROJECT_VERSION} COMPATIBILITY SameMinorVersion)

  install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/ini-config.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/ini-config-version.cmake"
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/ini)
endif()
