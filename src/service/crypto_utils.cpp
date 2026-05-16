#include "crypto_utils.h"
#include <wincrypt.h>
#include <bcrypt.h>
#include "logging.h"

#pragma comment(lib, "Crypt32.lib")
#pragma comment(lib, "Bcrypt.lib")

#ifndef NT_SUCCESS
#define NT_SUCCESS(Status) (((NTSTATUS)(Status)) >= 0)
#endif

std::vector<uint8_t> CryptoUtils::CalculateSHA256(const uint8_t* data, size_t size) {
    std::vector<uint8_t> hash(32, 0);
    BCRYPT_ALG_HANDLE hAlg = NULL;
    BCRYPT_HASH_HANDLE hHash = NULL;

    if (NT_SUCCESS(BCryptOpenAlgorithmProvider(&hAlg, BCRYPT_SHA256_ALGORITHM, NULL, 0))) {
        if (NT_SUCCESS(BCryptCreateHash(hAlg, &hHash, NULL, 0, NULL, 0, 0))) {
            if (NT_SUCCESS(BCryptHashData(hHash, (PUCHAR)data, (ULONG)size, 0))) {
                BCryptFinishHash(hHash, hash.data(), 32, 0);
            }
            BCryptDestroyHash(hHash);
        }
        BCryptCloseAlgorithmProvider(hAlg, 0);
    }
    return hash;
}

bool CryptoUtils::VerifyRSASignature(const uint8_t* data, size_t dataSize, const std::vector<uint8_t>& signature, const std::string& pemCert) {
    bool isVerified = false;

    // 1. Декодируем PEM сертификат в бинарный DER формат
    DWORD derSize = 0;
    if (!CryptStringToBinaryA(pemCert.c_str(), 0, CRYPT_STRING_BASE64HEADER, NULL, &derSize, NULL, NULL)) {
        Log(LogLevel::Error, L"[Crypto] Failed to determine DER size from PEM.");
        return false;
    }

    std::vector<BYTE> derCert(derSize);
    if (!CryptStringToBinaryA(pemCert.c_str(), 0, CRYPT_STRING_BASE64HEADER, derCert.data(), &derSize, NULL, NULL)) {
        return false;
    }

    // 2. Создаем контекст сертификата
    PCCERT_CONTEXT pCertContext = CertCreateCertificateContext(X509_ASN_ENCODING | PKCS_7_ASN_ENCODING, derCert.data(), derSize);
    if (!pCertContext) {
        Log(LogLevel::Error, L"[Crypto] Failed to create cert context.");
        return false;
    }

    // 3. Извлекаем публичный ключ в формате BCRYPT (CNG)
    BCRYPT_KEY_HANDLE hPubKey = NULL;
    if (CryptImportPublicKeyInfoEx2(X509_ASN_ENCODING, &pCertContext->pCertInfo->SubjectPublicKeyInfo, 0, NULL, &hPubKey)) {

        // 4. Сначала хэшируем сами данные (так работает SHA256withRSA)
        std::vector<uint8_t> dataHash = CalculateSHA256(data, dataSize);

        // 5. Настраиваем паддинг PKCS#1 v1.5
        BCRYPT_PKCS1_PADDING_INFO pkcs1Info = { 0 };
        pkcs1Info.pszAlgId = BCRYPT_SHA256_ALGORITHM;

        // 6. Проверяем подпись
        // Важно: Java выдает подпись в Big-Endian, BCrypt ожидает её в том же виде для RSA.
        NTSTATUS status = BCryptVerifySignature(hPubKey, &pkcs1Info,
            dataHash.data(), (ULONG)dataHash.size(),
            (PUCHAR)signature.data(), (ULONG)signature.size(),
            BCRYPT_PAD_PKCS1);

        isVerified = NT_SUCCESS(status);
        if (!isVerified) Log(LogLevel::Error, L"[Crypto] Signature verification failed. Invalid signature!");

        BCryptDestroyKey(hPubKey);
    }
    else {
        Log(LogLevel::Error, L"[Crypto] Failed to extract public key.");
    }

    CertFreeCertificateContext(pCertContext);
    return isVerified;
}