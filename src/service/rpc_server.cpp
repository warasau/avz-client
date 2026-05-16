#include "rpc_server.h"
#include <windows.h>
#include <iostream>
#include "service_rpc.h" 
#include "license_mgr.h"
#include "scanner_core.h"
#include "task_mgr.h"
#include "logging.h"
#include "config.h"
#include "process_mgr.h"
#include "auth_mgr.h"

#pragma comment(lib, "Rpcrt4.lib")

extern HANDLE g_hStopEvent;

bool IsCallerAdmin() {
    bool isAdmin = false;
    if (RpcImpersonateClient(NULL) == RPC_S_OK) {
        SID_IDENTIFIER_AUTHORITY ntAuthority = SECURITY_NT_AUTHORITY;
        PSID administratorsGroup;
        if (AllocateAndInitializeSid(&ntAuthority, 2, SECURITY_BUILTIN_DOMAIN_RID,
            DOMAIN_ALIAS_RID_ADMINS, 0, 0, 0, 0, 0, 0, &administratorsGroup)) {
            BOOL isMember = FALSE;
            if (CheckTokenMembership(NULL, administratorsGroup, &isMember) && isMember) {
                isAdmin = true;
            }
            FreeSid(administratorsGroup);
        }
        RpcRevertToSelf(); 
    }
    return isAdmin;
}

// 2.5 Функция интерфейса RPC для остановки сервиса
long RpcStopService(handle_t IDL_handle) {
    UNREFERENCED_PARAMETER(IDL_handle);

    if (IsCallerAdmin()) {
        Log(LogLevel::Info, L"[RPC Server] Stop command received from Administrator. Stopping service...");
        if (g_hStopEvent) SetEvent(g_hStopEvent);
        return 0;
    }
    else {
        Log(LogLevel::Info, L"[RPC Server] Stop command rejected. Caller is not an Administrator.");
        return 5;
    }
}

long RpcRequestClientLaunch(handle_t IDL_handle, unsigned long sessionId, boolean hidden) {
    UNREFERENCED_PARAMETER(IDL_handle);
    LaunchClientInSession(sessionId, hidden == TRUE);
    return 0;
}

long RpcLogin(handle_t IDL_handle, const wchar_t* username, const wchar_t* password) {
    UNREFERENCED_PARAMETER(IDL_handle);
    bool success = AuthManager::GetInstance().Login(username, password);
    return success ? 0 : 1;
}

long RpcLogout(handle_t IDL_handle) {
    UNREFERENCED_PARAMETER(IDL_handle);
    AuthManager::GetInstance().Logout(true);
    return 0;
}

long RpcSetServerConfig(handle_t IDL_handle, const wchar_t* host, int port) {
    UNREFERENCED_PARAMETER(IDL_handle);
    if (IsCallerAdmin()) {
        Config::SetApiConfig(host, port);
        return 0; // Успех
    }
    return 5; // Отказано в доступе (Нужен админ)
}

long RpcGetServerConfig(handle_t IDL_handle, wchar_t** host, int* port) {
    UNREFERENCED_PARAMETER(IDL_handle);
    std::wstring currHost = Config::GetApiHost();
    *port = Config::GetApiPort();

    *host = (wchar_t*)midl_user_allocate((currHost.length() + 1) * sizeof(wchar_t));
    wcscpy_s(*host, currHost.length() + 1, currHost.c_str());
    return 0;
}

long RpcGetAuthStatus(handle_t IDL_handle, wchar_t** username) {
    UNREFERENCED_PARAMETER(IDL_handle);

    if (AuthManager::GetInstance().IsAuthenticated()) {
        std::wstring uname = AuthManager::GetInstance().GetUsername();
        // 8. Выдаем клиенту только Имя
        *username = (wchar_t*)midl_user_allocate((uname.length() + 1) * sizeof(wchar_t));
        wcscpy_s(*username, uname.length() + 1, uname.c_str());
        return 0;
    }

    *username = NULL;
    return 1;
}

long RpcActivateLicense(handle_t IDL_handle, const wchar_t* key) {
    UNREFERENCED_PARAMETER(IDL_handle);
    bool success = LicenseManager::GetInstance().ActivateLicense(key);
    return success ? 0 : 1;
}

long RpcGetLicenseStatus(handle_t IDL_handle, wchar_t** expirationDate, wchar_t** productName) {
    UNREFERENCED_PARAMETER(IDL_handle);

    if (LicenseManager::GetInstance().HasLicense()) {
        std::wstring exp = LicenseManager::GetInstance().GetExpirationDate();
        std::wstring prod = LicenseManager::GetInstance().GetProductName();

        *expirationDate = (wchar_t*)midl_user_allocate((exp.length() + 1) * sizeof(wchar_t));
        wcscpy_s(*expirationDate, exp.length() + 1, exp.c_str());

        *productName = (wchar_t*)midl_user_allocate((prod.length() + 1) * sizeof(wchar_t));
        wcscpy_s(*productName, prod.length() + 1, prod.c_str());

        return 0;
    }

    *expirationDate = NULL;
    *productName = NULL;
    return 1;
}

long RpcGetDatabaseInfo(handle_t IDL_handle, int* recordCount, wchar_t** releaseDate) {
    UNREFERENCED_PARAMETER(IDL_handle);
    *recordCount = (int)ScannerCore::GetInstance().GetRecordCount();

    std::wstring date = ScannerCore::GetInstance().GetDatabaseDate();
    *releaseDate = (wchar_t*)midl_user_allocate((date.length() + 1) * sizeof(wchar_t));
    wcscpy_s(*releaseDate, date.length() + 1, date.c_str());

    return 0;
}

long RpcScanFile(handle_t IDL_handle, const wchar_t* filePath, boolean useAho, wchar_t** threatName) {
    UNREFERENCED_PARAMETER(IDL_handle);
    if (!LicenseManager::GetInstance().HasLicense()) return 403;

    Log(LogLevel::Info, L"[RPC Server] Scanning file: " + std::wstring(filePath));
    ScanResult result = ScannerCore::GetInstance().ScanFile(filePath, useAho == TRUE);

    if (result.IsInfected) {
        *threatName = (wchar_t*)midl_user_allocate((result.ThreatName.length() + 1) * sizeof(wchar_t));
        wcscpy_s(*threatName, result.ThreatName.length() + 1, result.ThreatName.c_str());
        return 1; // 1 = Заражен
    }

    *threatName = NULL;
    return 0; // 0 = Чисто
}

long RpcScanDirectory(handle_t IDL_handle, const wchar_t* dirPath, boolean useAho, int* scannedCount, int* infectedCount) {
    UNREFERENCED_PARAMETER(IDL_handle);
    if (!LicenseManager::GetInstance().HasLicense()) return 403;

    Log(LogLevel::Info, L"[RPC Server] Scanning directory: " + std::wstring(dirPath));
    ScannerCore::GetInstance().ScanDirectory(dirPath, useAho == TRUE, *scannedCount, *infectedCount);

    return 0; // Успешно завершено
}

long RpcScanAllDrives(handle_t IDL_handle, boolean useAho, int* scannedCount, int* infectedCount) {
    UNREFERENCED_PARAMETER(IDL_handle);
    if (!LicenseManager::GetInstance().HasLicense()) return 403;

    Log(LogLevel::Info, L"[RPC Server] Full System Scan initiated.");
    ScannerCore::GetInstance().ScanAllDrives(useAho == TRUE, *scannedCount, *infectedCount);
    return 0;
}

long RpcSetSchedule(handle_t IDL_handle, int hour, int minute, boolean enabled) {
    UNREFERENCED_PARAMETER(IDL_handle);
    if (!IsCallerAdmin()) return 5;
    TaskManager::GetInstance().SetSchedule(hour, minute, enabled == TRUE);
    return 0;
}

long RpcGetSchedule(handle_t IDL_handle, int* hour, int* minute, boolean* enabled) {
    UNREFERENCED_PARAMETER(IDL_handle);
    bool bEn;
    TaskManager::GetInstance().GetSchedule(*hour, *minute, bEn);
    *enabled = bEn ? TRUE : FALSE;
    return 0;
}

long RpcAddMonitorPath(handle_t IDL_handle, const wchar_t* path) {
    UNREFERENCED_PARAMETER(IDL_handle);
    if (!IsCallerAdmin()) return 5;
    TaskManager::GetInstance().AddMonitorPath(path);
    return 0;
}

long RpcClearMonitorPaths(handle_t IDL_handle) {
    UNREFERENCED_PARAMETER(IDL_handle);
    if (!IsCallerAdmin()) return 5;
    TaskManager::GetInstance().ClearMonitorPaths();
    return 0;
}

long RpcGetMonitorPaths(handle_t IDL_handle, wchar_t** pathsStr) {
    UNREFERENCED_PARAMETER(IDL_handle);
    std::wstring p = TaskManager::GetInstance().GetMonitoredPathsString();

    *pathsStr = (wchar_t*)midl_user_allocate((p.length() + 1) * sizeof(wchar_t));
    wcscpy_s(*pathsStr, p.length() + 1, p.c_str());
    return 0;
}

// 2.4 Запуск сервера Windows RPC с транспортом ALPC
bool StartRpcServer() {
    RPC_STATUS status = RpcServerUseProtseqEpW(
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
