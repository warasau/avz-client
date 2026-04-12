#include "rpc_client.h"
#include <windows.h>
#include "service_rpc.h"
#include "logging.h"

#pragma comment(lib, "Rpcrt4.lib")

static long DoSafeRpcCallStop() {
    long result = -1;
    RpcTryExcept{
        result = RpcStopService(service_rpc_v1_0_c_ifspec);
    }
        RpcExcept(1) {
        result = -1;
    }
    RpcEndExcept
        return result;
}

static long DoSafeRpcCallLaunch(DWORD sessionId, boolean hidden) {
    long result = -1;
    RpcTryExcept{
        result = RpcRequestClientLaunch(service_rpc_v1_0_c_ifspec, sessionId, hidden);
    }
        RpcExcept(1) {
        result = -1;
    }
    RpcEndExcept
        return result;
}

long SendServiceStopCommand() {
    RPC_STATUS status;
    RPC_WSTR szStringBinding = NULL;
    status = RpcStringBindingComposeW(NULL, (RPC_WSTR)L"ncalrpc", NULL, (RPC_WSTR)L"avz_alpc_port", NULL, &szStringBinding);
    if (status != RPC_S_OK) return -1;

    status = RpcBindingFromStringBindingW(szStringBinding, &service_rpc_v1_0_c_ifspec);
    RpcStringFreeW(&szStringBinding);
    if (status != RPC_S_OK) return -1;

    long serverResponse = DoSafeRpcCallStop();

    RpcBindingFree(&service_rpc_v1_0_c_ifspec);
    return serverResponse;
}

bool SendLaunchRequestToService(DWORD sessionId, bool hidden) {
    RPC_STATUS status;
    RPC_WSTR szStringBinding = NULL;
    status = RpcStringBindingComposeW(NULL, (RPC_WSTR)L"ncalrpc", NULL, (RPC_WSTR)L"avz_alpc_port", NULL, &szStringBinding);
    if (status != RPC_S_OK) return false;

    status = RpcBindingFromStringBindingW(szStringBinding, &service_rpc_v1_0_c_ifspec);
    RpcStringFreeW(&szStringBinding);
    if (status != RPC_S_OK) return false;

    long response = DoSafeRpcCallLaunch(sessionId, hidden ? TRUE : FALSE);

    RpcBindingFree(&service_rpc_v1_0_c_ifspec);
    return (response == 0);
}


void* __RPC_USER midl_user_allocate(size_t size) { return malloc(size); }
void __RPC_USER midl_user_free(void* p) { free(p); }

#include "service_rpc_c.c"