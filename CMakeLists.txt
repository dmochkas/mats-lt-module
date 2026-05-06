cmake_minimum_required(VERSION 3.10)

project(mats-lt-integration C)

set(EXEC_NAME "test")
add_executable(${EXEC_NAME} "test.c" "mats_lt_core.c" "posix/posix_io.c")
target_include_directories(${EXEC_NAME} PRIVATE "${PROJECT_SOURCE_DIR}/")