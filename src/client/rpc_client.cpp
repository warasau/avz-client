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

static long DoSafeRpcCallLogin(const std::wstring& u, const std::wstring& p) {
    long result = 1;
    RpcTryExcept{
        result = RpcLogin(service_rpc_v1_0_c_ifspec, u.c_str(), p.c_str());
    } RpcExcept(1) { result = 1; } RpcEndExcept
        return result;
}

bool SendLoginRequest(const std::wstring& username, const std::wstring& password) {
    RPC_STATUS status;
    RPC_WSTR szStringBinding = NULL;
    status = RpcStringBindingComposeW(NULL, (RPC_WSTR)L"ncalrpc", NULL, (RPC_WSTR)L"avz_alpc_port", NULL, &szStringBinding);
    if (status != RPC_S_OK) return false;
    status = RpcBindingFromStringBindingW(szStringBinding, &service_rpc_v1_0_c_ifspec);
    RpcStringFreeW(&szStringBinding);

    long response = DoSafeRpcCallLogin(username, password);
    RpcBindingFree(&service_rpc_v1_0_c_ifspec);
    return (response == 0);
}

void SendLogoutRequest() {
    RPC_STATUS status;
    RPC_WSTR szStringBinding = NULL;
    status = RpcStringBindingComposeW(NULL, (RPC_WSTR)L"ncalrpc", NULL, (RPC_WSTR)L"avz_alpc_port", NULL, &szStringBinding);
    if (status == RPC_S_OK) {
        if (RpcBindingFromStringBindingW(szStringBinding, &service_rpc_v1_0_c_ifspec) == RPC_S_OK) {
            RpcTryExcept{
                RpcLogout(service_rpc_v1_0_c_ifspec);
            } RpcExcept(1) {} RpcEndExcept
                RpcBindingFree(&service_rpc_v1_0_c_ifspec);
        }
        RpcStringFreeW(&szStringBinding);
    }
}

bool CheckAuthStatus(std::wstring& outUsername) {
    RPC_STATUS status;
    RPC_WSTR szStringBinding = NULL;
    status = RpcStringBindingComposeW(NULL, (RPC_WSTR)L"ncalrpc", NULL, (RPC_WSTR)L"avz_alpc_port", NULL, &szStringBinding);
    if (status != RPC_S_OK) return false;

    status = RpcBindingFromStringBindingW(szStringBinding, &service_rpc_v1_0_c_ifspec);
    RpcStringFreeW(&szStringBinding);
    if (status != RPC_S_OK) return false;

    long response = 1;
    wchar_t* pUsername = NULL;

    RpcTryExcept{
        response = RpcGetAuthStatus(service_rpc_v1_0_c_ifspec, &pUsername);
    } RpcExcept(1) { response = 1; } RpcEndExcept

        RpcBindingFree(&service_rpc_v1_0_c_ifspec);

    if (response == 0 && pUsername != NULL) {
        outUsername = pUsername;
        midl_user_free(pUsername);
        return true;
    }
    return false;
}

bool SendActivateRequest(const std::wstring& key) {
    RPC_STATUS status;
    RPC_WSTR szStringBinding = NULL;
    status = RpcStringBindingComposeW(NULL, (RPC_WSTR)L"ncalrpc", NULL, (RPC_WSTR)L"avz_alpc_port", NULL, &szStringBinding);
    if (status != RPC_S_OK) return false;
    status = RpcBindingFromStringBindingW(szStringBinding, &service_rpc_v1_0_c_ifspec);
    RpcStringFreeW(&szStringBinding);

    long response = 1;
    RpcTryExcept{ response = RpcActivateLicense(service_rpc_v1_0_c_ifspec, key.c_str()); } RpcExcept(1) { response = 1; } RpcEndExcept
        RpcBindingFree(&service_rpc_v1_0_c_ifspec);
    return (response == 0);
}

bool CheckLicenseStatus(std::wstring& expiration, std::wstring& productName) {
    RPC_STATUS status;
    RPC_WSTR szStringBinding = NULL;
    status = RpcStringBindingComposeW(NULL, (RPC_WSTR)L"ncalrpc", NULL, (RPC_WSTR)L"avz_alpc_port", NULL, &szStringBinding);
    if (status != RPC_S_OK) return false;
    status = RpcBindingFromStringBindingW(szStringBinding, &service_rpc_v1_0_c_ifspec);
    RpcStringFreeW(&szStringBinding);

    long response = 1;
    wchar_t* pExp = NULL;
    wchar_t* pName = NULL;

    RpcTryExcept{
        response = RpcGetLicenseStatus(service_rpc_v1_0_c_ifspec, &pExp, &pName);
    } RpcExcept(1) { response = 1; } RpcEndExcept

        RpcBindingFree(&service_rpc_v1_0_c_ifspec);

    if (response == 0 && pExp != NULL && pName != NULL) {
        expiration = pExp;
        productName = pName;
        midl_user_free(pExp);
        midl_user_free(pName);
        return true;
    }
    return false;
}

bool GetDatabaseInfo(int& recordCount, std::wstring& releaseDate) {
    RPC_STATUS status; RPC_WSTR szStringBinding = NULL;
    status = RpcStringBindingComposeW(NULL, (RPC_WSTR)L"ncalrpc", NULL, (RPC_WSTR)L"avz_alpc_port", NULL, &szStringBinding);
    if (status != RPC_S_OK) return false;
    status = RpcBindingFromStringBindingW(szStringBinding, &service_rpc_v1_0_c_ifspec);
    RpcStringFreeW(&szStringBinding);

    long response = 1;
    wchar_t* pDate = NULL;
    int count = 0;

    RpcTryExcept{ response = RpcGetDatabaseInfo(service_rpc_v1_0_c_ifspec, &count, &pDate); }
    RpcExcept(1) { response = 1; } RpcEndExcept
        RpcBindingFree(&service_rpc_v1_0_c_ifspec);

    if (response == 0 && pDate != NULL) {
        recordCount = count;
        releaseDate = pDate;
        midl_user_free(pDate);
        return true;
    }
    return false;
}

long SendScanFileRequest(const std::wstring& filePath, bool useAho, std::wstring& threatName) {
    RPC_STATUS status; RPC_WSTR szStringBinding = NULL;
    status = RpcStringBindingComposeW(NULL, (RPC_WSTR)L"ncalrpc", NULL, (RPC_WSTR)L"avz_alpc_port", NULL, &szStringBinding);
    if (status != RPC_S_OK) return 500;
    status = RpcBindingFromStringBindingW(szStringBinding, &service_rpc_v1_0_c_ifspec);
    RpcStringFreeW(&szStringBinding);

    long response = 500;
    wchar_t* pThreat = NULL;

    RpcTryExcept{ response = RpcScanFile(service_rpc_v1_0_c_ifspec, filePath.c_str(), useAho ? TRUE : FALSE, &pThreat); }
    RpcExcept(1) { response = 500; } RpcEndExcept
        RpcBindingFree(&service_rpc_v1_0_c_ifspec);

    if (response == 1 && pThreat != NULL) {
        threatName = pThreat;
        midl_user_free(pThreat);
    }
    return response;
}

long SendScanDirRequest(const std::wstring& dirPath, bool useAho, int& scannedCount, int& infectedCount) {
    RPC_STATUS status; RPC_WSTR szStringBinding = NULL;
    status = RpcStringBindingComposeW(NULL, (RPC_WSTR)L"ncalrpc", NULL, (RPC_WSTR)L"avz_alpc_port", NULL, &szStringBinding);
    if (status != RPC_S_OK) return 500;
    status = RpcBindingFromStringBindingW(szStringBinding, &service_rpc_v1_0_c_ifspec);
    RpcStringFreeW(&szStringBinding);

    long response = 500;
    int sCount = 0, iCount = 0;

    RpcTryExcept{ response = RpcScanDirectory(service_rpc_v1_0_c_ifspec, dirPath.c_str(), useAho ? TRUE : FALSE, &sCount, &iCount); }
    RpcExcept(1) { response = 500; } RpcEndExcept
        RpcBindingFree(&service_rpc_v1_0_c_ifspec);

    scannedCount = sCount;
    infectedCount = iCount;
    return response;
}

long SendScanAllDrivesRequest(bool useAho, int& scannedCount, int& infectedCount) {
    RPC_STATUS status; RPC_WSTR szStringBinding = NULL;
    status = RpcStringBindingComposeW(NULL, (RPC_WSTR)L"ncalrpc", NULL, (RPC_WSTR)L"avz_alpc_port", NULL, &szStringBinding);
    if (status != RPC_S_OK) return 500;
    status = RpcBindingFromStringBindingW(szStringBinding, &service_rpc_v1_0_c_ifspec);
    RpcStringFreeW(&szStringBinding);

    long response = 500;
    int sCount = 0, iCount = 0;

    RpcTryExcept{ response = RpcScanAllDrives(service_rpc_v1_0_c_ifspec, useAho ? TRUE : FALSE, &sCount, &iCount); }
    RpcExcept(1) { response = 500; } RpcEndExcept
        RpcBindingFree(&service_rpc_v1_0_c_ifspec);

    scannedCount = sCount;
    infectedCount = iCount;
    return response;
}

long SendSetServerConfig(const std::wstring& host, int port) {
    RPC_STATUS status;
    RPC_WSTR szStringBinding = NULL;
    status = RpcStringBindingComposeW(NULL, (RPC_WSTR)L"ncalrpc", NULL, (RPC_WSTR)L"avz_alpc_port", NULL, &szStringBinding);
    if (status != RPC_S_OK) return -1;
    status = RpcBindingFromStringBindingW(szStringBinding, &service_rpc_v1_0_c_ifspec);
    RpcStringFreeW(&szStringBinding);

    long response = -1;
    RpcTryExcept{ response = RpcSetServerConfig(service_rpc_v1_0_c_ifspec, host.c_str(), port); } RpcExcept(1) { response = -1; } RpcEndExcept
        RpcBindingFree(&service_rpc_v1_0_c_ifspec);
    return response;
}

bool SendGetServerConfig(std::wstring& host, int& port) {
    RPC_STATUS status;
    RPC_WSTR szStringBinding = NULL;
    status = RpcStringBindingComposeW(NULL, (RPC_WSTR)L"ncalrpc", NULL, (RPC_WSTR)L"avz_alpc_port", NULL, &szStringBinding);
    if (status != RPC_S_OK) return false;
    status = RpcBindingFromStringBindingW(szStringBinding, &service_rpc_v1_0_c_ifspec);
    RpcStringFreeW(&szStringBinding);

    long response = 1;
    wchar_t* pHost = NULL;
    int pPort = 0;

    RpcTryExcept{
        response = RpcGetServerConfig(service_rpc_v1_0_c_ifspec, &pHost, &pPort);
    } RpcExcept(1) { response = 1; } RpcEndExcept

        RpcBindingFree(&service_rpc_v1_0_c_ifspec);

    if (response == 0 && pHost != NULL) {
        host = pHost;
        port = pPort;
        midl_user_free(pHost);
        return true;
    }
    return false;
}

long SendSetSchedule(int hour, int minute, bool enabled) {
    RPC_STATUS status; RPC_WSTR szStringBinding = NULL;
    status = RpcStringBindingComposeW(NULL, (RPC_WSTR)L"ncalrpc", NULL, (RPC_WSTR)L"avz_alpc_port", NULL, &szStringBinding);
    if (status != RPC_S_OK) return -1;
    status = RpcBindingFromStringBindingW(szStringBinding, &service_rpc_v1_0_c_ifspec);
    RpcStringFreeW(&szStringBinding);

    long response = -1;
    RpcTryExcept{ response = RpcSetSchedule(service_rpc_v1_0_c_ifspec, hour, minute, enabled ? TRUE : FALSE); }
    RpcExcept(1) { response = -1; } RpcEndExcept
        RpcBindingFree(&service_rpc_v1_0_c_ifspec);
    return response;
}

bool SendGetSchedule(int& hour, int& minute, bool& enabled) {
    RPC_STATUS status; RPC_WSTR szStringBinding = NULL;
    status = RpcStringBindingComposeW(NULL, (RPC_WSTR)L"ncalrpc", NULL, (RPC_WSTR)L"avz_alpc_port", NULL, &szStringBinding);
    if (status != RPC_S_OK) return false;
    status = RpcBindingFromStringBindingW(szStringBinding, &service_rpc_v1_0_c_ifspec);
    RpcStringFreeW(&szStringBinding);

    long response = 1; int h = 0, m = 0; boolean en = FALSE;
    RpcTryExcept{ response = RpcGetSchedule(service_rpc_v1_0_c_ifspec, &h, &m, &en); }
    RpcExcept(1) { response = 1; } RpcEndExcept
        RpcBindingFree(&service_rpc_v1_0_c_ifspec);

    if (response == 0) { hour = h; minute = m; enabled = (en == TRUE); return true; }
    return false;
}

long SendAddMonitorPath(const std::wstring& path) {
    RPC_STATUS status; RPC_WSTR szStringBinding = NULL;
    status = RpcStringBindingComposeW(NULL, (RPC_WSTR)L"ncalrpc", NULL, (RPC_WSTR)L"avz_alpc_port", NULL, &szStringBinding);
    if (status != RPC_S_OK) return -1;
    status = RpcBindingFromStringBindingW(szStringBinding, &service_rpc_v1_0_c_ifspec);
    RpcStringFreeW(&szStringBinding);

    long response = -1;
    RpcTryExcept{ response = RpcAddMonitorPath(service_rpc_v1_0_c_ifspec, path.c_str()); }
    RpcExcept(1) { response = -1; } RpcEndExcept
        RpcBindingFree(&service_rpc_v1_0_c_ifspec);
    return response;
}

long SendClearMonitorPaths() {
    RPC_STATUS status; RPC_WSTR szStringBinding = NULL;
    status = RpcStringBindingComposeW(NULL, (RPC_WSTR)L"ncalrpc", NULL, (RPC_WSTR)L"avz_alpc_port", NULL, &szStringBinding);
    if (status != RPC_S_OK) return -1;
    status = RpcBindingFromStringBindingW(szStringBinding, &service_rpc_v1_0_c_ifspec);
    RpcStringFreeW(&szStringBinding);

    long response = -1;
    RpcTryExcept{ response = RpcClearMonitorPaths(service_rpc_v1_0_c_ifspec); }
    RpcExcept(1) { response = -1; } RpcEndExcept
        RpcBindingFree(&service_rpc_v1_0_c_ifspec);
    return response;
}

bool SendGetMonitorPaths(std::wstring& paths) {
    RPC_STATUS status; RPC_WSTR szStringBinding = NULL;
    status = RpcStringBindingComposeW(NULL, (RPC_WSTR)L"ncalrpc", NULL, (RPC_WSTR)L"avz_alpc_port", NULL, &szStringBinding);
    if (status != RPC_S_OK) return false;
    status = RpcBindingFromStringBindingW(szStringBinding, &service_rpc_v1_0_c_ifspec);
    RpcStringFreeW(&szStringBinding);

    long response = 1; wchar_t* pPaths = NULL;
    RpcTryExcept{ response = RpcGetMonitorPaths(service_rpc_v1_0_c_ifspec, &pPaths); }
    RpcExcept(1) { response = 1; } RpcEndExcept
        RpcBindingFree(&service_rpc_v1_0_c_ifspec);

    if (response == 0 && pPaths != NULL) {
        paths = pPaths;
        midl_user_free(pPaths);
        return true;
    }
    return false;
}


void* __RPC_USER midl_user_allocate(size_t size) { return malloc(size); }
void __RPC_USER midl_user_free(void* p) { free(p); }
