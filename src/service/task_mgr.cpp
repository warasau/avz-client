#include "task_mgr.h"
#include "scanner_core.h"
#include "license_mgr.h"
#include "logging.h"

TaskManager& TaskManager::GetInstance() {
    static TaskManager instance;
    return instance;
}

TaskManager::TaskManager() : schedHour(0), schedMinute(0), schedEnabled(false), lastRunDay(-1) {
    hStopEvent = CreateEventW(NULL, TRUE, FALSE, NULL);
    LoadConfigFromRegistry();
}

TaskManager::~TaskManager() { Stop(); }

void TaskManager::Start() {
    scheduleThread = std::thread(&TaskManager::ScheduleLoop, this);
    for (const auto& path : monitoredPaths) { AddMonitorPath(path); }
}

void TaskManager::Stop() {
    SetEvent(hStopEvent);
    if (scheduleThread.joinable()) scheduleThread.join();

    for (HANDLE h : dirHandles) CancelIoEx(h, NULL); // Прерываем ReadDirectoryChangesW
    for (auto& t : monitorThreads) if (t.joinable()) t.join();
    
    for (HANDLE h : dirHandles) CloseHandle(h);

    dirHandles.clear();
    monitorThreads.clear();
}

void TaskManager::SetSchedule(int hour, int minute, bool enabled) {
    std::lock_guard<std::mutex> lock(mtx);
    schedHour = hour; schedMinute = minute; schedEnabled = enabled;
    SaveConfigToRegistry();
    Log(LogLevel::Info, L"[TaskManager] Schedule updated: " + std::to_wstring(hour) + L":" + std::to_wstring(minute) + (enabled ? L" (ON)" : L" (OFF)"));
}

void TaskManager::GetSchedule(int& hour, int& minute, bool& enabled) {
    std::lock_guard<std::mutex> lock(mtx);
    hour = schedHour; minute = schedMinute; enabled = schedEnabled;
}

void TaskManager::AddMonitorPath(const std::wstring& path) {
    std::lock_guard<std::mutex> lock(mtx);

    HANDLE hDir = CreateFileW(path.c_str(), FILE_LIST_DIRECTORY, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OVERLAPPED, NULL);
    if (hDir == INVALID_HANDLE_VALUE) {
        Log(LogLevel::Error, L"[TaskManager] Failed to start monitoring for: " + path);
        return;
    }

    // Если пути еще нет в списке - добавляем (для реестра)
    if (std::find(monitoredPaths.begin(), monitoredPaths.end(), path) == monitoredPaths.end()) {
        monitoredPaths.push_back(path);
        SaveConfigToRegistry();
    }

    dirHandles.push_back(hDir);
    monitorThreads.emplace_back(&TaskManager::MonitorLoop, this, path, hDir);
    Log(LogLevel::Info, L"[TaskManager] Real-time protection started for: " + path);
}

void TaskManager::ClearMonitorPaths() {
    std::lock_guard<std::mutex> lock(mtx);
    for (HANDLE h : dirHandles) CancelIoEx(h, NULL);
    for (auto& t : monitorThreads) { if (t.joinable()) t.join(); }
    for (HANDLE h : dirHandles) CloseHandle(h);

    dirHandles.clear();
    monitorThreads.clear();
    monitoredPaths.clear();
    SaveConfigToRegistry();
    Log(LogLevel::Info, L"[TaskManager] All monitor paths cleared.");
}

std::wstring TaskManager::GetMonitoredPathsString() {
    std::lock_guard<std::mutex> lock(mtx);
    std::wstring result = L"";
    for (const auto& path : monitoredPaths) {
        result += path + L"\r\n"; // Разделяем переносом строки
    }
    return result;
}

// Поток Расписания
void TaskManager::ScheduleLoop() {
    while (WaitForSingleObject(hStopEvent, 60000) == WAIT_TIMEOUT) {
        bool enabled = false;
        int h = 0, m = 0;

        {
            std::lock_guard<std::mutex> lock(mtx);
            enabled = schedEnabled;
            h = schedHour;
            m = schedMinute;
        }

        if (!enabled) continue;

        SYSTEMTIME st; GetLocalTime(&st);
        if (st.wHour == h && st.wMinute == m && st.wDay != lastRunDay) {
            lastRunDay = st.wDay;

            // ТРЕБОВАНИЕ 11: Прекратить фоновые задачи при отсутствии лицензии
            if (!LicenseManager::GetInstance().HasLicense()) {
                Log(LogLevel::Error, L"[TaskManager] Scheduled scan skipped. Active license required!");
                continue;
            }

            Log(LogLevel::Info, L"[TaskManager] Scheduled time reached! Starting full scan...");
            int scanned = 0, infected = 0;
            // Используем Ахо-Корасик по умолчанию для фоновых сканирований
            ScannerCore::GetInstance().ScanAllDrives(true, scanned, infected);
        }
    }
}

// Поток Реал-тайм мониторинга
void TaskManager::MonitorLoop(std::wstring path, HANDLE hDir) {
    uint8_t buffer[4096];
    DWORD bytesReturned;
    OVERLAPPED overlapped = { 0 };
    overlapped.hEvent = CreateEventW(NULL, TRUE, FALSE, NULL);
    HANDLE events[2] = { overlapped.hEvent, hStopEvent };

    while (true) {
        if (ReadDirectoryChangesW(hDir, buffer, sizeof(buffer), TRUE, FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_LAST_WRITE, NULL, &overlapped, NULL)) {

            DWORD waitRes = WaitForMultipleObjects(2, events, FALSE, INFINITE);
            if (waitRes == WAIT_OBJECT_0 + 1) break;

            if (!GetOverlappedResult(hDir, &overlapped, &bytesReturned, FALSE)) break;

            if (bytesReturned > 0) {
                FILE_NOTIFY_INFORMATION* fni = (FILE_NOTIFY_INFORMATION*)buffer;
                do {
                    if (fni->Action == FILE_ACTION_ADDED || fni->Action == FILE_ACTION_MODIFIED || fni->Action == FILE_ACTION_RENAMED_NEW_NAME) {

                        // ТРЕБОВАНИЕ 11: Не сканируем новые файлы, если нет лицензии!
                        if (LicenseManager::GetInstance().HasLicense()) {
                            std::wstring filename(fni->FileName, fni->FileNameLength / sizeof(wchar_t));
                            std::wstring fullPath = path + L"\\" + filename;

                            Sleep(100); // Даем ОС снять блокировку

                            Log(LogLevel::Info, L"[Monitor] File changed, scanning: " + fullPath);
                            ScanResult res = ScannerCore::GetInstance().ScanFile(fullPath, true);

                            if (res.IsInfected) {
                                Log(LogLevel::Info, L"[Monitor] ON-ACCESS THREAT DETECTED! Threat: " + res.ThreatName);
                                if (DeleteFileW(fullPath.c_str())) {
                                    Log(LogLevel::Info, L"[Monitor] Threat deleted successfully.");
                                }
                                else {
                                    Log(LogLevel::Error, L"[Monitor] Failed to delete threat. Access Denied.");
                                }
                            }
                        }
                    }
                    fni = fni->NextEntryOffset ? (FILE_NOTIFY_INFORMATION*)((uint8_t*)fni + fni->NextEntryOffset) : NULL;
                } while (fni);
            }
            ResetEvent(overlapped.hEvent);
        }
        else {
            break;
        }
    }
    CloseHandle(overlapped.hEvent);
}

void TaskManager::LoadConfigFromRegistry() {
    HKEY hKey;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\AVZ_Service", 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        DWORD val = 0, size = sizeof(DWORD);
        if (RegQueryValueExW(hKey, L"SchedHour", NULL, NULL, (LPBYTE)&val, &size) == ERROR_SUCCESS) schedHour = val;
        size = sizeof(DWORD);
        if (RegQueryValueExW(hKey, L"SchedMin", NULL, NULL, (LPBYTE)&val, &size) == ERROR_SUCCESS) schedMinute = val;
        size = sizeof(DWORD);
        if (RegQueryValueExW(hKey, L"SchedEn", NULL, NULL, (LPBYTE)&val, &size) == ERROR_SUCCESS) schedEnabled = (val != 0);

        wchar_t paths[4096] = { 0 }; // Буфер для строк путей
        size = sizeof(paths);
        if (RegQueryValueExW(hKey, L"MonitorPaths", NULL, NULL, (LPBYTE)paths, &size) == ERROR_SUCCESS) {
            std::wstring pStr(paths);
            size_t pos = 0;
            // Разделяем строку по символу '|'
            while ((pos = pStr.find(L"|")) != std::wstring::npos) {
                std::wstring p = pStr.substr(0, pos);
                if (!p.empty()) monitoredPaths.push_back(p);
                pStr.erase(0, pos + 1);
            }
            if (!pStr.empty()) monitoredPaths.push_back(pStr);
        }
        RegCloseKey(hKey);
    }
}

void TaskManager::SaveConfigToRegistry() {
    HKEY hKey;
    if (RegCreateKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\AVZ_Service", 0, NULL, REG_OPTION_NON_VOLATILE, KEY_WRITE, NULL, &hKey, NULL) == ERROR_SUCCESS) {
        DWORD val = schedHour; RegSetValueExW(hKey, L"SchedHour", 0, REG_DWORD, (const BYTE*)&val, sizeof(DWORD));
        val = schedMinute; RegSetValueExW(hKey, L"SchedMin", 0, REG_DWORD, (const BYTE*)&val, sizeof(DWORD));
        val = schedEnabled ? 1 : 0; RegSetValueExW(hKey, L"SchedEn", 0, REG_DWORD, (const BYTE*)&val, sizeof(DWORD));

        // Склеиваем пути мониторинга через '|'
        std::wstring pathsStr;
        for (const auto& p : monitoredPaths) {
            pathsStr += p + L"|";
        }
        RegSetValueExW(hKey, L"MonitorPaths", 0, REG_SZ, (const BYTE*)pathsStr.c_str(), (pathsStr.length() + 1) * sizeof(wchar_t));

        RegCloseKey(hKey);
    }
}