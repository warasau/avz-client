#include <windows.h>
#include <winsvc.h>
#include <tlhelp32.h>
#include <shellapi.h> 
#include <string>
#include "ui.h"
#include "rpc_client.h"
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
    // Подключаемся к SCM с базовыми правами (доступно без админа)
    SC_HANDLE hSCM = OpenSCManagerW(NULL, NULL, SC_MANAGER_CONNECT);
    if (!hSCM) return false;

    // Открываем только для запроса статуса (доступно без админа)
    SC_HANDLE hService = OpenServiceW(hSCM, L"avz-service", SERVICE_QUERY_STATUS);
    if (!hService) {
        CloseServiceHandle(hSCM);
        return false;
    }

    bool serviceStartedByUs = false;
    SERVICE_STATUS_PROCESS ssp;
    DWORD bytesNeeded;

    if (QueryServiceStatusEx(hService, SC_STATUS_PROCESS_INFO, (LPBYTE)&ssp, sizeof(ssp), &bytesNeeded)) {
        if (ssp.dwCurrentState == SERVICE_STOPPED) {
            Log(LogLevel::Info, L"[Client] Service is stopped. Elevating to start it...");

            // Если служба остановлена, запуск требует прав админа. Вызываем UAC!
            wchar_t exePath[MAX_PATH];
            GetModuleFileNameW(NULL, exePath, MAX_PATH);

            SHELLEXECUTEINFOW sei = { sizeof(sei) };
            sei.fMask = SEE_MASK_NOCLOSEPROCESS;
            sei.lpVerb = L"runas"; // Вызывает окно UAC
            sei.lpFile = exePath;
            sei.lpParameters = L"--start-service";
            sei.nShow = SW_HIDE;

            if (ShellExecuteExW(&sei)) {
                // Ждем, пока elevated-процесс запустит службу
                WaitForSingleObject(sei.hProcess, INFINITE);
                CloseHandle(sei.hProcess);
                serviceStartedByUs = true;

                Log(LogLevel::Info, L"[Client] Waiting for SERVICE_RUNNING state...");
                while (ssp.dwCurrentState != SERVICE_RUNNING) {
                    Sleep(500);
                    QueryServiceStatusEx(hService, SC_STATUS_PROCESS_INFO, (LPBYTE)&ssp, sizeof(ssp), &bytesNeeded);
                }
                Log(LogLevel::Info, L"[Client] Service is now running.");
            }
            else {
                Log(LogLevel::Error, L"[Client] UAC prompt rejected. Cannot start service.");
            }
        }
    }

    CloseServiceHandle(hService);
    CloseServiceHandle(hSCM);
    return serviceStartedByUs;
}

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, PWSTR pCmdLine, int nCmdShow) {
    UNREFERENCED_PARAMETER(hPrevInstance);
    std::wstring cmdLine(pCmdLine);

    // Скрытый флаг для старта службы (запускается после окна UAC)
    if (cmdLine.find(L"--start-service") != std::wstring::npos) {
        SC_HANDLE hSCM = OpenSCManagerW(NULL, NULL, SC_MANAGER_CONNECT);
        if (hSCM) {
            SC_HANDLE hService = OpenServiceW(hSCM, L"avz-service", SERVICE_START);
            if (hService) {
                StartServiceW(hService, 0, NULL);
                CloseServiceHandle(hService);
            }
            CloseServiceHandle(hSCM);
        }
        return 0;
    }

    if (cmdLine.find(L"--stop-service") != std::wstring::npos) {
        Log(LogLevel::Info, L"[Client CLI] Sending stop command to service via RPC...");
        long status = SendServiceStopCommand();

        if (status == 0) {
            Log(LogLevel::Info, L"[Client CLI] Success: Stop command accepted by service.");
            // Возвращаем 0, UI поймет, что всё хорошо
            return 0;
        }
        else if (status == 5) {
            Log(LogLevel::Error, L"[Client CLI] Error: Access Denied. UAC elevation failed?");
            return 5;
        }
        else {
            Log(LogLevel::Error, L"[Client CLI] Error: Failed to connect to service.");
            return 1;
        }
    }

    Log(LogLevel::Info, L"[Client] Starting initialization...");

    // 2.1 Графическое приложение при старте должно проверять состояние Windows-службы. 
    // Если она остановлена - запустить, дождаться Running и ЗАВЕРШИТЬ работу.
    if (CheckAndStartServiceIfNeeded()) {
        Log(LogLevel::Info, L"[Client] Service was started by this client.");
        return 0;
    }

    // 2.2 Графическое приложение должно проверять родительский процесс.
    if (!IsParentAvzService()) {
        Log(LogLevel::Info, L"[Client] Parent is not avz-service.");
        
        DWORD sessionId;
        ProcessIdToSessionId(GetCurrentProcessId(), &sessionId);

        // Передаем флаг hidden, который пользователь указал при запуске
        std::wstring cmdLine(pCmdLine);
        bool runHidden = (cmdLine.find(L"--hidden") != std::wstring::npos);

        SendLaunchRequestToService(sessionId, runHidden);
        return 0;
    }

    // 1.10 Приложение не должно запускаться более одного раза (Мьютекс)
    HANDLE hMutex = CreateMutexW(NULL, TRUE, L"Local\\AVZ_CLIENT_UNIQUE_MUTEX");
    if (hMutex == NULL || GetLastError() == ERROR_ALREADY_EXISTS) {
        if (hMutex) CloseHandle(hMutex);
        Log(LogLevel::Info, L"[Client] Another instance is already running. Exiting.");
        return 0;
    }

    // 1.7 Приложение должно поддерживать запуск в скрытом режиме
    bool runHidden = (cmdLine.find(L"--hidden") != std::wstring::npos);
    int exitCode = RunUI(hInstance, nCmdShow, runHidden);

    ReleaseMutex(hMutex);
    CloseHandle(hMutex);

    return exitCode;
}
