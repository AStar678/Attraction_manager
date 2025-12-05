cmake_minimum_required(VERSION 4.0)
project(untitled3)

set(CMAKE_CXX_STANDARD 20)

# 添加头文件目录，以便找到 httplib.h 和 json.hpp
include_directories(${CMAKE_SOURCE_DIR})

add_executable(untitled3 main.cpp)

# 为 Windows 添加网络库链接 (在 macOS/Linux 上通常不需要)
if(WIN32)
    target_link_libraries(untitled3 ws2_32 wsock32)
endif()
