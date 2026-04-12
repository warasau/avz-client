#include "process_mgr.h"
#include <wtsapi32.h>
#include <userenv.h>
#include <string>
#include <vector>
#include "logging.h"

#pragma comment(lib, "wtsapi32.lib")
#pragma comment(lib, "userenv.lib")

static HANDLE g_hJobObject = NULL;

bool InitProcessManager() {
    g_hJobObject = CreateJobObjectW(NULL, NULL);
    if (!g_hJobObject) {
        Log(LogLevel::Error, L"[ProcessMgr] Failed to create Job Object. Error: " + std::to_wstring(GetLastError()));
        return false;
    }

    JOBOBJECT_EXTENDED_LIMIT_INFORMATION jeli = { 0 };
    jeli.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (!SetInformationJobObject(g_hJobObject, JobObjectExtendedLimitInformation, &jeli, sizeof(jeli))) {
        Log(LogLevel::Error, L"[ProcessMgr] Failed to set Job Object limits. Error: " + std::to_wstring(GetLastError()));
    }
    return true;
}

// 2.6 При остановке служба должна завершить все запущенные графические приложения
void CleanupProcessManager() {
    Log(LogLevel::Info, L"[ProcessMgr] Shutting down. Terminating all avz-client.exe processes across all sessions...");

    PWTS_PROCESS_INFOW pProcessInfo = NULL;
    DWORD count = 0;

    if (WTSEnumerateProcessesW(WTS_CURRENT_SERVER_HANDLE, 0, 1, &pProcessInfo, &count)) {
        for (DWORD i = 0; i < count; i++) {
            if (pProcessInfo[i].pProcessName != NULL) {
                std::wstring exeName = pProcessInfo[i].pProcessName;
                for (auto& c : exeName) c = towlower(c);

                if (exeName == L"avz-client.exe") {
                    Log(LogLevel::Info, L"[ProcessMgr] Terminating client PID: "
                        + std::to_wstring(pProcessInfo[i].ProcessId)
                        + L" in Session: " + std::to_wstring(pProcessInfo[i].SessionId));
                    WTSTerminateProcess(WTS_CURRENT_SERVER_HANDLE, pProcessInfo[i].ProcessId, 0);
                }
            }
        }
        WTSFreeMemory(pProcessInfo);
    }
    else {
        Log(LogLevel::Error, L"[ProcessMgr] WTSEnumerateProcessesW failed. Error: " + std::to_wstring(GetLastError()));
    }

    Log(LogLevel::Info, L"[ProcessMgr] All clients terminated.");
}

void LaunchClientInSession(DWORD sessionId, bool hidden) {
    if (sessionId == 0) return; 

    HANDLE hToken = NULL;
    if (!WTSQueryUserToken(sessionId, &hToken)) return; 

    Log(LogLevel::Info, L"[ProcessMgr] Attempting to launch client in session: " + std::to_wstring(sessionId));

    HANDLE hPrimaryToken = NULL;
    if (!DuplicateTokenEx(hToken, MAXIMUM_ALLOWED, NULL, SecurityIdentification, TokenPrimary, &hPrimaryToken)) {
        Log(LogLevel::Error, L"[ProcessMgr] DuplicateTokenEx failed. Error: " + std::to_wstring(GetLastError()));
        CloseHandle(hToken);
        return;
    }

    LPVOID pEnv = NULL;
    if (!CreateEnvironmentBlock(&pEnv, hPrimaryToken, FALSE)) {
        Log(LogLevel::Error, L"[ProcessMgr] CreateEnvironmentBlock failed. Error: " + std::to_wstring(GetLastError()));
    }

    wchar_t exePath[MAX_PATH];
    GetModuleFileNameW(NULL, exePath, MAX_PATH);
    std::wstring pathStr = exePath;
    std::wstring clientPath = pathStr.substr(0, pathStr.find_last_of(L"\\/")) + L"\\avz-client.exe";
    std::wstring cmdLine = L"\"" + clientPath + L"\"";
    if (hidden) cmdLine += L" --hidden";

    std::vector<wchar_t> cmdBuffer(cmdLine.begin(), cmdLine.end());
    cmdBuffer.push_back(L'\0');

    STARTUPINFOEXW si = { 0 };
    si.StartupInfo.cb = sizeof(si);
    si.StartupInfo.lpDesktop = (LPWSTR)L"winsta0\\default";
    PROCESS_INFORMATION pi = { 0 };

    Log(LogLevel::Info, L"[ProcessMgr] Executing CreateProcessAsUserW...");
    if (CreateProcessAsUserW(hPrimaryToken, clientPath.c_str(), cmdBuffer.data(), NULL, NULL, FALSE,
        CREATE_UNICODE_ENVIRONMENT | CREATE_SUSPENDED | NORMAL_PRIORITY_CLASS,
        pEnv, NULL, &si.StartupInfo, &pi))
    {
        Log(LogLevel::Info, L"[ProcessMgr] Process created (PID: " + std::to_wstring(pi.dwProcessId) + L"). Assigning to Job Object...");
        AssignProcessToJobObject(g_hJobObject, pi.hProcess);
        ResumeThread(pi.hThread);
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
        Log(LogLevel::Info, L"[ProcessMgr] Client successfully launched and resumed.");
    }
    else {
        Log(LogLevel::Error, L"[ProcessMgr] CreateProcessAsUserW failed. Error: " + std::to_wstring(GetLastError()));
    }

    if (pEnv) DestroyEnvironmentBlock(pEnv);
    if (hPrimaryToken) CloseHandle(hPrimaryToken);
    if (hToken) CloseHandle(hToken);
}

// 2.1 Служба должна запускать графическое приложение во всех терминальных сессиях (кроме сесии 0).
void LaunchInAllActiveSessions() {
    WTS_SESSION_INFOW* pSessionInfo = NULL;
    DWORD count = 0;

    if (WTSEnumerateSessionsW(WTS_CURRENT_SERVER_HANDLE, 0, 1, &pSessionInfo, &count)) {
        for (DWORD i = 0; i < count; i++) {
            if (pSessionInfo[i].SessionId != 0) LaunchClientInSession(pSessionInfo[i].SessionId);
        }
        WTSFreeMemory(pSessionInfo);
    }
}