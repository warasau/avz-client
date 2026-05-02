#pragma once
#include <string>
#include <windows.h>
#include <winhttp.h>

struct HttpResponse {
    int statusCode;
    std::wstring body;
};

class HttpClient {
public:
    HttpClient(const std::wstring& host, INTERNET_PORT port);
    ~HttpClient();

    HttpResponse PostJson(const std::wstring& path, const std::wstring& jsonBody, const std::wstring& bearerToken = L"");
    HttpResponse GetJson(const std::wstring& path, const std::wstring& bearerToken = L"");

private:
    HINTERNET hSession;
    HINTERNET hConnect;
    std::wstring hostName;
    INTERNET_PORT hostPort;

    HttpResponse SendRequest(const std::wstring& method, const std::wstring& path, const std::wstring& payload, const std::wstring& token);
};


std::wstring ExtractJsonValue(const std::wstring& json, const std::wstring& key);