#include "auth_mgr.h"
#include "http_client.h"
#include "license_mgr.h" 
#include "logging.h"
#include "config.h"

AuthManager& AuthManager::GetInstance() {
    static AuthManager instance;
    return instance;
}

AuthManager::AuthManager() : hRefreshThread(NULL) {
    hStopEvent = CreateEventW(NULL, TRUE, FALSE, NULL);
}

AuthManager::~AuthManager() {
    Logout(false);
    CloseHandle(hStopEvent);
}

bool AuthManager::Login(const std::wstring& username, const std::wstring& password) {
    HttpClient client(Config::GetApiHost(), Config::GetApiPort());

    std::wstring jsonBody = L"{\"username\":\"" + username + L"\",\"password\":\"" + password + L"\"}";

    Log(LogLevel::Info, L"[AuthMgr] Attempting login for user: " + username);
    HttpResponse response = client.PostJson(L"/auth/login", jsonBody);

    if (response.statusCode == 200) {
        std::lock_guard<std::mutex> lock(mtx);
        currentUsername = username;
        accessToken = ExtractJsonValue(response.body, L"accessToken");
        refreshToken = ExtractJsonValue(response.body, L"refreshToken");

        Log(LogLevel::Info, L"[AuthMgr] Login successful. Tokens saved in memory.");

        SaveCredentials(username, password);

        if (!hRefreshThread) {
            ResetEvent(hStopEvent);
            hRefreshThread = CreateThread(NULL, 0, RefreshThreadProc, this, 0, NULL);
        }

        CreateThread(NULL, 0, [](LPVOID) -> DWORD {
            Log(LogLevel::Info, L"[AuthMgr] Triggering background license check...");
            LicenseManager::GetInstance().FetchLicenseStatus();
            return 0;
            }, NULL, 0, NULL);

        return true;
    }

    Log(LogLevel::Error, L"[AuthMgr] Login failed. HTTP " + std::to_wstring(response.statusCode));
    return false;
}

void AuthManager::Logout(bool explicitBtn = true) {
    std::lock_guard<std::mutex> lock(mtx);
    SetEvent(hStopEvent);
    if (hRefreshThread) {
        WaitForSingleObject(hRefreshThread, 2000);
        CloseHandle(hRefreshThread);
        hRefreshThread = NULL;
    }

    // 3. и 9. Очищаем токены из памяти
    currentUsername.clear();
    accessToken.clear();
    refreshToken.clear();
    Log(LogLevel::Info, L"[AuthMgr] Logged out. Tokens cleared.");

    if (explicitBtn) {
        ClearCredentials();
    }

    // 7. Удаление тикета при выходе из аккаунта
    LicenseManager::GetInstance().ClearLicense();
}

bool AuthManager::IsAuthenticated() {
    std::lock_guard<std::mutex> lock(mtx);
    return !accessToken.empty();
}

std::wstring AuthManager::GetUsername() {
    std::lock_guard<std::mutex> lock(mtx);
    return currentUsername;
}

std::wstring AuthManager::GetAccessToken() {
    std::lock_guard<std::mutex> lock(mtx);
    return accessToken;
}

DWORD WINAPI AuthManager::RefreshThreadProc(LPVOID lpParam) {
    AuthManager* mgr = reinterpret_cast<AuthManager*>(lpParam);
    mgr->RunRefreshLoop();
    return 0;
}

void AuthManager::RunRefreshLoop() {
    // 1 мин - токен
    const DWORD REFRESH_INTERVAL_MS = 1 * 60 * 1000; 

    while (WaitForSingleObject(hStopEvent, REFRESH_INTERVAL_MS) == WAIT_TIMEOUT) {
        Log(LogLevel::Info, L"[AuthMgr] Timer tick: Checking token status...");
        PerformTokenRefresh();
    }
}

void AuthManager::PerformTokenRefresh() {
    std::wstring refToken;
    {
        std::lock_guard<std::mutex> lock(mtx);
        refToken = refreshToken;
    }
    if (refToken.empty()) return;

    HttpClient client(Config::GetApiHost(), Config::GetApiPort());
    std::wstring jsonBody = L"{\"refreshToken\":\"" + refToken + L"\"}";

    Log(LogLevel::Info, L"[AuthMgr] Background Token Refresh initiated...");
    HttpResponse response = client.PostJson(L"/auth/refresh", jsonBody, accessToken);

    if (response.statusCode == 200) {
        std::lock_guard<std::mutex> lock(mtx);
        accessToken = ExtractJsonValue(response.body, L"accessToken");
        refreshToken = ExtractJsonValue(response.body, L"refreshToken");
        Log(LogLevel::Info, L"[AuthMgr] Tokens refreshed successfully.");
    }
    else {
        Log(LogLevel::Error, L"[AuthMgr] Failed to refresh tokens. Logging out...");
        Logout();
    }
}

void AuthManager::SaveCredentials(const std::wstring& username, const std::wstring& password) {
    HKEY hKey;
    if (RegCreateKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\AVZ_Service", 0, NULL, REG_OPTION_NON_VOLATILE, KEY_WRITE, NULL, &hKey, NULL) == ERROR_SUCCESS) {
        RegSetValueExW(hKey, L"SavedUser", 0, REG_SZ, (const BYTE*)username.c_str(), (username.length() + 1) * sizeof(wchar_t));
        RegSetValueExW(hKey, L"SavedPass", 0, REG_SZ, (const BYTE*)password.c_str(), (password.length() + 1) * sizeof(wchar_t));
        RegCloseKey(hKey);
    }
}

void AuthManager::ClearCredentials() {
    HKEY hKey;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\AVZ_Service", 0, KEY_WRITE, &hKey) == ERROR_SUCCESS) {
        RegDeleteValueW(hKey, L"SavedUser");
        RegDeleteValueW(hKey, L"SavedPass");
        RegCloseKey(hKey);
    }
}

void AuthManager::AutoLogin() {
    HKEY hKey;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\AVZ_Service", 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        wchar_t user[256] = { 0 }, pass[256] = { 0 };
        DWORD sU = sizeof(user), sP = sizeof(pass);

        if (RegQueryValueExW(hKey, L"SavedUser", NULL, NULL, (LPBYTE)user, &sU) == ERROR_SUCCESS &&
            RegQueryValueExW(hKey, L"SavedPass", NULL, NULL, (LPBYTE)pass, &sP) == ERROR_SUCCESS) {

            Log(LogLevel::Info, L"[AuthMgr] Found saved credentials. Attempting Auto-Login...");
            Login(user, pass);
        }
        RegCloseKey(hKey);
    }
}