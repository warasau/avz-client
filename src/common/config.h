#pragma once
#include <string>

namespace Config {
    std::wstring GetApiHost();
    int GetApiPort();
    bool SetApiConfig(const std::wstring& host, int port);
}