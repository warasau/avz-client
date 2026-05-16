cmake_minimum_required(VERSION 3.20)
project(avz-project VERSION 1.0 LANGUAGES CXX C)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_compile_definitions(UNICODE _UNICODE)

set(MIDL_OUT "${CMAKE_CURRENT_BINARY_DIR}")

add_custom_command(
    OUTPUT "${MIDL_OUT}/service_rpc.h"
           "${MIDL_OUT}/service_rpc_c.c"
           "${MIDL_OUT}/service_rpc_s.c"
    COMMAND midl /nologo /env x64 /Oicf /h service_rpc.h /cstub service_rpc_c.c /sstub service_rpc_s.c "${CMAKE_CURRENT_SOURCE_DIR}/idl/service_rpc.idl"
    WORKING_DIRECTORY "${MIDL_OUT}"
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/idl/service_rpc.idl"
    COMMENT "Compiling IDL to C code..."
)

add_custom_target(rpc_idl_target DEPENDS "${MIDL_OUT}/service_rpc.h" "${MIDL_OUT}/service_rpc_c.c" "${MIDL_OUT}/service_rpc_s.c")
set_source_files_properties("${MIDL_OUT}/service_rpc_c.c" "${MIDL_OUT}/service_rpc_s.c" PROPERTIES LANGUAGE C)

include_directories("${MIDL_OUT}" "${CMAKE_CURRENT_SOURCE_DIR}/src/common")

# ==================== КЛИЕНТ ====================
set(CLIENT_SOURCES
    src/client/main.cpp
    src/client/ui.cpp
    src/client/rpc_client.cpp
    "${MIDL_OUT}/service_rpc_c.c"
    src/common/config.cpp
    src/common/logging.cpp
    src/common/resources.rc
)

add_executable(avz-client WIN32 ${CLIENT_SOURCES})
add_dependencies(avz-client rpc_idl_target)
target_link_libraries(avz-client PRIVATE Shell32.lib User32.lib Gdi32.lib Advapi32.lib Rpcrt4.lib Credui.lib)
set_property(TARGET avz-client PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")


# ==================== СЕРВИС ====================
set(SERVICE_SOURCES
    src/service/service_main.cpp
    src/service/license_mgr.cpp
    src/service/process_mgr.cpp
    src/service/http_client.cpp
    src/service/rpc_server.cpp
    src/service/binary_reader.cpp
    src/service/crypto_utils.cpp
    src/service/scanner_core.cpp
    src/service/task_mgr.cpp
    "${MIDL_OUT}/service_rpc_s.c"
    src/service/auth_mgr.cpp
    src/common/config.cpp
    src/common/logging.cpp
)

add_executable(avz-service ${SERVICE_SOURCES})
add_dependencies(avz-service rpc_idl_target)
set_property(TARGET avz-service PROPERTY WIN32_EXECUTABLE OFF)
target_link_libraries(avz-service PRIVATE Advapi32.lib Wtsapi32.lib Userenv.lib Rpcrt4.lib Winhttp.lib Iphlpapi.lib)
set_property(TARGET avz-service PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

if(MSVC)
    target_compile_options(avz-client PRIVATE /W4 /utf-8)
    target_compile_options(avz-service PRIVATE /W4 /utf-8)
endif()
