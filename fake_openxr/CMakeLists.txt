cmake_minimum_required(VERSION 3.10)
project(fake_openxr LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(openxr_loader SHARED fake_openxr.cpp)

target_include_directories(openxr_loader PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

find_library(log-lib log)
target_link_libraries(openxr_loader PRIVATE ${log-lib})

target_compile_options(openxr_loader PRIVATE
    -fvisibility=hidden
    -Wall
    -Wextra
)
