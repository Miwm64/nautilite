cmake_minimum_required(VERSION 3.25)

project(nautilite LANGUAGES C)

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)

add_library(nautilite_core STATIC
    src/core/runtime.c
    src/core/process.c

    src/core/internal.h
)

add_library(nautilite::core ALIAS nautilite_core)

target_include_directories(nautilite_core PUBLIC include)

set_target_properties(nautilite_core PROPERTIES
    OUTPUT_NAME nautilite
)

add_executable(nautilite
    src/cli/main.c
)

target_link_libraries(nautilite PRIVATE nautilite::core)

option(BUILD_TESTING "Build tests" OFF)
include(CTest)

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
