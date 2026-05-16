#pragma once
#include <string>
#include <windows.h>
#include <mutex>

class AuthManager {
public:
    static AuthManager& GetInstance();

    // 1. Логин и сохранение токенов в ОЗУ
    bool Login(const std::wstring& username, const std::wstring& password);

    // 3. Выход (удаление токенов)
    void Logout(bool explicitBtn);

    void AutoLogin();

    bool IsAuthenticated();
    std::wstring GetUsername();
    std::wstring GetAccessToken(); // Для внутренних нужд службы

private:
    AuthManager();
    ~AuthManager();

    std::mutex mtx;
    std::wstring currentUsername;
    std::wstring accessToken;
    std::wstring refreshToken;

    HANDLE hRefreshThread;
    HANDLE hStopEvent;

    // 2. Периодическое обновление токена
    static DWORD WINAPI RefreshThreadProc(LPVOID lpParam);
    void RunRefreshLoop();
    void PerformTokenRefresh();

    void SaveCredentials(const std::wstring& username, const std::wstring& password);
    void ClearCredentials();
};
