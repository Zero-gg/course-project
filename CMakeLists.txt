cmake_minimum_required(VERSION 3.20)
project(course_project)

set(CMAKE_CXX_STANDARD 20)

if(MINGW)
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -static -static-libgcc -static-libstdc++")
endif()

include_directories(src)

# Главное консольное приложение курсового проекта
add_executable(course_project
        src/main.cpp
        src/source.cpp
        src/source.h
        src/utils.cpp
        src/utils.h
)