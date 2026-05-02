#include "http_client.h"
#include <winhttp.h>
#include "logging.h"

#pragma comment(lib, "winhttp.lib")

HttpClient::HttpClient(const std::wstring& host, INTERNET_PORT port) : hostName(host), hostPort(port) {
    hSession = WinHttpOpen(L"AVZ-Service-Agent/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (hSession) {
        hConnect = WinHttpConnect(hSession, hostName.c_str(), hostPort, 0);
    }
    else {
        hConnect = NULL;
    }
}

HttpClient::~HttpClient() {
    if (hConnect) WinHttpCloseHandle(hConnect);
    if (hSession) WinHttpCloseHandle(hSession);
}

HttpResponse HttpClient::SendRequest(const std::wstring& method, const std::wstring& path, const std::wstring& payload, const std::wstring& token) {
    HttpResponse response = { 0, L"" };
    if (!hConnect) return response;

    HINTERNET hRequest = WinHttpOpenRequest(hConnect, method.c_str(), path.c_str(), NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
    if (!hRequest) return response;

    DWORD dwFlags = SECURITY_FLAG_IGNORE_UNKNOWN_CA | SECURITY_FLAG_IGNORE_CERT_CN_INVALID | SECURITY_FLAG_IGNORE_CERT_DATE_INVALID;
    WinHttpSetOption(hRequest, WINHTTP_OPTION_SECURITY_FLAGS, &dwFlags, sizeof(dwFlags));

    std::wstring headers = L"Content-Type: application/json\r\n";
    if (!token.empty()) {
        headers += L"Authorization: Bearer " + token + L"\r\n";
    }

    std::string payloadUtf8;
    if (!payload.empty()) {
        int size_needed = WideCharToMultiByte(CP_UTF8, 0, payload.c_str(), -1, NULL, 0, NULL, NULL);
        payloadUtf8.resize(size_needed, 0);
        WideCharToMultiByte(CP_UTF8, 0, payload.c_str(), -1, &payloadUtf8[0], size_needed, NULL, NULL);
    }

    BOOL bResults = WinHttpSendRequest(hRequest, headers.c_str(), (DWORD)-1, (LPVOID)payloadUtf8.c_str(), (DWORD)payloadUtf8.length() - 1, (DWORD)payloadUtf8.length() - 1, 0);

    if (bResults) bResults = WinHttpReceiveResponse(hRequest, NULL);

    if (bResults) {
        DWORD dwSize = sizeof(DWORD);
        WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &response.statusCode, &dwSize, WINHTTP_NO_HEADER_INDEX);

        DWORD dwDownloaded = 0;
        do {
            dwSize = 0;
            if (!WinHttpQueryDataAvailable(hRequest, &dwSize)) break;
            if (dwSize == 0) break;

            char* pszOutBuffer = new char[dwSize + 1];
            if (!pszOutBuffer) break;
            ZeroMemory(pszOutBuffer, dwSize + 1);

            if (WinHttpReadData(hRequest, (LPVOID)pszOutBuffer, dwSize, &dwDownloaded)) {
                int wSize = MultiByteToWideChar(CP_UTF8, 0, pszOutBuffer, dwDownloaded, NULL, 0);
                std::wstring wBuf(wSize, 0);
                MultiByteToWideChar(CP_UTF8, 0, pszOutBuffer, dwDownloaded, &wBuf[0], wSize);
                response.body += wBuf;
            }
            delete[] pszOutBuffer;
        } while (dwSize > 0);
    }
    else {
        Log(LogLevel::Error, L"[HTTP] Request failed. Error: " + std::to_wstring(GetLastError()));
    }

    WinHttpCloseHandle(hRequest);
    return response;
}

HttpResponse HttpClient::PostJson(const std::wstring& path, const std::wstring& jsonBody, const std::wstring& bearerToken) {
    return SendRequest(L"POST", path, jsonBody, bearerToken);
}

HttpResponse HttpClient::GetJson(const std::wstring& path, const std::wstring& bearerToken) {
    return SendRequest(L"GET", path, L"", bearerToken);
}

std::wstring ExtractJsonValue(const std::wstring& json, const std::wstring& key) {
    std::wstring searchKey = L"\"" + key + L"\":";
    size_t pos = json.find(searchKey);
    if (pos == std::wstring::npos) return L"";

    pos += searchKey.length();
    while (pos < json.length() && (json[pos] == L' ' || json[pos] == L'\t')) pos++;

    if (pos < json.length() && json[pos] == L'"') {
        pos++;
        size_t endPos = json.find(L"\"", pos);
        if (endPos != std::wstring::npos) {
            return json.substr(pos, endPos - pos);
        }
    }
    else {
        size_t endPos = pos;
        while (endPos < json.length() && json[endPos] != L',' && json[endPos] != L'}') endPos++;
        return json.substr(pos, endPos - pos);
    }
    return L"";
}