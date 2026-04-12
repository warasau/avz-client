#include <windows.h>
#include <winsvc.h>
#include <tlhelp32.h>
#include <string>
#include "ui.h"
#include "logging.h"

bool IsParentAvzService() {
    DWORD currentPID = GetCurrentProcessId();
    DWORD parentPID = 0;

    HANDLE hSnapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (hSnapshot == INVALID_HANDLE_VALUE) {
        Log(LogLevel::Error, L"[Client] Failed to create process snapshot.");
        return false;
    }

    PROCESSENTRY32W pe = { 0 };
    pe.dwSize = sizeof(PROCESSENTRY32W);

    if (Process32FirstW(hSnapshot, &pe)) {
        do {
            if (pe.th32ProcessID == currentPID) {
                parentPID = pe.th32ParentProcessID;
                break;
            }
        } while (Process32NextW(hSnapshot, &pe));
    }

    if (parentPID == 0) {
        Log(LogLevel::Error, L"[Client] Could not find parent PID.");
        CloseHandle(hSnapshot);
        return false;
    }

    bool isService = false;
    pe.dwSize = sizeof(PROCESSENTRY32W);

    if (Process32FirstW(hSnapshot, &pe)) {
        do {
            if (pe.th32ProcessID == parentPID) {
                std::wstring exeName = pe.szExeFile;

                for (auto& c : exeName) c = towlower(c);

                if (exeName == L"avz-service.exe") {
                    isService = true;
                    Log(LogLevel::Info, L"[Client] Parent process verified successfully: " + exeName);
                }
                else {
                    Log(LogLevel::Error, L"[Client] Launch prohibited! Parent process: " + exeName);
                }
                break;
            }
        } while (Process32NextW(hSnapshot, &pe));
    }
    else {
        Log(LogLevel::Error, L"[Client] Failed to iterate process snapshot for parent.");
    }

    CloseHandle(hSnapshot);
    return isService;
}

bool CheckAndStartServiceIfNeeded() {
    SC_HANDLE hSCM = OpenSCManagerW(NULL, NULL, SC_MANAGER_CONNECT);
    if (!hSCM) return false;

    SC_HANDLE hService = OpenServiceW(hSCM, L"avz-service", SERVICE_QUERY_STATUS | SERVICE_START);
    if (!hService) {
        CloseServiceHandle(hSCM);
        return false;
    }

    bool serviceStartedByUs = false;
    SERVICE_STATUS_PROCESS ssp;
    DWORD bytesNeeded;

    if (QueryServiceStatusEx(hService, SC_STATUS_PROCESS_INFO, (LPBYTE)&ssp, sizeof(ssp), &bytesNeeded)) {
        if (ssp.dwCurrentState == SERVICE_STOPPED) {
            Log(LogLevel::Info, L"[Client] Service is stopped. Attempting to start it...");
            if (StartServiceW(hService, 0, NULL)) {
                serviceStartedByUs = true;
                Log(LogLevel::Info, L"[Client] Start command sent. Waiting for SERVICE_RUNNING state...");
                while (ssp.dwCurrentState != SERVICE_RUNNING) {
                    Sleep(500);
                    QueryServiceStatusEx(hService, SC_STATUS_PROCESS_INFO, (LPBYTE)&ssp, sizeof(ssp), &bytesNeeded);
                }
                Log(LogLevel::Info, L"[Client] Service is now running. Client will exit.");
            }
        }
    }

    CloseServiceHandle(hService);
    CloseServiceHandle(hSCM);
    return serviceStartedByUs;
}

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, PWSTR pCmdLine, int nCmdShow) {
    UNREFERENCED_PARAMETER(hPrevInstance);

    Log(LogLevel::Info, L"[Client] Starting initialization...");

    if (CheckAndStartServiceIfNeeded()) {
        return 0;
    }

    if (!IsParentAvzService()) {
        return 0;
    }

    HANDLE hMutex = CreateMutexW(NULL, TRUE, L"Local\\AVZ_CLIENT_UNIQUE_MUTEX");
    if (hMutex == NULL || GetLastError() == ERROR_ALREADY_EXISTS) {
        if (hMutex) CloseHandle(hMutex);
        Log(LogLevel::Info, L"[Client] Another instance is already running. Exiting.");
        return 0;
    }

    std::wstring cmdLine(pCmdLine);
    bool runHidden = (cmdLine.find(L"--hidden") != std::wstring::npos);

    if (runHidden) {
        Log(LogLevel::Info, L"[Client] Launching in hidden mode (Tray only).");
    }

    int exitCode = RunUI(hInstance, nCmdShow, runHidden);

    Log(LogLevel::Info, L"[Client] Shutting down.");
    ReleaseMutex(hMutex);
    CloseHandle(hMutex);

    return exitCode;
}