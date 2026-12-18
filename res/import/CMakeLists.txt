# Import Test
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")

find_package(ini CONFIG REQUIRED
  PATHS "${CMAKE_BINARY_DIR}/../install/lib/cmake/ini"
  NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH)

add_executable(ini-import-legacy main.cpp)
target_link_libraries(ini-import-legacy PRIVATE ini::ini)

add_executable(ini-import-module main.cpp)
target_link_libraries(ini-import-module PRIVATE ini::ini)
target_compile_definitions(ini-import-module PRIVATE INI_IMPORT_TEST_MODULES)
