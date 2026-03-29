cmake_minimum_required(VERSION 3.20)
project(avz-client VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_WIN32_EXECUTABLE ON)

add_compile_definitions(UNICODE _UNICODE)

set(SOURCES
    src/main.cpp
    src/resources.rc
)

add_executable(${PROJECT_NAME} ${SOURCES})
target_link_libraries(${PROJECT_NAME} PRIVATE Shell32.lib User32.lib Gdi32.lib)

if(MSVC)
    target_compile_options(${PROJECT_NAME} PRIVATE /W4 /utf-8)
endif()