#include "rpc_server.h"
#include <windows.h>
#include <iostream>
#include "service_rpc.h"

#pragma comment(lib, "Rpcrt4.lib")

extern HANDLE g_hStopEvent;

void RpcStopService(handle_t IDL_handle) {
    UNREFERENCED_PARAMETER(IDL_handle);
    if (g_hStopEvent) SetEvent(g_hStopEvent);
}

bool StartRpcServer() {
    RPC_STATUS status;

    status = RpcServerUseProtseqEpW(
        (RPC_WSTR)L"ncalrpc",
        RPC_C_PROTSEQ_MAX_REQS_DEFAULT,
        (RPC_WSTR)L"avz_alpc_port",
        NULL);

    if (status != RPC_S_OK) return false;

    status = RpcServerRegisterIf(service_rpc_v1_0_s_ifspec, NULL, NULL);
    if (status != RPC_S_OK) return false;

    status = RpcServerListen(1, RPC_C_LISTEN_MAX_CALLS_DEFAULT, TRUE);
    return (status == RPC_S_OK || status == RPC_S_ALREADY_LISTENING);
}

void StopRpcServer() {
    RpcMgmtStopServerListening(NULL);
    RpcServerUnregisterIf(NULL, NULL, FALSE);
}

void* __RPC_USER midl_user_allocate(size_t size) { return malloc(size); }
void __RPC_USER midl_user_free(void* p) { free(p); }

#include "service_rpc_s.c"