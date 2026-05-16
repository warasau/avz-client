#include "scanner_core.h"
#include "binary_reader.h"   
#include "crypto_utils.h"   
#include "http_client.h"
#include "config.h"
#include "logging.h"
#include "auth_mgr.h"
#include <bcrypt.h>
#include <time.h>           
#include <shlobj.h>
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

std::wstring ScannerCore::GetBasesDirPath(const std::wstring& subDir) {
    wchar_t appDataPath[MAX_PATH];
    SHGetFolderPathW(NULL, CSIDL_COMMON_APPDATA, NULL, 0, appDataPath);
    std::wstring baseDir = std::wstring(appDataPath) + L"\\AVZ Protection\\Bases";
    CreateDirectoryW((std::wstring(appDataPath) + L"\\AVZ Protection").c_str(), NULL);
    CreateDirectoryW(baseDir.c_str(), NULL);
    std::wstring targetDir = baseDir + L"\\" + subDir;
    CreateDirectoryW(targetDir.c_str(), NULL);
    return targetDir;
}

std::vector<uint8_t> ScannerCore::ReadFileBytes(const std::wstring& filePath) {
    HANDLE hFile = CreateFileW(filePath.c_str(), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hFile == INVALID_HANDLE_VALUE) return {};
    LARGE_INTEGER size; GetFileSizeEx(hFile, &size);
    std::vector<uint8_t> buffer(size.QuadPart);
    DWORD bytesRead;
    ReadFile(hFile, buffer.data(), (DWORD)size.QuadPart, &bytesRead, NULL);
    CloseHandle(hFile);
    return buffer;
}

void ScannerCore::SaveToFolder(const std::vector<uint8_t>& manifest, const std::vector<uint8_t>& data, const std::wstring& subDir) {
    std::wstring mPath = GetBasesDirPath(subDir) + L"\\manifest.bin";
    std::wstring dPath = GetBasesDirPath(subDir) + L"\\data.bin";

    HANDLE hM = CreateFileW(mPath.c_str(), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hM != INVALID_HANDLE_VALUE) { DWORD w; WriteFile(hM, manifest.data(), (DWORD)manifest.size(), &w, NULL); CloseHandle(hM); }

    HANDLE hD = CreateFileW(dPath.c_str(), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hD != INVALID_HANDLE_VALUE) { DWORD w; WriteFile(hD, data.data(), (DWORD)data.size(), &w, NULL); CloseHandle(hD); }
}

void ScannerCore::CopyFolderContents(const std::wstring& src, const std::wstring& dst) {
    CopyFileW((src + L"\\manifest.bin").c_str(), (dst + L"\\manifest.bin").c_str(), FALSE);
    CopyFileW((src + L"\\data.bin").c_str(), (dst + L"\\data.bin").c_str(), FALSE);
}

bool ScannerCore::LoadFromFolder(const std::wstring& subDir) {
    std::wstring dir = GetBasesDirPath(subDir);
    auto manifestBin = ReadFileBytes(dir + L"\\manifest.bin");
    auto dataBin = ReadFileBytes(dir + L"\\data.bin");
    if (manifestBin.empty() || dataBin.empty()) return false;
    return ParseAndLoad(manifestBin, dataBin, false); // false = Очистить память перед загрузкой
}

// 3, 5, 6: Загрузка баз при старте службы (с системой фоллбэков)
void ScannerCore::InitializeFromDisk() {
    Log(LogLevel::Info, L"[Scanner] Trying to load databases from 'Current'...");
    if (!LoadFromFolder(L"Current")) {
        Log(LogLevel::Error, L"[Scanner] Current DB is corrupted or missing! Reverting to 'Backup'...");
        CopyFolderContents(GetBasesDirPath(L"Backup"), GetBasesDirPath(L"Current"));

        if (!LoadFromFolder(L"Current")) {
            Log(LogLevel::Error, L"[Scanner] Backup DB is corrupted! Loading 'Default' databases...");
            CopyFolderContents(GetBasesDirPath(L"Default"), GetBasesDirPath(L"Current"));

            if (!LoadFromFolder(L"Current")) {
                Log(LogLevel::Error, L"[Scanner] CRITICAL: Default databases are missing! Protection disabled.");

                // Бонус Требование 5: Принудительное обновление по сети
                std::wstring token = AuthManager::GetInstance().GetAccessToken();
                if (!token.empty()) {
                    Log(LogLevel::Info, L"[Scanner] Network available. Forcing emergency update...");
                    UpdateDatabases(token);
                }
            }
        }
    }
}

// ======================== ПАРСЕР И ПРОВЕРКА ЭЦП ========================
static std::string BytesToHex(const std::vector<uint8_t>& bytes) {
    std::string res; char buf[3];
    for (auto b : bytes) { sprintf_s(buf, "%02x", b); res += buf; }
    return res;
}

std::string formatIsoDate(int64_t epochMillis) {
    time_t sec = epochMillis / 1000;
    int ms = epochMillis % 1000;
    tm bt; gmtime_s(&bt, &sec);
    char buf[64];
    if (ms > 0) sprintf_s(buf, "%04d-%02d-%02dT%02d:%02d:%02d.%03dZ", bt.tm_year + 1900, bt.tm_mon + 1, bt.tm_mday, bt.tm_hour, bt.tm_min, bt.tm_sec, ms);
    else sprintf_s(buf, "%04d-%02d-%02dT%02d:%02d:%02dZ", bt.tm_year + 1900, bt.tm_mon + 1, bt.tm_mday, bt.tm_hour, bt.tm_min, bt.tm_sec);
    return std::string(buf);
}

std::string formatUUID(const std::vector<uint8_t>& b) {
    char buf[37];
    sprintf_s(buf, "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x",
        b[0], b[1], b[2], b[3], b[4], b[5], b[6], b[7], b[8], b[9], b[10], b[11], b[12], b[13], b[14], b[15]);
    return std::string(buf);
}

// Генератор Каноничного JSON (Строго как в Java)
std::string ScannerCore::BuildCanonicalJson(const std::string& fileType, const std::string& firstBytesHex, const std::string& id, int64_t offsetEnd, int64_t offsetStart, const std::string& remainderHashHex, uint32_t remainderLength, const std::string& status, const std::string& threatName, const std::string& updatedAt) {
    char buf[2048];
    sprintf_s(buf, "{\"fileType\":\"%s\",\"firstBytesHex\":\"%s\",\"id\":\"%s\",\"offsetEnd\":%lld,\"offsetStart\":%lld,\"remainderHashHex\":\"%s\",\"remainderLength\":%u,\"status\":\"%s\",\"threatName\":\"%s\",\"updatedAt\":\"%s\"}",
        fileType.c_str(), firstBytesHex.c_str(), id.c_str(), offsetEnd, offsetStart, remainderHashHex.c_str(), remainderLength, status.c_str(), threatName.c_str(), updatedAt.c_str());
    return std::string(buf);
}

ObjectType ParseFileType(const std::wstring& typeStr) {
    if (typeStr == L"PE32" || typeStr == L"PE") return ObjectType::PE_FILE;
    if (typeStr == L"BASH") return ObjectType::BASH_SCRIPT;
    return ObjectType::BIN_GENERIC;
}

// Парсер (Обязательное Требование 4, 7)
bool ScannerCore::ParseAndLoad(const std::vector<uint8_t>& manifestBin, const std::vector<uint8_t>& dataBin, bool append) {
    try {
        BinaryReader mReader(manifestBin);
        mReader.ReadString(); mReader.ReadUInt16(); mReader.ReadUInt8();
        uint64_t timestamp = mReader.ReadInt64();
        mReader.ReadInt64();
        uint32_t sigCount = mReader.ReadUInt32();
        std::vector<uint8_t> expectedDataHash = mReader.ReadRawBytes(32);

        struct Meta { std::string uuidStr; std::string statusStr; std::string updatedStr; std::vector<uint8_t> sigBytes; };
        std::vector<Meta> metas;

        for (uint32_t i = 0; i < sigCount; i++) {
            Meta m;
            m.uuidStr = formatUUID(mReader.ReadRawBytes(16));
            m.statusStr = (mReader.ReadUInt8() == 1) ? "ACTUAL" : "DELETED";
            m.updatedStr = formatIsoDate(mReader.ReadInt64());
            mReader.ReadUInt32(); mReader.ReadUInt32(); // Offset, Length
            m.sigBytes = mReader.ReadRawBytes(mReader.ReadUInt32());
            metas.push_back(m);
        }

        size_t unsignedDataSize = mReader.GetPosition();
        std::vector<uint8_t> manifestSignature = mReader.ReadRawBytes(mReader.ReadUInt32());

        // 4. Проверка ЭЦП Манифеста
        if (!CryptoUtils::VerifyRSASignature(manifestBin.data(), unsignedDataSize, manifestSignature, Config::AV_PUB_CERT_PEM)) {
            Log(LogLevel::Error, L"[Scanner] Manifest Signature INVALID! Rejecting package.");
            return false;
        }

        if (expectedDataHash != CalculateSHA256(dataBin.data(), dataBin.size())) {
            Log(LogLevel::Error, L"[Scanner] data.bin hash mismatch! File corrupted.");
            return false;
        }

        time_t sec = timestamp / 1000; tm bt; localtime_s(&bt, &sec); wchar_t dateBuf[64];
        wcsftime(dateBuf, sizeof(dateBuf), L"%Y-%m-%d %H:%M:%S", &bt);
        std::wstring releaseDate(dateBuf);

        BinaryReader dReader(dataBin);
        dReader.ReadString(); dReader.ReadUInt16();
        uint32_t dataSigCount = dReader.ReadUInt32();

        if (!append) signatureDb.clear();
        std::vector<AvRecord> newRecords;
        std::vector<std::string> failedIds; // Бонус 6: Список "битых" сигнатур

        for (uint32_t i = 0; i < dataSigCount; i++) {
            std::string threatNameUtf8 = dReader.ReadStringUtf8();
            std::vector<uint8_t> prefixBytes = dReader.ReadByteArrayWithLength();
            std::vector<uint8_t> hashBytes = dReader.ReadByteArrayWithLength();
            uint32_t length = dReader.ReadUInt32();
            std::string typeStrUtf8 = dReader.ReadStringUtf8();
            uint64_t offsetBegin = dReader.ReadInt64();
            uint64_t offsetEnd = dReader.ReadInt64();

            if (i < metas.size()) {
                // 7. Проверка ЭЦП индивидуальной записи
                std::string canonicalJson = BuildCanonicalJson(typeStrUtf8, BytesToHex(prefixBytes), metas[i].uuidStr,
                    offsetEnd, offsetBegin, BytesToHex(hashBytes), length,
                    metas[i].statusStr, threatNameUtf8, metas[i].updatedStr);

                if (!CryptoUtils::VerifyRSASignature((uint8_t*)canonicalJson.data(), canonicalJson.size(), metas[i].sigBytes, Config::AV_PUB_CERT_PEM)) {
                    Log(LogLevel::Error, L"[Scanner] Record Signature INVALID! Skipping Threat: " + std::wstring(threatNameUtf8.begin(), threatNameUtf8.end()));
                    failedIds.push_back(metas[i].uuidStr);
                    continue; // Пропускаем битую запись
                }

                AvRecord record;
                record.ThreatName = std::wstring(threatNameUtf8.begin(), threatNameUtf8.end());
                record.Prefix = 0;
                size_t copyLen = prefixBytes.size() < 8 ? prefixBytes.size() : 8;
                if (copyLen > 0) memcpy(&record.Prefix, prefixBytes.data(), copyLen);
                record.Hash = hashBytes;
                record.Length = length;
                record.Type = ParseFileType(std::wstring(typeStrUtf8.begin(), typeStrUtf8.end()));
                record.OffsetBegin = offsetBegin;
                record.OffsetEnd = offsetEnd;
                newRecords.push_back(record);
            }
        }

        for (const auto& record : newRecords) signatureDb[record.Prefix].push_back(record);
        dbReleaseDate = releaseDate;
        BuildAhoCorasickAutomaton();

        Log(LogLevel::Info, L"[Scanner] Database parsed. Valid records loaded: " + std::to_wstring(newRecords.size()));

        // Бонус 6: Если были битые записи, запрашиваем их с сервера!
        if (!failedIds.empty()) {
            RequestSignaturesByIds(failedIds);
        }
        return true;

    }
    catch (...) {
        return false;
    }
}

// Запрос пропущенных записей (Бонус Требование 6)
void ScannerCore::RequestSignaturesByIds(const std::vector<std::string>& failedIds) {
    std::wstring token = AuthManager::GetInstance().GetAccessToken();
    if (token.empty()) return;

    std::string jsonBody = "{\"ids\":[";
    for (size_t i = 0; i < failedIds.size(); i++) {
        jsonBody += "\"" + failedIds[i] + "\"";
        if (i < failedIds.size() - 1) jsonBody += ",";
    }
    jsonBody += "]}";

    Log(LogLevel::Info, L"[Scanner] Requesting " + std::to_wstring(failedIds.size()) + L" missing/corrupted signatures from server...");

    HttpClient client(Config::GetApiHost(), Config::GetApiPort());
    HttpRawResponse response = client.SendRequestRaw(L"POST", L"/api/client/binary-signatures/by-ids", jsonBody, token);

    if (response.statusCode == 200) {
        auto manifestBin = ExtractMultipartFile(response.body, "manifest.bin");
        auto dataBin = ExtractMultipartFile(response.body, "data.bin");
        // Вызываем ParseAndLoad с флагом append = true (добавляем в текущую базу)
        ParseAndLoad(manifestBin, dataBin, true);
    }
}

// Обновление и Резервное копирование (Бонус 2, 3, 4)
bool ScannerCore::UpdateDatabases(const std::wstring& accessToken) {
    Log(LogLevel::Info, L"[Scanner] Downloading antivirus databases...");

    HttpClient client(Config::GetApiHost(), Config::GetApiPort());
    HttpRawResponse response = client.GetBinary(L"/api/client/binary-signatures/full", accessToken);

    if (response.statusCode != 200 || response.body.empty()) {
        Log(LogLevel::Error, L"[Scanner] Failed to download databases. HTTP " + std::to_wstring(response.statusCode));
        return false;
    }

    auto manifestData = ExtractMultipartFile(response.body, "manifest.bin");
    auto signaturesData = ExtractMultipartFile(response.body, "data.bin");

    // Бонус 2: Выполняем резервное копирование ТЕКУЩЕЙ базы перед сохранением новой
    Log(LogLevel::Info, L"[Scanner] Backing up current database...");
    CopyFolderContents(GetBasesDirPath(L"Current"), GetBasesDirPath(L"Backup"));

    // Бонус 3: Загружаем новые базы
    Log(LogLevel::Info, L"[Scanner] Applying new update...");
    if (ParseAndLoad(manifestData, signaturesData, false)) {
        // Если обновление в памяти прошло успешно, сохраняем на диск в Current
        SaveToFolder(manifestData, signaturesData, L"Current");
        Log(LogLevel::Info, L"[Scanner] Update successful and saved to disk.");
        return true;
    }
    else {
        // Бонус 4: Откат обновления
        Log(LogLevel::Error, L"[Scanner] Update parsing failed! Rolling back to backup...");
        InitializeFromDisk(); // Функция сама поднимет Backup, так как Current еще не перезаписан
        return false;
    }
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