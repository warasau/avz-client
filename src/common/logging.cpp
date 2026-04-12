#include "logging.h"
#include <windows.h>
#include <fstream>
#include <chrono>
#include <iomanip>

void Log(LogLevel level, const std::wstring& message) {
    wchar_t tempPath[MAX_PATH];
    GetTempPathW(MAX_PATH, tempPath);
    std::wstring logPath = std::wstring(tempPath) + L"avz_log.txt";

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