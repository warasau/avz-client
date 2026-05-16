#pragma once
#include <windows.h>
#include <iostream>

long SendServiceStopCommand();
bool SendLaunchRequestToService(DWORD sessionId, bool hidden);

bool SendLoginRequest(const std::wstring& username, const std::wstring& password);
void SendLogoutRequest();
bool CheckAuthStatus(std::wstring& outUsername);

bool SendActivateRequest(const std::wstring& key);
bool CheckLicenseStatus(std::wstring& expiration, std::wstring& productName);

bool GetDatabaseInfo(int& recordCount, std::wstring& releaseDate);
long SendScanFileRequest(const std::wstring& filePath, bool useAho, std::wstring& threatName);
long SendScanDirRequest(const std::wstring& dirPath, bool useAho, int& scannedCount, int& infectedCount);
long SendScanAllDrivesRequest(bool useAho, int& scannedCount, int& infectedCount);

long SendSetServerConfig(const std::wstring& host, int port);
bool SendGetServerConfig(std::wstring& host, int& port);

long SendSetSchedule(int hour, int minute, bool enabled);
bool SendGetSchedule(int& hour, int& minute, bool& enabled);
long SendAddMonitorPath(const std::wstring& path);
long SendClearMonitorPaths();
bool SendGetMonitorPaths(std::wstring& paths);
