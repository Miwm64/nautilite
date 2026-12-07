cmake_minimum_required(VERSION 3.25)
project(nautilite C)

set(CMAKE_C_STANDARD 17)

add_executable(${CMAKE_PROJECT_NAME}
        src/cli/main.c)
