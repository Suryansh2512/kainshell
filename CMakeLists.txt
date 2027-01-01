cmake_minimum_required(VERSION 3.10)
project(kainshell C)

set(CMAKE_C_STANDARD 99)

add_executable(kainshell shell.c)
target_compile_definitions(kainshell PRIVATE _POSIX_C_SOURCE=200809L)
target_compile_options(kainshell PRIVATE -Wall -Wextra)
