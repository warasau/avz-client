#include "logging.h"
#include <windows.h>
#include <shlobj.h>
#include <fstream>
#include <chrono>
#include <iomanip>
#include <mutex>

#pragma comment(lib, "Shell32.lib")

static std::mutex logMtx;

static std::wstring GetCurrentExecutableName() {
    wchar_t exePath[MAX_PATH];
    
    if (GetModuleFileNameW(NULL, exePath, MAX_PATH)) {
        std::wstring pathStr(exePath);
        size_t pos = pathStr.find_last_of(L"\\/");
        
        if (pos != std::wstring::npos) {
            std::wstring exeName = pathStr.substr(pos + 1);
            for (auto& c : exeName) c = towlower(c);
            return exeName;
        }
    }
    return L"unknown.exe";
}

void Log(LogLevel level, const std::wstring& message) {
    std::lock_guard<std::mutex> lock(logMtx);

    wchar_t appDataPath[MAX_PATH];
    if (SHGetFolderPathW(NULL, CSIDL_COMMON_APPDATA, NULL, 0, appDataPath) != S_OK) return;

    std::wstring logDir = std::wstring(appDataPath) + L"\\AVZ Protection\\Logs";
    CreateDirectoryW((std::wstring(appDataPath) + L"\\AVZ Protection").c_str(), NULL);
    CreateDirectoryW(logDir.c_str(), NULL);

    std::wstring exeName = GetCurrentExecutableName();
    std::wstring logFileName = L"avz_client.log";
if (exeName == L"avz-service.exe") logFileName = L"avz_service.log";
    std::wstring logPath = logDir + L"\\" + logFileName;

    std::wofstream logFile(logPath, std::ios::app);
    if (!logFile.is_open()) return;

    auto now = std::chrono::system_clock::now();
    auto in_time_t = std::chrono::system_clock::to_time_t(now);
    tm bt;
    localtime_s(&bt, &in_time_t);

    const wchar_t* levelStr = L"INFO";
    if (level == LogLevel::Debug) levelStr = L"DEBUG";
    if (level == LogLevel::Error) levelStr = L"ERROR";

    logFile << std::put_time(&bt, L"[%Y-%m-%d %H:%M:%S] ")
        << L"[" << levelStr << L"] "
        << L"[PID: " << GetCurrentProcessId() << L"] "
        << message << std::endl;
}