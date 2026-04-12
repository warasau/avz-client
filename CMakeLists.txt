cmake_minimum_required(VERSION 3.20)
project(avz-project VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_compile_definitions(UNICODE _UNICODE)

include_directories("${CMAKE_CURRENT_SOURCE_DIR}/idl" "${CMAKE_CURRENT_SOURCE_DIR}/src/common")

set(CLIENT_SOURCES
    src/client/main.cpp
    src/client/ui.cpp
    src/client/rpc_client.cpp
    src/common/logging.cpp
    src/common/resources.rc
)

add_executable(avz-client WIN32 ${CLIENT_SOURCES})
target_link_libraries(avz-client PRIVATE Shell32.lib User32.lib Gdi32.lib Advapi32.lib Rpcrt4.lib)
set_property(TARGET avz-client PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")


set(SERVICE_SOURCES
    src/service/service_main.cpp
    src/service/process_mgr.cpp
    src/service/rpc_server.cpp
    src/common/logging.cpp
)

add_executable(avz-service ${SERVICE_SOURCES})
set_property(TARGET avz-service PROPERTY WIN32_EXECUTABLE OFF)
target_link_libraries(avz-service PRIVATE Advapi32.lib Wtsapi32.lib Userenv.lib Rpcrt4.lib)
set_property(TARGET avz-service PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

if(MSVC)
    target_compile_options(avz-client PRIVATE /W4 /utf-8)
    target_compile_options(avz-service PRIVATE /W4 /utf-8)
endif()