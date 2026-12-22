# CMake build for the finite difference pricer.
#   fdpricer        : static C++ library (the engine)
#   fdpricer_excel  : shared library for Excel (libfdpricer_excel.dylib on Mac, fdpricer_excel.dll on Windows)
#   fdp_validation  : console program running the validation and convergence study
cmake_minimum_required(VERSION 3.16)
project(FDPricer VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()
# Needed because the static library is linked into a shared library.
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

if(MSVC)
  add_compile_options(/W4)
else()
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

add_library(fdpricer STATIC
  src/Date.cpp
  src/RateCurve.cpp
  src/Model.cpp
  src/Grid.cpp
  src/BoundaryConditions.cpp
  src/LinearSolvers.cpp
  src/CrankNicolsonSolver.cpp
  src/BlackScholes.cpp
  src/Pricer.cpp)
target_include_directories(fdpricer PUBLIC include)

add_library(fdpricer_excel SHARED api/fdpricer_c_api.cpp)
target_include_directories(fdpricer_excel PUBLIC api)
target_link_libraries(fdpricer_excel PRIVATE fdpricer)
# Only the extern "C" functions marked FDP_API are exported.
set_target_properties(fdpricer_excel PROPERTIES CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON)
if(WIN32)
  # Windows: no "lib" prefix, ship the C++ runtime inside the DLL.
  set_target_properties(fdpricer_excel PROPERTIES PREFIX "")
  if(MSVC)
    set_property(TARGET fdpricer_excel PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
  endif()
endif()

add_executable(fdp_validation tests/validation.cpp)
target_link_libraries(fdp_validation PRIVATE fdpricer)
