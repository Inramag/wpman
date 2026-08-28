cmake_minimum_required(VERSION 3.10)

project(wpman LANGUAGES CXX)

set(CMAKE_CXX_STANDART 17)
set(CMAKE_CXX_STANDART_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/bin)

add_executable(wpman WIN32
  main.cpp

  src/logs.cpp
)

add_subdirectory(cfg)

target_link_libraries(wpman PRIVATE cfg)

target_include_directories(wpman PRIVATE include)
