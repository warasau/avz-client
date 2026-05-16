#pragma once
#include <vector>
#include <string>
#include <windows.h>

class CryptoUtils {
public:
    // Хэширование данных
    static std::vector<uint8_t> CalculateSHA256(const uint8_t* data, size_t size);

    // Проверка ЭЦП: алгоритм SHA256withRSA, ключ из PEM сертификата
    static bool VerifyRSASignature(const uint8_t* data, size_t dataSize,
        const std::vector<uint8_t>& signature,
        const std::string& pemCert);
};