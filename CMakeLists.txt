# Bilgisayarda (Linux / macOS / Windows-MSYS2 / WSL) simülatör ve testleri derler.
# Pico için derleme Arduino IDE ile yapılır (firmware/ndn_mesh_node).
cmake_minimum_required(VERSION 3.16)
project(ndn_mesh_pico CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

set(CORE_DIR ${CMAKE_SOURCE_DIR}/firmware/ndn_mesh_node/src)
file(GLOB CORE_SOURCES ${CORE_DIR}/ndnmesh/*.cpp)

add_library(ndnmesh STATIC ${CORE_SOURCES})
target_include_directories(ndnmesh PUBLIC ${CORE_DIR})
if(NOT MSVC)
  target_compile_options(ndnmesh PRIVATE -Wall -Wextra -Wshadow)
endif()

add_executable(ndn_sim sim/sim_main.cpp)
target_link_libraries(ndn_sim ndnmesh)

add_executable(ndn_testler tests/test_main.cpp)
target_link_libraries(ndn_testler ndnmesh)

enable_testing()
add_test(NAME birim_testleri COMMAND ndn_testler)
