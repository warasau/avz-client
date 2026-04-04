cmake_minimum_required(VERSION 3.20)
project(avz-client VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_compile_definitions(UNICODE _UNICODE)

set(SOURCES
    src/main.cpp
    src/resources.rc
)

add_executable(avz-client WIN32 src/main.cpp src/resources.rc)
target_link_libraries(avz-client PRIVATE Shell32.lib User32.lib Gdi32.lib Advapi32.lib)
set_property(TARGET avz-client PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

add_executable(avz-service src/service_main.cpp)
set_property(TARGET avz-service PROPERTY WIN32_EXECUTABLE OFF)
target_link_libraries(avz-service PRIVATE Advapi32.lib Wtsapi32.lib Userenv.lib)
set_property(TARGET avz-service PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

if(MSVC)
    target_compile_options(avz-client PRIVATE /W4 /utf-8)
    target_compile_options(avz-service PRIVATE /W4 /utf-8)
endif()