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
long SendScanRequest(const std::wstring& path);

long SendSetServerConfig(const std::wstring& host, int port);
bool SendGetServerConfig(std::wstring& host, int& port);
