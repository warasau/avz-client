#pragma once
#include <string>
#include <windows.h>
#include <mutex>

class LicenseManager {
public:
    static LicenseManager& GetInstance();

    // 6. Активация ключа и сохранение тикета
    bool ActivateLicense(const std::wstring& key);

    // 4. Запрос статуса с сервера
    bool FetchLicenseStatus();

    // 7. Удаление тикета
    void ClearLicense();

    bool HasLicense();
    std::wstring GetExpirationDate();
    std::wstring GetProductName();

    std::wstring ReadKeyFromRegistry();
    void WriteKeyToRegistry(const std::wstring& code);

private:
    LicenseManager();
    ~LicenseManager();

    std::mutex mtx;
    bool hasActiveLicense;
    std::wstring expirationDate;
    std::wstring productName;

    HANDLE hRefreshThread;
    HANDLE hStopEvent;

    // 5. Периодическое обновление тикета
    static DWORD WINAPI RefreshThreadProc(LPVOID lpParam);
    void RunRefreshLoop();

    // Хелпер для получения MAC-адреса
    std::wstring GetMacAddress();
    std::wstring GetHostName();


    std::wstring currentLicenseCode;
};