#include "license_mgr.h"
#include "auth_mgr.h"
#include "http_client.h"
#include "scanner_core.h"
#include "config.h"
#include "logging.h"
#include <iphlpapi.h>

LicenseManager& LicenseManager::GetInstance() {
    static LicenseManager instance;
    return instance;
}

LicenseManager::LicenseManager() : hasActiveLicense(false), hRefreshThread(NULL) {
    hStopEvent = CreateEventW(NULL, TRUE, FALSE, NULL);

    currentLicenseCode = ReadKeyFromRegistry();
    if (!currentLicenseCode.empty())
        Log(LogLevel::Info, L"[LicenseMgr] Loaded saved license key from registry.");
}

LicenseManager::~LicenseManager() {
    ClearLicense();
    CloseHandle(hStopEvent);
}

std::wstring LicenseManager::GetMacAddress() {
    ULONG outBufLen = 0;
    if (GetAdaptersInfo(NULL, &outBufLen) == ERROR_BUFFER_OVERFLOW) {
        PIP_ADAPTER_INFO pAdapterInfo = (IP_ADAPTER_INFO*)malloc(outBufLen);
        if (GetAdaptersInfo(pAdapterInfo, &outBufLen) == NO_ERROR) {
            char mac[18];
            sprintf_s(mac, "%02X-%02X-%02X-%02X-%02X-%02X",
                pAdapterInfo->Address[0], pAdapterInfo->Address[1], pAdapterInfo->Address[2],
                pAdapterInfo->Address[3], pAdapterInfo->Address[4], pAdapterInfo->Address[5]);
            free(pAdapterInfo);

            std::string s(mac);
            return std::wstring(s.begin(), s.end());
        }
        free(pAdapterInfo);
    }
    return L"00-00-00-00-00-00";
}

std::wstring LicenseManager::GetHostName() {
    wchar_t buffer[MAX_COMPUTERNAME_LENGTH + 1];
    DWORD size = sizeof(buffer) / sizeof(buffer[0]);
    if (GetComputerNameW(buffer, &size)) {
        return std::wstring(buffer);
    }
    return L"UnknownDevice";
}

bool LicenseManager::FetchLicenseStatus() {
    std::wstring token = AuthManager::GetInstance().GetAccessToken();
    if (token.empty()) return false;

    std::wstring codeToCheck;
    {
        std::lock_guard<std::mutex> lock(mtx);
        if (currentLicenseCode.empty()) currentLicenseCode = ReadKeyFromRegistry();
        codeToCheck = currentLicenseCode;
    }

    if (codeToCheck.empty()) {
        Log(LogLevel::Info, L"[LicenseMgr] No license code available to check.");
        return false;
    }

    HttpClient client(Config::GetApiHost(), Config::GetApiPort());
    std::wstring jsonBody = L"{\"code\":\"" + codeToCheck + L"\",\"macAddress\":\"" + GetMacAddress() + L"\"}";

    HttpResponse response = client.PostJson(L"/api/client/licenses/check", jsonBody, token);
    Log(LogLevel::Info, L"[LicenseMgr] Check Response Code: " + std::to_wstring(response.statusCode));

    if (response.statusCode == 200) {
        std::lock_guard<std::mutex> lock(mtx);
        hasActiveLicense = true;
        WriteKeyToRegistry(codeToCheck);
        expirationDate = ExtractJsonValue(response.body, L"licenseExpirationDate");

        size_t dotPos = expirationDate.find(L'.');
        if (dotPos != std::wstring::npos) expirationDate = expirationDate.substr(0, dotPos);
        size_t tPos = expirationDate.find(L'T');
        if (tPos != std::wstring::npos) expirationDate[tPos] = L' ';

        productName = L"AVZ Protection";

        if (!hRefreshThread) {
            ResetEvent(hStopEvent);
            hRefreshThread = CreateThread(NULL, 0, RefreshThreadProc, this, 0, NULL);
        }

        // Требование 1: После успешной активации (или подтверждения лицензии) загружаем базы!
        Log(LogLevel::Info, L"[LicenseMgr] License is valid. Initiating database update...");
        ScannerCore::GetInstance().UpdateDatabases(token);

        return true;
    }

    ClearLicense();
    return false;
}

bool LicenseManager::ActivateLicense(const std::wstring& key) {
    std::wstring token = AuthManager::GetInstance().GetAccessToken();
    if (token.empty()) return false;

    HttpClient client(Config::GetApiHost(), Config::GetApiPort());
    std::wstring jsonBody = L"{\"code\":\"" + key + L"\",\"deviceName\":\"" + GetHostName() + L"\",\"macAddress\":\"" + GetMacAddress() + L"\"}";

    Log(LogLevel::Info, L"[LicenseMgr] Sending Activation Request:");
    Log(LogLevel::Info, L"URL: /api/client/licenses/activate");

    HttpResponse response = client.PostJson(L"/api/client/licenses/activate", jsonBody, token);

    Log(LogLevel::Info, L"[LicenseMgr] Activation Response Code: " + std::to_wstring(response.statusCode));

    if (response.statusCode == 200) {
        std::wstring parsedExpiration = ExtractJsonValue(response.body, L"licenseExpirationDate");
        if (!parsedExpiration.empty()) {
            std::lock_guard<std::mutex> lock(mtx);
            hasActiveLicense = true;
            currentLicenseCode = key;
            WriteKeyToRegistry(key);
            expirationDate = parsedExpiration;

            size_t dotPos = expirationDate.find(L'.');
            if (dotPos != std::wstring::npos) expirationDate = expirationDate.substr(0, dotPos);
            size_t tPos = expirationDate.find(L'T');
            if (tPos != std::wstring::npos) expirationDate.at(tPos) = L' ';

            productName = L"AVZ Protection";

            Log(LogLevel::Info, L"[LicenseMgr] License processed successfully. Expires: " + expirationDate);

            if (!hRefreshThread) {
                ResetEvent(hStopEvent);
                hRefreshThread = CreateThread(NULL, 0, RefreshThreadProc, this, 0, NULL);
            }
            return true;
        } else {
            std::lock_guard<std::mutex> lock(mtx);
            currentLicenseCode = key;
            return FetchLicenseStatus();
        }
    }
    else if (response.statusCode == 400) {
        Log(LogLevel::Info, L"[LicenseMgr] License might already be active (Status 400). Fetching status...");
        std::lock_guard<std::mutex> lock(mtx);
        currentLicenseCode = key;
    } else {
        Log(LogLevel::Error, L"[LicenseMgr] Activation failed. HTTP " + std::to_wstring(response.statusCode));
        return false;
    }

    return FetchLicenseStatus();
}

void LicenseManager::ClearLicense() {
    std::lock_guard<std::mutex> lock(mtx);
    SetEvent(hStopEvent);
    if (hRefreshThread) {
        WaitForSingleObject(hRefreshThread, 1000);
        CloseHandle(hRefreshThread);
        hRefreshThread = NULL;
    }
    hasActiveLicense = false;
    currentLicenseCode.clear();
    expirationDate.clear();
    productName.clear();
    Log(LogLevel::Info, L"[LicenseMgr] License cleared from memory.");
}

bool LicenseManager::HasLicense() {
    std::lock_guard<std::mutex> lock(mtx);
    return hasActiveLicense;
}

std::wstring LicenseManager::GetExpirationDate() {
    std::lock_guard<std::mutex> lock(mtx);
    return expirationDate;
}

std::wstring LicenseManager::GetProductName() {
    std::lock_guard<std::mutex> lock(mtx);
    return productName;
}

DWORD WINAPI LicenseManager::RefreshThreadProc(LPVOID lpParam) {
    LicenseManager* mgr = reinterpret_cast<LicenseManager*>(lpParam);
    mgr->RunRefreshLoop();
    return 0;
}

void LicenseManager::RunRefreshLoop() {
    // 5. Периодическое обновление тикета. (2 мин) (3600000 - 1ч)
    const DWORD REFRESH_INTERVAL_MS = 120000;

    while (WaitForSingleObject(hStopEvent, REFRESH_INTERVAL_MS) == WAIT_TIMEOUT) {
        Log(LogLevel::Info, L"[LicenseMgr] Timer tick: Background license refresh initiated...");
        FetchLicenseStatus();
    }
}

std::wstring LicenseManager::ReadKeyFromRegistry() {
    HKEY hKey;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\AVZ_Service", 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        wchar_t buffer[256] = { 0 };
        DWORD bufferSize = sizeof(buffer);
        if (RegQueryValueExW(hKey, L"ActivationCode", NULL, NULL, (LPBYTE)buffer, &bufferSize) == ERROR_SUCCESS) {
            RegCloseKey(hKey);
            return std::wstring(buffer);
        }
        RegCloseKey(hKey);
    } else {
        Log(LogLevel::Info, L"[LicenseMgr] RegOpenKeyExW (READ) failed. Key might not exist.");
    }
    return L"";
}

void LicenseManager::WriteKeyToRegistry(const std::wstring& code) {
    HKEY hKey;
    DWORD disposition;
    LSTATUS status = RegCreateKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\AVZ_Service", 0, NULL, REG_OPTION_NON_VOLATILE, KEY_WRITE, NULL, &hKey, &disposition);

    if (status == ERROR_SUCCESS) {
        status = RegSetValueExW(hKey, L"ActivationCode", 0, REG_SZ, (const BYTE*)code.c_str(), (code.length() + 1) * sizeof(wchar_t));
        RegCloseKey(hKey);

        if (status == ERROR_SUCCESS)
            Log(LogLevel::Info, L"[LicenseMgr] Key successfully written to registry.");
        else 
            Log(LogLevel::Error, L"[LicenseMgr] RegSetValueExW failed. Code: " + std::to_wstring(status));
    } else {
        Log(LogLevel::Error, L"[LicenseMgr] RegCreateKeyExW failed. Code: " + std::to_wstring(status));
    }
}