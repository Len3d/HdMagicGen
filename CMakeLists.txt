cmake_minimum_required(VERSION 3.16)

project(HdMagicGen LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Enable release optimizations (same settings used for the magic-number benchmark)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

add_executable(hd_magic
    hd_magic.cpp
)