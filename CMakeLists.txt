cmake_minimum_required(VERSION 3.16)
project(agymonitor C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

add_executable(agymonitor WIN32
    src/main.c
    src/config.c
    src/usage.c
    src/logger.c
    src/presence.c
    src/startup.c
    src/ui.c
)

target_compile_definitions(agymonitor PRIVATE
    UNICODE
    _UNICODE
    WIN32_LEAN_AND_MEAN
    _CRT_SECURE_NO_WARNINGS
)

if(MSVC)
    target_compile_options(agymonitor PRIVATE /W4 /O2)
else()
    target_compile_options(agymonitor PRIVATE -Wall -Wextra -O2)
endif()

target_link_libraries(agymonitor PRIVATE
    user32
    shell32
    gdi32
    advapi32
    wtsapi32
)

enable_testing()
add_executable(test_parser tests/test_parser.c src/usage.c)
target_compile_definitions(test_parser PRIVATE
    WIN32_LEAN_AND_MEAN
    _CRT_SECURE_NO_WARNINGS
)
add_test(NAME test_parser COMMAND test_parser)

