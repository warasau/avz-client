#include <windows.h>
#include <winsvc.h>
#include <wtsapi32.h>
#include <userenv.h>
#include <string>
#include <vector>
#include <iostream>

#pragma comment(lib, "wtsapi32.lib")
#pragma comment(lib, "userenv.lib")
#pragma comment(lib, "advapi32.lib")

SERVICE_STATUS g_ServiceStatus = { 0 };
SERVICE_STATUS_HANDLE g_StatusHandle = NULL;
HANDLE g_hStopEvent = NULL;


void LaunchClientInSession(DWORD sessionId) {
    HANDLE hToken = NULL;
    if (!WTSQueryUserToken(sessionId, &hToken)) return;

    HANDLE hPrimaryToken = NULL;
    DuplicateTokenEx(hToken, MAXIMUM_ALLOWED, NULL, SecurityIdentification, TokenPrimary, &hPrimaryToken);

    LPVOID pEnv = NULL;
    CreateEnvironmentBlock(&pEnv, hPrimaryToken, FALSE);

    wchar_t exePath[MAX_PATH];
    GetModuleFileNameW(NULL, exePath, MAX_PATH);
    std::wstring pathStr = exePath;
    size_t pos = pathStr.find_last_of(L"\\/");
    std::wstring clientPath = pathStr.substr(0, pos) + L"\\avz-client.exe";

    std::wstring cmdLine = L"\"" + clientPath + L"\" --hidden";
    std::vector<wchar_t> cmdBuffer(cmdLine.begin(), cmdLine.end());
    cmdBuffer.push_back(L'\0');

    STARTUPINFOEXW si = { 0 };
    si.StartupInfo.cb = sizeof(si);
    si.StartupInfo.lpDesktop = (LPWSTR)L"winsta0\\default";
    PROCESS_INFORMATION pi = { 0 };

    CreateProcessAsUserW(hPrimaryToken, clientPath.c_str(), cmdBuffer.data(), NULL, NULL, FALSE,
        CREATE_UNICODE_ENVIRONMENT | NORMAL_PRIORITY_CLASS,
        pEnv, NULL, &si.StartupInfo, &pi);

    if (pi.hProcess) { CloseHandle(pi.hProcess); CloseHandle(pi.hThread); }
    if (pEnv) DestroyEnvironmentBlock(pEnv);
    if (hPrimaryToken) CloseHandle(hPrimaryToken);
    if (hToken) CloseHandle(hToken);
}


void LaunchInAllActiveSessions() {
    WTS_SESSION_INFOW* pSessionInfo = NULL;
    DWORD count = 0;
    if (WTSEnumerateSessionsW(WTS_CURRENT_SERVER_HANDLE, 0, 1, &pSessionInfo, &count)) {
        for (DWORD i = 0; i < count; i++) {
            if (pSessionInfo[i].State == WTSActive) {
                LaunchClientInSession(pSessionInfo[i].SessionId);
            }
        }
        WTSFreeMemory(pSessionInfo);
    }
}


DWORD WINAPI ServiceCtrlHandlerEx(DWORD dwControl, DWORD dwEventType, LPVOID lpEventData, LPVOID lpContext) {
    UNREFERENCED_PARAMETER(lpContext);
    switch (dwControl) {
    case SERVICE_CONTROL_STOP:
        g_ServiceStatus.dwCurrentState = SERVICE_STOP_PENDING;
        SetServiceStatus(g_StatusHandle, &g_ServiceStatus);
        SetEvent(g_hStopEvent);
        return NO_ERROR;

    case SERVICE_CONTROL_SESSIONCHANGE:
        if (dwEventType == WTS_SESSION_LOGON) {
            PWTSSESSION_NOTIFICATION pNotification = (PWTSSESSION_NOTIFICATION)lpEventData;
            LaunchClientInSession(pNotification->dwSessionId);
        }
        return NO_ERROR;
    }
    return ERROR_CALL_NOT_IMPLEMENTED;
}

// Главная точка входа сервиса
void WINAPI ServiceMain(DWORD argc, LPTSTR* argv) {
    UNREFERENCED_PARAMETER(argc);
    UNREFERENCED_PARAMETER(argv);

    g_StatusHandle = RegisterServiceCtrlHandlerExW(L"avz-service", ServiceCtrlHandlerEx, NULL);
    if (!g_StatusHandle) return;

    g_ServiceStatus.dwServiceType = SERVICE_WIN32_OWN_PROCESS;
    g_ServiceStatus.dwCurrentState = SERVICE_RUNNING;
    g_ServiceStatus.dwControlsAccepted = SERVICE_ACCEPT_STOP | SERVICE_ACCEPT_SESSIONCHANGE;
    SetServiceStatus(g_StatusHandle, &g_ServiceStatus);

    g_hStopEvent = CreateEvent(NULL, TRUE, FALSE, NULL);

    LaunchInAllActiveSessions();

    WaitForSingleObject(g_hStopEvent, INFINITE);

    g_ServiceStatus.dwCurrentState = SERVICE_STOPPED;
    SetServiceStatus(g_StatusHandle, &g_ServiceStatus);
}


int wmain(int argc, wchar_t* argv[]) {
    if (argc > 1 && wcscmp(argv[1], L"--install") == 0) {
        SC_HANDLE hSCM = OpenSCManager(NULL, NULL, SC_MANAGER_CREATE_SERVICE);
        if (!hSCM) return 1;

        wchar_t exePath[MAX_PATH];
        GetModuleFileNameW(NULL, exePath, MAX_PATH);

        SC_HANDLE hService = CreateServiceW(hSCM, L"avz-service", L"Avz Service Background",
            SERVICE_ALL_ACCESS, SERVICE_WIN32_OWN_PROCESS, SERVICE_AUTO_START,
            SERVICE_ERROR_NORMAL, exePath, NULL, NULL, NULL, NULL, NULL);

        if (hService) {
            StartServiceW(hService, 0, NULL);
            CloseServiceHandle(hService);
        }
        CloseServiceHandle(hSCM);
        return 0;
    }

    SERVICE_TABLE_ENTRYW ServiceTable[] = {
            {L"avz-service", ServiceMain},
            {NULL, NULL}
    };

    StartServiceCtrlDispatcherW(ServiceTable);
    return 0;
}