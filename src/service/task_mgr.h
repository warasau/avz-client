#pragma once
#include <windows.h>
#include <string>
#include <vector>
#include <thread>
#include <mutex>

class TaskManager {
public:
    static TaskManager& GetInstance();

    // Запуск фоновых потоков службы
    void Start();
    void Stop();

    // Управление расписанием
    void SetSchedule(int hour, int minute, bool enabled);
    void GetSchedule(int& hour, int& minute, bool& enabled);

    // Управление мониторингом
    void AddMonitorPath(const std::wstring& path);
    void ClearMonitorPaths();  

    std::wstring GetMonitoredPathsString();

private:
    TaskManager();
    ~TaskManager();

    // Данные расписания
    int schedHour;
    int schedMinute;
    bool schedEnabled;
    int lastRunDay;

    // Данные мониторинга
    std::vector<std::wstring> monitoredPaths;
    std::vector<HANDLE> dirHandles;
    std::vector<std::thread> monitorThreads;

    HANDLE hStopEvent;
    std::thread scheduleThread;

    std::mutex mtx;

    void ScheduleLoop();
    void MonitorLoop(std::wstring path, HANDLE hDir);

    void LoadConfigFromRegistry();
    void SaveConfigToRegistry();
};
