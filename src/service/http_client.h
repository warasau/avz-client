#pragma once
#include <string>
#include <vector>
#include <windows.h>
#include <winhttp.h>

struct HttpResponse {
    int statusCode;
    std::wstring body;
};

// Новая структура для сырых байтов
struct HttpRawResponse {
    int statusCode;
    std::vector<uint8_t> body;
};

class HttpClient {
public:
    HttpClient(const std::wstring& host, INTERNET_PORT port);
    ~HttpClient();

    HttpResponse PostJson(const std::wstring& path, const std::wstring& jsonBody, const std::wstring& bearerToken = L"");
    HttpResponse GetJson(const std::wstring& path, const std::wstring& bearerToken = L"");

    // Метод для скачивания бинарных данных (баз)
    HttpRawResponse GetBinary(const std::wstring& path, const std::wstring& bearerToken = L"");

private:
    HINTERNET hSession;
    HINTERNET hConnect;
    std::wstring hostName;
    INTERNET_PORT hostPort;

    // Универсальный метод, возвращающий байты
    HttpRawResponse SendRequestRaw(const std::wstring& method, const std::wstring& path, const std::string& payloadUtf8, const std::wstring& token);
};

std::wstring ExtractJsonValue(const std::wstring& json, const std::wstring& key);