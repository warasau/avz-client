#include "scanner_core.h"
#include "binary_reader.h"   
#include "crypto_utils.h"   
#include "http_client.h"
#include "config.h"
#include "logging.h"
#include <bcrypt.h>
#include <time.h>           

#pragma comment(lib, "bcrypt.lib")

#ifndef NT_SUCCESS
#define NT_SUCCESS(Status) (((NTSTATUS)(Status)) >= 0)
#endif

extern HANDLE g_hStopEvent;


ScannerCore& ScannerCore::GetInstance() {
    static ScannerCore instance;
    return instance;
}

ScannerCore::ScannerCore() {
    dbReleaseDate = L"Not Loaded";
}

ScannerCore::~ScannerCore() {}

bool ScannerCore::LoadDatabases(const std::vector<AvRecord>& records, const std::wstring& releaseDate) {
    signatureDb.clear();
    for (const auto& record : records) {
        // Заполняем красно-черное дерево (std::map)
        signatureDb[record.Prefix].push_back(record);
    }
    dbReleaseDate = releaseDate;

    BuildAhoCorasickAutomaton();

    Log(LogLevel::Info, L"[Scanner] Database loaded. Records: " + std::to_wstring(records.size()));
    return true;
}

size_t ScannerCore::GetRecordCount() const {
    size_t count = 0;
    for (const auto& pair : signatureDb) {
        count += pair.second.size();
    }
    return count;
}

std::wstring ScannerCore::GetDatabaseDate() const {
    return dbReleaseDate;
}

ObjectType ScannerCore::DetermineFileType(const uint8_t* data, size_t size) {
    if (size >= 4) {
        if (data[0] == 0x4D && data[1] == 0x5A) return ObjectType::PE_FILE; // "MZ"
        if (data[0] == 0x7F && data[1] == 'E' && data[2] == 'L' && data[3] == 'F') return ObjectType::ELF_FILE;
        if (data[0] == '%' && data[1] == 'P' && data[2] == 'D' && data[3] == 'F') return ObjectType::PDF_DOCUMENT;
        if (data[0] == 'P' && data[1] == 'K' && data[2] == 0x03 && data[3] == 0x04) return ObjectType::ZIP_ARCHIVE;
        if (data[0] == '#' && data[1] == '!') return ObjectType::BASH_SCRIPT;
    }
    // Если магические байты не подошли, считаем файл Generic-бинарником
    return ObjectType::BIN_GENERIC;
}

std::vector<uint8_t> ScannerCore::CalculateSHA256(const uint8_t* data, size_t size) {
    std::vector<uint8_t> hash(32, 0);
    BCRYPT_ALG_HANDLE hAlg = NULL;
    BCRYPT_HASH_HANDLE hHash = NULL;
    DWORD hashLength = 0;
    DWORD resultLength = 0;

    // 1. Открываем провайдер алгоритма SHA-256
    if (!NT_SUCCESS(BCryptOpenAlgorithmProvider(&hAlg, BCRYPT_SHA256_ALGORITHM, NULL, 0))) return hash;

    // 2. Получаем размер хэша (проверка, что он 32 байта)
    if (!NT_SUCCESS(BCryptGetProperty(hAlg, BCRYPT_HASH_LENGTH, (PUCHAR)&hashLength, sizeof(DWORD), &resultLength, 0))) {
        BCryptCloseAlgorithmProvider(hAlg, 0);
        return hash;
    }

    // 3. Создаем объект хэша
    if (!NT_SUCCESS(BCryptCreateHash(hAlg, &hHash, NULL, 0, NULL, 0, 0))) {
        BCryptCloseAlgorithmProvider(hAlg, 0);
        return hash;
    }

    // 4. Хэшируем данные
    if (!NT_SUCCESS(BCryptHashData(hHash, (PUCHAR)data, (ULONG)size, 0))) {
        BCryptDestroyHash(hHash);
        BCryptCloseAlgorithmProvider(hAlg, 0);
        return hash;
    }

    // 5. Завершаем хэширование и получаем результат
    BCryptFinishHash(hHash, hash.data(), hashLength, 0);

    BCryptDestroyHash(hHash);
    BCryptCloseAlgorithmProvider(hAlg, 0);

    return hash;
}

ObjectType ParseFileType(const std::wstring& typeStr) {
    if (typeStr == L"PE32" || typeStr == L"PE") return ObjectType::PE_FILE;
    if (typeStr == L"ELF") return ObjectType::ELF_FILE;
    if (typeStr == L"PDF") return ObjectType::PDF_DOCUMENT;
    if (typeStr == L"ZIP") return ObjectType::ZIP_ARCHIVE;
    if (typeStr == L"BASH") return ObjectType::BASH_SCRIPT;
    if (typeStr == L"BIN") return ObjectType::BIN_GENERIC;
    return ObjectType::UNKNOWN;
}

bool ScannerCore::ParseAndLoad(const std::vector<uint8_t>& manifestBin, const std::vector<uint8_t>& dataBin) {
    try {
        Log(LogLevel::Info, L"[Scanner] Starting database verification & parsing...");

        BinaryReader mReader(manifestBin);

        // 1. Читаем манифест последовательно
        mReader.ReadString(); // manifestMagic
        mReader.ReadUInt16(); // FORMAT_VERSION
        mReader.ReadUInt8();  // exportType
        uint64_t timestamp = mReader.ReadInt64();
        mReader.ReadInt64();  // sinceEpochMillis

        uint32_t sigCount = mReader.ReadUInt32();
        std::vector<uint8_t> expectedDataHash = mReader.ReadRawBytes(32);

        // Сохраним ЭЦП каждой отдельной записи (Требование 2.7), чтобы потом привязать их
        std::vector<std::vector<uint8_t>> individualSignatures;

        for (uint32_t i = 0; i < sigCount; i++) {
            mReader.ReadRawBytes(16); // UUID
            mReader.ReadUInt8();      // status
            mReader.ReadInt64();      // updatedAt
            mReader.ReadUInt32();     // dataOffset
            mReader.ReadUInt32();     // dataLength

            uint32_t sigBytesLen = mReader.ReadUInt32();
            individualSignatures.push_back(mReader.ReadRawBytes(sigBytesLen)); // Сохраняем sigBytes
        }

        // ВАЖНО: На этой позиции заканчиваются неподписанные данные
        size_t unsignedDataSize = mReader.GetPosition();

        // Читаем главную подпись манифеста
        uint32_t manifestSigLength = mReader.ReadUInt32();
        std::vector<uint8_t> manifestSignature = mReader.ReadRawBytes(manifestSigLength);

        // 2. Проверяем ЭЦП всего файла
        if (!CryptoUtils::VerifyRSASignature(manifestBin.data(), unsignedDataSize, manifestSignature, Config::AV_PUB_CERT_PEM)) {
            Log(LogLevel::Error, L"[Scanner] Manifest Digital Signature is INVALID! Aborting.");
            return false;
        }
        Log(LogLevel::Info, L"[Scanner] Manifest Digital Signature verified successfully.");

        // 3. Сверяем хэш data.bin с тем, что был указан в манифесте
        std::vector<uint8_t> actualDataHash = CryptoUtils::CalculateSHA256(dataBin.data(), dataBin.size());
        if (expectedDataHash != actualDataHash) {
            Log(LogLevel::Error, L"[Scanner] data.bin hash mismatch! File corrupted.");
            return false;
        }

        // Конвертируем дату выхода баз (из Epoch Millis) для отображения в UI
        time_t sec = timestamp / 1000;
        tm bt; localtime_s(&bt, &sec);
        wchar_t dateBuf[64];
        wcsftime(dateBuf, sizeof(dateBuf), L"%Y-%m-%d %H:%M:%S", &bt);
        std::wstring releaseDate(dateBuf);

        // 4. Парсинг data.bin
        BinaryReader dReader(dataBin);
        dReader.ReadString(); // dataMagic
        dReader.ReadUInt16(); // FORMAT_VERSION
        uint32_t dataSigCount = dReader.ReadUInt32();

        if (sigCount != dataSigCount) {
            Log(LogLevel::Error, L"[Scanner] Mismatch in signature count between manifest and data.");
            return false;
        }

        std::vector<AvRecord> newRecords;

        for (uint32_t i = 0; i < dataSigCount; i++) {
            AvRecord record;
            record.ThreatName = dReader.ReadString();

            std::vector<uint8_t> prefixBytes = dReader.ReadByteArrayWithLength();
            record.Prefix = 0;
            // Безопасное копирование префикса (макс 8 байт)
            size_t copyLen = prefixBytes.size() < 8 ? prefixBytes.size() : 8;
            if (copyLen > 0) {
                memcpy(&record.Prefix, prefixBytes.data(), copyLen);
            }

            record.Hash = dReader.ReadByteArrayWithLength();
            record.Length = dReader.ReadUInt32();
            record.Type = ParseFileType(dReader.ReadString());
            record.OffsetBegin = dReader.ReadInt64();
            record.OffsetEnd = dReader.ReadInt64();

            // Требование 2.7: Привязываем ЭЦП из манифеста к записи
            if (i < individualSignatures.size()) {
                record.DigitalSignature = individualSignatures[i];
            }

            newRecords.push_back(record);
        }

        // 5. Загружаем всё в красно-черное дерево!
        return LoadDatabases(newRecords, releaseDate);

    }
    catch (const std::exception& e) {
        std::string err(e.what());
        Log(LogLevel::Error, L"[Scanner] Binary Parsing Exception: " + std::wstring(err.begin(), err.end()));
        return false;
    }
    catch (...) {
        Log(LogLevel::Error, L"[Scanner] Critical Memory Exception during parsing!");
        return false;
    }
}

static size_t FindInBytes(const std::vector<uint8_t>& data, const std::string& pattern, size_t startPos = 0) {
    if (pattern.empty() || startPos + pattern.size() > data.size()) return std::string::npos;
    for (size_t i = startPos; i <= data.size() - pattern.size(); ++i) {
        if (memcmp(data.data() + i, pattern.data(), pattern.size()) == 0) return i;
    }
    return std::string::npos;
}

// Извлечение файла из Multipart form-data
std::vector<uint8_t> ScannerCore::ExtractMultipartFile(const std::vector<uint8_t>& payload, const std::string& filename) {
    std::string headerPattern = "filename=\"" + filename + "\"";
    size_t headerPos = FindInBytes(payload, headerPattern);
    if (headerPos == std::string::npos) return {};

    // Ищем конец заголовков (\r\n\r\n)
    size_t dataStart = FindInBytes(payload, "\r\n\r\n", headerPos);
    if (dataStart == std::string::npos) return {};
    dataStart += 4; // Пропускаем \r\n\r\n

    // Ищем следующую границу boundary (\r\n--)
    size_t dataEnd = FindInBytes(payload, "\r\n--", dataStart);
    if (dataEnd == std::string::npos) dataEnd = payload.size(); // Фолбэк

    return std::vector<uint8_t>(payload.begin() + dataStart, payload.begin() + dataEnd);
}

// Загрузка баз с сервера
bool ScannerCore::UpdateDatabases(const std::wstring& accessToken) {
    Log(LogLevel::Info, L"[Scanner] Downloading antivirus databases...");

    HttpClient client(Config::GetApiHost(), Config::GetApiPort());
    HttpRawResponse response = client.GetBinary(L"/api/client/binary-signatures/full", accessToken);

    if (response.statusCode != 200 || response.body.empty()) {
        Log(LogLevel::Error, L"[Scanner] Failed to download databases. HTTP " + std::to_wstring(response.statusCode));
        return false;
    }

    Log(LogLevel::Info, L"[Scanner] Databases downloaded (" + std::to_wstring(response.body.size()) + L" bytes). Parsing multipart...");

    std::vector<uint8_t> manifestData = ExtractMultipartFile(response.body, "manifest.bin");
    std::vector<uint8_t> signaturesData = ExtractMultipartFile(response.body, "data.bin");

    if (manifestData.empty() || signaturesData.empty()) {
        Log(LogLevel::Error, L"[Scanner] Failed to extract files from multipart response.");
        return false;
    }

    Log(LogLevel::Info, L"[Scanner] Manifest: " + std::to_wstring(manifestData.size()) + L" bytes. Data: " + std::to_wstring(signaturesData.size()) + L" bytes.");

    // Вызываем написанный ранее парсер
    return ParseAndLoad(manifestData, signaturesData);
}

static std::wstring HexToStr(const std::vector<uint8_t>& data) {
    wchar_t hexStr[3];
    std::wstring result;
    for (uint8_t b : data) {
        swprintf_s(hexStr, 3, L"%02x", b);
        result += hexStr;
    }
    return result;
}

// === АХО-КОРАСИК: СБОРКА АВТОМАТА ===
void ScannerCore::BuildAhoCorasickAutomaton() {
    Log(LogLevel::Info, L"[Scanner] Building Aho-Corasick Automaton...");
    acTrie.clear();
    acTrie.emplace_back(); // Корень (индекс 0)

    // 1. Вставляем все префиксы в Trie (Бор)
    for (const auto& pair : signatureDb) {
        uint64_t prefix = pair.first;
        uint8_t bytes[8];
        memcpy(bytes, &prefix, 8); // Читаем байты префикса

        int current = 0;
        for (int i = 0; i < 8; i++) {
            uint8_t b = bytes[i];
            if (acTrie[current].children[b] == -1) {
                acTrie[current].children[b] = (int)acTrie.size();
                acTrie.emplace_back();
            }
            current = acTrie[current].children[b];
        }
        acTrie[current].prefixes.push_back(prefix);
    }

    // 2. Строим fail-ссылки (через BFS)
    std::queue<int> q;
    for (int i = 0; i < 256; i++) {
        if (acTrie[0].children[i] != -1) {
            acTrie[acTrie[0].children[i]].fail = 0;
            q.push(acTrie[0].children[i]);
        }
        else {
            acTrie[0].children[i] = 0;
        }
    }

    while (!q.empty()) {
        int u = q.front();
        q.pop();

        for (int i = 0; i < 256; i++) {
            if (acTrie[u].children[i] != -1) {
                int v = acTrie[u].children[i];
                int fail_node = acTrie[u].fail;
                acTrie[v].fail = acTrie[fail_node].children[i];

                // Слияние результатов
                auto& v_pref = acTrie[v].prefixes;
                auto& fail_pref = acTrie[acTrie[v].fail].prefixes;
                v_pref.insert(v_pref.end(), fail_pref.begin(), fail_pref.end());

                q.push(v);
            }
            else {
                acTrie[u].children[i] = acTrie[acTrie[u].fail].children[i];
            }
        }
    }
    Log(LogLevel::Info, L"[Scanner] Aho-Corasick Automaton built. States: " + std::to_wstring(acTrie.size()));
}

// === АХО-КОРАСИК: СКАНИРОВАНИЕ ===
ScanResult ScannerCore::ScanStreamAhoCorasick(const uint8_t* data, size_t size, ObjectType objType) {
    ScanResult result = { false, L"", L"" };
    if (size < 8 || signatureDb.empty() || acTrie.empty()) return result;

    int state = 0;
    // Идем по файлу побайтово
    for (size_t i = 0; i < size; i++) {
        state = acTrie[state].children[data[i]]; // O(1) переход!

        if (!acTrie[state].prefixes.empty() && i >= 7) {
            size_t currentPos = i - 7;

            for (uint64_t prefix : acTrie[state].prefixes) {
                auto it = signatureDb.find(prefix);
                if (it != signatureDb.end()) {
                    // Выполняем стандартные проверки (хэш, оффсеты)
                    for (const auto& record : it->second) {
                        if (record.Type != ObjectType::UNKNOWN && record.Type != ObjectType::BIN_GENERIC && record.Type != objType) continue;
                        if (currentPos < record.OffsetBegin || currentPos > record.OffsetEnd) continue;

                        size_t remainderLen = record.Length;
                        if (currentPos + 8 + remainderLen > size) continue;

                        std::vector<uint8_t> calculatedHash = CalculateSHA256(data + currentPos + 8, remainderLen);

                        if (calculatedHash == record.Hash) {
                            Log(LogLevel::Info, L"[Scanner-AC] MATCH! Threat identified: " + record.ThreatName);
                            result.IsInfected = true;
                            result.ThreatName = record.ThreatName;
                            return result;
                        }
                    }
                }
            }
        }
    }
    return result;
}

// Требование 3: Основной движок сканирования потока байт
ScanResult ScannerCore::ScanStreamBasic(const uint8_t* data, size_t size, ObjectType objType) {
    ScanResult result = { false, L"", L"" };
    if (size < 8 || signatureDb.empty()) return result;

    size_t currentPos = 0;
    bool prefixFound = false;

    while (currentPos <= size - 8) {
        uint64_t prefix = 0;
        memcpy(&prefix, data + currentPos, 8);

        auto it = signatureDb.find(prefix);
        if (it != signatureDb.end()) {
            prefixFound = true;
            
            for (const auto& record : it->second) {
                size_t remainderLen = record.Length;
                if (record.Type != ObjectType::UNKNOWN && record.Type != ObjectType::BIN_GENERIC && record.Type != objType) continue;
                if (currentPos + 8 + remainderLen > size) continue;
                
                std::vector<uint8_t> calculatedHash = CalculateSHA256(data + currentPos + 8, remainderLen);

                if (calculatedHash == record.Hash) {
                    Log(LogLevel::Info, L"[Scanner] MATCH! Threat identified: " + record.ThreatName);
                    result.IsInfected = true;
                    result.ThreatName = record.ThreatName;
                    return result;
                }
            }
        }
        currentPos++;
    }
    return result;
}

static void InternalScanWrapper(const uint8_t* data, size_t size, ObjectType type, bool useAho, bool& isInfected, std::wstring& threatName) {
    ScanResult res;
    if (useAho) res = ScannerCore::GetInstance().ScanStreamAhoCorasick(data, size, type);
    else res = ScannerCore::GetInstance().ScanStreamBasic(data, size, type);

    isInfected = res.IsInfected;
    threatName = res.ThreatName;
}

// Аппаратная SEH-защита. Ловит EXCEPTION_IN_PAGE_ERROR, если файл удалят во время сканирования!
static DWORD SafeSEHScan(const uint8_t* data, size_t size, ObjectType type, bool useAho, bool& isInfected, std::wstring& threatName) {
    __try {
        InternalScanWrapper(data, size, type, useAho, isInfected, threatName);
    }
    __except (EXCEPTION_EXECUTE_HANDLER) {
        return GetExceptionCode(); // Перехватили "синий экран" процесса и выжили!
    }
    return 0; // Успех
}

// Требование 4: Сканирование файла
ScanResult ScannerCore::ScanFile(const std::wstring& filePath, bool useAhoCorasick) {
    ScanResult result = { false, filePath, L"" };

    HANDLE hFile = CreateFileW(filePath.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hFile == INVALID_HANDLE_VALUE) {
        // Игнорируем заблокированные системой файлы
        return result;
    }

    LARGE_INTEGER fileSize;
    if (!GetFileSizeEx(hFile, &fileSize) || fileSize.QuadPart == 0) {
        CloseHandle(hFile);
        return result;
    }

    // Пропускаем сканирование файлов больше 500 МБ для защиты от Out-Of-Memory
    if (fileSize.QuadPart > 500 * 1024 * 1024) {
        CloseHandle(hFile);
        return result;
    }

    HANDLE hMap = CreateFileMappingW(hFile, NULL, PAGE_READONLY, 0, 0, NULL);
    if (hMap) {
        const uint8_t* data = (const uint8_t*)MapViewOfFile(hMap, FILE_MAP_READ, 0, 0, 0);
        if (data) {
            ObjectType type = DetermineFileType(data, (size_t)fileSize.QuadPart);

            bool isInfected = false;
            std::wstring threatName = L"";

            // Запускаем АППАРАТНО ЗАЩИЩЕННОЕ сканирование
            DWORD excCode = SafeSEHScan(data, (size_t)fileSize.QuadPart, type, useAhoCorasick, isInfected, threatName);

            if (excCode != 0) {
                Log(LogLevel::Error, L"[Scanner] Hardware Exception 0x" + std::to_wstring(excCode) + L" handled while scanning: " + filePath);
            }
            else {
                result.IsInfected = isInfected;
                result.ThreatName = threatName;
            }

            UnmapViewOfFile(data);
        }
        CloseHandle(hMap);
    }
    CloseHandle(hFile);

    if (result.IsInfected) {
        Log(LogLevel::Info, L"[Scanner] VIRUS FOUND! File: " + filePath + L" Threat: " + result.ThreatName);
    }

    return result;
}

// Требование 5: Рекурсивное сканирование директории
void ScannerCore::ScanDirectory(const std::wstring& dirPath, bool useAhoCorasick, int& scannedCount, int& infectedCount) {
    scannedCount = 0;
    infectedCount = 0;

    std::vector<std::wstring> dirsToScan;
    dirsToScan.push_back(dirPath);

    while (!dirsToScan.empty()) {
        std::wstring currentDir = dirsToScan.back();
        dirsToScan.pop_back();

        std::wstring searchPath = currentDir + L"\\*";
        WIN32_FIND_DATAW fd;
        HANDLE hFind = FindFirstFileW(searchPath.c_str(), &fd);

        if (hFind == INVALID_HANDLE_VALUE) continue;

        do {
            // Если событие остановки активировано (WAIT_OBJECT_0), экстренно сворачиваем сканирование.
            if (g_hStopEvent && WaitForSingleObject(g_hStopEvent, 0) == WAIT_OBJECT_0) {
                Log(LogLevel::Info, L"[Scanner] Scan aborted due to Service Stop command!");
                FindClose(hFind);
                return; // Мгновенный выход
            }

            std::wstring name(fd.cFileName);
            if (name == L"." || name == L"..") continue;

            std::wstring fullPath = currentDir + L"\\" + name;

            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                if ((fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) == 0) dirsToScan.push_back(fullPath);
            } else {
                scannedCount++;
                ScanResult res = ScanFile(fullPath, useAhoCorasick);
                if (res.IsInfected) infectedCount++;
            }
        } while (FindNextFileW(hFind, &fd));

        FindClose(hFind);
    }
}

void ScannerCore::ScanAllDrives(bool useAhoCorasick, int& scannedCount, int& infectedCount) {
    scannedCount = 0;
    infectedCount = 0;

    DWORD drives = GetLogicalDrives();
    for (int i = 0; i < 26; i++) {
        if (drives & (1 << i)) {
            wchar_t drivePath[] = { (wchar_t)(L'A' + i), L':', L'\\', L'\0' };

            // Проверяем, что это несъемный (фиксированный) жесткий диск (SSD/HDD)
            if (GetDriveTypeW(drivePath) == DRIVE_FIXED) {
                Log(LogLevel::Info, L"[Scanner] Starting Full Scan on Drive: " + std::wstring(drivePath));

                int sCount = 0, iCount = 0;
                ScanDirectory(drivePath, useAhoCorasick, sCount, iCount);

                scannedCount += sCount;
                infectedCount += iCount;
            }
        }
    }
    Log(LogLevel::Info, L"[Scanner] Full Scan Complete. Total scanned: " + std::to_wstring(scannedCount));
}