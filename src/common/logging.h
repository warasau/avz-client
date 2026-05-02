#pragma once
#include <string>

enum class LogLevel {
    Debug,
    Info,
    Error
};

void Log(LogLevel level, const std::wstring& message);