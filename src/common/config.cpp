#include "config.h"
#include <windows.h>
#include "logging.h"

namespace Config {
    const wchar_t* REG_KEY = L"SOFTWARE\\AVZ_Service";

    std::wstring GetApiHost() {
        HKEY hKey;
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, REG_KEY, 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
            wchar_t buffer[256] = { 0 };
            DWORD bufferSize = sizeof(buffer);
            if (RegQueryValueExW(hKey, L"ApiHost", NULL, NULL, (LPBYTE)buffer, &bufferSize) == ERROR_SUCCESS) {
                RegCloseKey(hKey);
                return std::wstring(buffer);
            }
            RegCloseKey(hKey);
        }
        return L"localhost";
    }

    int GetApiPort() {
        HKEY hKey;
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, REG_KEY, 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
            DWORD port = 0;
            DWORD bufferSize = sizeof(DWORD);
            if (RegQueryValueExW(hKey, L"ApiPort", NULL, NULL, (LPBYTE)&port, &bufferSize) == ERROR_SUCCESS) {
                RegCloseKey(hKey);
                return (int)port;
            }
            RegCloseKey(hKey);
        }
        return 8081;
    }

    bool SetApiConfig(const std::wstring& host, int port) {
        HKEY hKey;
        if (RegCreateKeyExW(HKEY_LOCAL_MACHINE, REG_KEY, 0, NULL, REG_OPTION_NON_VOLATILE, KEY_WRITE, NULL, &hKey, NULL) == ERROR_SUCCESS) {
            RegSetValueExW(hKey, L"ApiHost", 0, REG_SZ, (const BYTE*)host.c_str(), (host.length() + 1) * sizeof(wchar_t));
            DWORD dwPort = (DWORD)port;
            RegSetValueExW(hKey, L"ApiPort", 0, REG_DWORD, (const BYTE*)&dwPort, sizeof(DWORD));
            RegCloseKey(hKey);
            Log(LogLevel::Info, L"[Config] Server configuration updated successfully.");
            return true;
        }
        Log(LogLevel::Error, L"[Config] Failed to write config to registry.");
        return false;
    }
}