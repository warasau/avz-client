#include <windows.h>
#include <winsvc.h>
#include <wtsapi32.h>
#include <string>
#include "process_mgr.h"
#include "scanner_core.h"
#include "auth_mgr.h"
#include "rpc_server.h"
#include "task_mgr.h"
#include "logging.h"

SERVICE_STATUS g_ServiceStatus = { 0 };
SERVICE_STATUS_HANDLE g_StatusHandle = NULL;
HANDLE g_hStopEvent = NULL;

DWORD WINAPI ServiceCtrlHandlerEx(DWORD dwControl, DWORD dwEventType, LPVOID lpEventData, LPVOID lpContext) {
    UNREFERENCED_PARAMETER(lpContext);
    switch (dwControl) {
    case SERVICE_CONTROL_SESSIONCHANGE:
        if (dwEventType == WTS_SESSION_LOGON) {
            PWTSSESSION_NOTIFICATION pNotification = (PWTSSESSION_NOTIFICATION)lpEventData;
            Log(LogLevel::Info, L"[Service] New user logon detected in session: " + std::to_wstring(pNotification->dwSessionId));
            LaunchClientInSession(pNotification->dwSessionId);
        }
        return NO_ERROR;
    }
    return ERROR_CALL_NOT_IMPLEMENTED;
}

void WINAPI ServiceMain(DWORD argc, LPTSTR* argv) {
    UNREFERENCED_PARAMETER(argc);
    UNREFERENCED_PARAMETER(argv);

    Log(LogLevel::Info, L"[Service] ServiceMain called by SCM. Initializing...");

    g_StatusHandle = RegisterServiceCtrlHandlerExW(L"avz-service", ServiceCtrlHandlerEx, NULL);
    if (!g_StatusHandle) {
        Log(LogLevel::Error, L"[Service] Failed to register service control handler. Error: " + std::to_wstring(GetLastError()));
        return;
    }

    g_ServiceStatus.dwServiceType = SERVICE_WIN32_OWN_PROCESS;
    g_ServiceStatus.dwCurrentState = SERVICE_RUNNING;
    g_ServiceStatus.dwControlsAccepted = SERVICE_ACCEPT_SESSIONCHANGE;
    SetServiceStatus(g_StatusHandle, &g_ServiceStatus);

    g_hStopEvent = CreateEvent(NULL, TRUE, FALSE, NULL);

    Log(LogLevel::Info, L"[Service] Initializing Process Manager and RPC Server...");
    if (InitProcessManager() && StartRpcServer()) {
        Log(LogLevel::Info, L"[Service] Service successfully started. Launching clients in active sessions...");
        
        ScannerCore::GetInstance().InitializeFromDisk();
        AuthManager::GetInstance().AutoLogin();
        TaskManager::GetInstance().Start();
        LaunchInAllActiveSessions();

        WaitForSingleObject(g_hStopEvent, INFINITE);
        Log(LogLevel::Info, L"[Service] Stop event received (via RPC). Shutting down...");
    }
    else {
        Log(LogLevel::Error, L"[Service] Failed to initialize Process Manager or RPC Server.");
    }

    g_ServiceStatus.dwCurrentState = SERVICE_STOP_PENDING;
    SetServiceStatus(g_StatusHandle, &g_ServiceStatus);

    StopRpcServer();
    CleanupProcessManager();

    if (g_hStopEvent) CloseHandle(g_hStopEvent);

    g_ServiceStatus.dwCurrentState = SERVICE_STOPPED;
    SetServiceStatus(g_StatusHandle, &g_ServiceStatus);
    Log(LogLevel::Info, L"[Service] Service fully stopped.");
}

int wmain(int argc, wchar_t* argv[]) {
    if (argc > 1 && wcscmp(argv[1], L"--install") == 0) {
        Log(LogLevel::Info, L"[Installer] Attempting to install service...");

        SC_HANDLE hSCM = OpenSCManager(NULL, NULL, SC_MANAGER_CREATE_SERVICE);
        if (!hSCM) {
            Log(LogLevel::Error, L"[Installer] Failed to open SCM. Please run CMD as Administrator! Error: " + std::to_wstring(GetLastError()));
            return 1;
        }

        wchar_t exePath[MAX_PATH];
        GetModuleFileNameW(NULL, exePath, MAX_PATH);

        SC_HANDLE hService = CreateServiceW(hSCM, L"avz-service", L"Avz Service Background",
            SERVICE_ALL_ACCESS, SERVICE_WIN32_OWN_PROCESS, SERVICE_AUTO_START,
            SERVICE_ERROR_NORMAL, exePath, NULL, NULL, NULL, NULL, NULL);

        if (hService) {
            Log(LogLevel::Info, L"[Installer] Service installed successfully. Attempting to start it...");
            if (StartServiceW(hService, 0, NULL)) {
                Log(LogLevel::Info, L"[Installer] Service started successfully via SCM.");
            }
            else {
                Log(LogLevel::Error, L"[Installer] Failed to start service. Error: " + std::to_wstring(GetLastError()));
            }
            CloseServiceHandle(hService);
        }
        else {
            DWORD err = GetLastError();
            if (err == ERROR_SERVICE_EXISTS) {
                Log(LogLevel::Info, L"[Installer] Service is already installed.");
            }
            else {
                Log(LogLevel::Error, L"[Installer] Failed to create service. Error: " + std::to_wstring(err));
            }
        }
        CloseServiceHandle(hSCM);
        return 0;
    }

    Log(LogLevel::Info, L"[Main] Application launched. Connecting to Service Control Dispatcher...");

    SERVICE_TABLE_ENTRYW ServiceTable[] = { { (LPWSTR)L"avz-service", ServiceMain }, { NULL, NULL } };

    if (!StartServiceCtrlDispatcherW(ServiceTable)) {
        DWORD err = GetLastError();
        Log(LogLevel::Error, L"[Main] StartServiceCtrlDispatcher failed. Error code: " + std::to_wstring(err));

        if (err == ERROR_FAILED_SERVICE_CONTROLLER_CONNECT) {
            Log(LogLevel::Error, L"[Main] HINT: You cannot run a Windows Service by double-clicking it! Use 'avz-service.exe --install' from an Admin CMD.");
        }
    }
    else {
        Log(LogLevel::Info, L"[Main] Service Control Dispatcher exited cleanly.");
    }

    return 0;
}