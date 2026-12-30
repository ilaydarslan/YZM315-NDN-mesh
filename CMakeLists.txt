# Bilgisayarda (Linux / macOS / Windows-MSYS2 / WSL) simülatör ve testleri derler.
# Kart için derleme: python tools/derle.py (firmware/ndn_mesh_node).
cmake_minimum_required(VERSION 3.16)
project(ndn_mesh_pico CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

# Dizi taşması, tanımsız davranış gibi hataları çalışırken yakalar (GitHub Actions böyle derler; MinGW'de yok).
option(SANITIZE "Bellek hatası denetimiyle derle" OFF)
if(SANITIZE)
  add_compile_options(-fsanitize=address,undefined -fno-sanitize-recover=all -g)
  add_link_options(-fsanitize=address,undefined)
endif()

set(CORE_DIR ${CMAKE_SOURCE_DIR}/firmware/ndn_mesh_node/src)
file(GLOB CORE_SOURCES CONFIGURE_DEPENDS ${CORE_DIR}/ndnmesh/*.cpp)

add_library(ndnmesh STATIC ${CORE_SOURCES})
target_include_directories(ndnmesh PUBLIC ${CORE_DIR})
if(NOT MSVC)
  target_compile_options(ndnmesh PRIVATE -Wall -Wextra -Wshadow)
endif()

add_executable(ndn_sim sim/sim_main.cpp)
target_link_libraries(ndn_sim ndnmesh)

# tests/test_*.cpp dosyalarının her biri ayrı bir test programıdır; yeni dosya kendiliğinden eklenir.
enable_testing()
file(GLOB TEST_SOURCES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/tests/test_*.cpp)
foreach(source ${TEST_SOURCES})
  get_filename_component(name ${source} NAME_WE)
  add_executable(${name} ${source})
  target_link_libraries(${name} ndnmesh)
  add_test(NAME ${name} COMMAND ${name})
endforeach()
