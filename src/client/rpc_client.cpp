#include "rpc_client.h"
#include <windows.h>
#include "service_rpc.h"
#include "logging.h"

#pragma comment(lib, "Rpcrt4.lib")


static DWORD DoSafeRpcCall() {
    DWORD exceptionCode = 0; 
    RpcTryExcept{
        RpcStopService(service_rpc_v1_0_c_ifspec);
    }
    RpcExcept(1) {
        exceptionCode = RpcExceptionCode();
    }
    RpcEndExcept
        return exceptionCode;
}

bool SendServiceStopCommand() {
    RPC_STATUS status;
    RPC_WSTR szStringBinding = NULL;

    Log(LogLevel::Info, L"Attempt to connect to service via ALPC...");

    status = RpcStringBindingComposeW(
        NULL,
        (RPC_WSTR)L"ncalrpc",
        NULL,
        (RPC_WSTR)L"avz_alpc_port",
        NULL,
        &szStringBinding
    );

    if (status != RPC_S_OK) return false;

    status = RpcBindingFromStringBindingW(szStringBinding, &service_rpc_v1_0_c_ifspec);
    RpcStringFreeW(&szStringBinding);

    if (status != RPC_S_OK) return false;

    DWORD rpcException = DoSafeRpcCall();

    bool success = false;
    if (rpcException == 0) {
        Log(LogLevel::Info, L"The stop command was successfully sent to the service.");
        success = true;
    }
    else {
        Log(LogLevel::Error, L"The service is unavailable. RPC error: " + std::to_wstring(rpcException));
    }

    RpcBindingFree(&service_rpc_v1_0_c_ifspec);
    return success;
}

void* __RPC_USER midl_user_allocate(size_t size) { return malloc(size); }
void __RPC_USER midl_user_free(void* p) { free(p); }

#include "service_rpc_c.c"