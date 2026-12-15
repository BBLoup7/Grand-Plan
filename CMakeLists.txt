# Headless build of the Grand Plan simulation core, for tests and the command-line runner.
# The Unreal build compiles the same sources through Source/GrandPlanSim/GrandPlanSim.Build.cs.
cmake_minimum_required(VERSION 3.16)
project(GrandPlanSim CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

file(GLOB GP_SIM_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/Source/GrandPlanSim/Private/*.cpp)
list(FILTER GP_SIM_SOURCES EXCLUDE REGEX ".*GrandPlanSimModule\\.cpp$")

add_library(gp_sim STATIC ${GP_SIM_SOURCES})
target_include_directories(gp_sim PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/Source/GrandPlanSim/Public)
if(MSVC)
  target_compile_options(gp_sim PRIVATE /W4 /WX)
else()
  # -Wshadow matters: Unreal treats shadowed variables as errors.
  target_compile_options(gp_sim PRIVATE -Wall -Wextra -Wshadow -Wconversion -Wno-sign-conversion -Werror)
endif()

set(GP_DATA_DIR ${CMAKE_CURRENT_SOURCE_DIR}/Content/Data)

add_executable(gp_cli Tools/gp_cli.cpp)
target_link_libraries(gp_cli PRIVATE gp_sim)
target_compile_definitions(gp_cli PRIVATE GP_DATA_DIR="${GP_DATA_DIR}")

enable_testing()
add_executable(gp_tests Tests/SimTests.cpp)
target_link_libraries(gp_tests PRIVATE gp_sim)
target_compile_definitions(gp_tests PRIVATE GP_DATA_DIR="${GP_DATA_DIR}")
add_test(NAME sim_tests COMMAND gp_tests)
