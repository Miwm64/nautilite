cmake_minimum_required(VERSION 3.25)

project(nautilite LANGUAGES C)

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)

option(ENABLE_SANITIZERS "Enable sanitizers" OFF)
if(ENABLE_SANITIZERS)
    if(NOT CMAKE_C_COMPILER_ID MATCHES "^(GNU|Clang)$")
        message(FATAL_ERROR "ENABLE_SANITIZERS requires GCC or Clang")
    endif()

    set(sanitizers -fsanitize=address,leak,undefined)
    add_compile_options(${sanitizers} -fno-omit-frame-pointer -fno-sanitize-recover=all)
    add_link_options(${sanitizers})
endif()

add_library(nautilite_core STATIC
    src/core/runtime.c
    src/core/security.c
    src/core/filesystem.c
    src/core/error_pipe.c
    src/core/process.c
    src/core/cgroup.c

    src/core/internal.h
)

set_source_files_properties(src/core/security.c src/core/runtime.c src/core/filesystem.c PROPERTIES COMPILE_DEFINITIONS _GNU_SOURCE)

add_library(nautilite::core ALIAS nautilite_core)

target_include_directories(nautilite_core PUBLIC include)

set_target_properties(nautilite_core PROPERTIES
    OUTPUT_NAME nautilite
)

# https://github.com/cktan/tomlc17 at 93f6a3eedeaeba594cd6b8831222e1e036823142
add_library(tomlc17 STATIC third_party/tomlc17/tomlc17.c)
target_include_directories(tomlc17 PUBLIC third_party/tomlc17)
set_target_properties(tomlc17 PROPERTIES C_CLANG_TIDY "")

add_library(nautilite_config STATIC src/cli/config.c)
target_include_directories(nautilite_config PUBLIC src/cli include)
target_link_libraries(nautilite_config PRIVATE tomlc17)

add_executable(nautilite
    src/cli/main.c
)

target_link_libraries(nautilite PRIVATE nautilite::core nautilite_config)

option(BUILD_TESTING "Build tests" OFF)
include(CTest)

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
