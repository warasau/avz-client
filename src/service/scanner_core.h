#pragma once
#include <windows.h>
#include <cstdint>
#include <vector>
#include <queue>
#include <map>
#include <string>

// 2.6 Типы сканируемых объектов
enum class ObjectType : uint8_t {
    UNKNOWN = 0,
    BIN_GENERIC = 1,    // Любой бинарный файл (BIN)
    PE_FILE = 2,        // Windows Executable (MZ)
    ELF_FILE = 3,       // Linux Executable (.ELF)
    PDF_DOCUMENT = 4,   // PDF-документ (%PDF)
    ZIP_ARCHIVE = 5,    // ZIP-архив (PK..)
    BASH_SCRIPT = 6     // Linux Shell Script (#!)
};

// 2. Структура записи антивирусной базы
struct AvRecord {
    std::wstring ThreatName;

    // 2.1 ObjectSignaturePrefix (8 байт)
    uint64_t Prefix;
    // 2.2 ObjectSignatureLength (длина префикса + остатка)
    uint32_t Length;
    // 2.3 ObjectSignature (Хэш SHA-256)
    std::vector<uint8_t> Hash;

    // 2.4 - 2.5 Оффсеты
    uint64_t OffsetBegin;
    uint64_t OffsetEnd;

    // 2.6 Тип объекта
    ObjectType Type;

    // 2.7 ЭЦП записи (берется из manifest.bin -> sigBytes)
    std::vector<uint8_t> DigitalSignature;
};

// Результат сканирования
struct ScanResult {
    bool IsInfected;
    std::wstring FilePath;
    std::wstring ThreatName;
};

struct ACNode {
    int children[256];
    int fail;
    std::vector<uint64_t> prefixes; // Список совпавших префиксов на этом узле

    ACNode() {
        memset(children, -1, sizeof(children));
        fail = -1;
    }
};

// Движок сканирования
class ScannerCore {
public:
    static ScannerCore& GetInstance();

    // 1. Инициализация дискового хранилища при старте службы
    void InitializeFromDisk();

    // 2. Скачивание и обновление
    bool UpdateDatabases(const std::wstring& accessToken);

    // Загрузка сырых байт (append = добавить в существующую базу)
    bool ParseAndLoad(const std::vector<uint8_t>& manifestBin, const std::vector<uint8_t>& dataBin, bool append = false);

    // Инфо о базах (для UI)
    size_t GetRecordCount() const;
    std::wstring GetDatabaseDate() const;

    // Методы сканирования
    ScanResult ScanStreamBasic(const uint8_t* data, size_t size, ObjectType objType);
    ScanResult ScanStreamAhoCorasick(const uint8_t* data, size_t size, ObjectType objType);

    ScanResult ScanFile(const std::wstring& filePath, bool useAhoCorasick);
    void ScanDirectory(const std::wstring& dirPath, bool useAhoCorasick, int& scannedCount, int& infectedCount);
    void ScanAllDrives(bool useAhoCorasick, int& scannedCount, int& infectedCount);


private:
    ScannerCore();
    ~ScannerCore();

    // 2. Антивирусный базы в оперативной памяти (красно-чёрное дерево)
    // Ключ - первые 8 байт (Prefix)
    std::map<uint64_t, std::vector<AvRecord>> signatureDb;
    std::wstring dbReleaseDate;

    std::vector<ACNode> acTrie;
    void BuildAhoCorasickAutomaton();

    // Хелперы для Диска и Резервного копирования
    std::wstring GetBasesDirPath(const std::wstring& subDir);
    bool LoadFromFolder(const std::wstring& subDir);
    void SaveToFolder(const std::vector<uint8_t>& manifest, const std::vector<uint8_t>& data, const std::wstring& subDir);
    void CopyFolderContents(const std::wstring& srcDir, const std::wstring& dstDir);
    std::vector<uint8_t> ReadFileBytes(const std::wstring& filePath);

    // Хелперы для парсинга и подписи
    ObjectType DetermineFileType(const uint8_t* data, size_t size);
    std::string ObjectTypeToString(ObjectType type);
    std::vector<uint8_t> ExtractMultipartFile(const std::vector<uint8_t>& payload, const std::string& filename);
    std::vector<uint8_t> CalculateSHA256(const uint8_t* data, size_t size);

    // Генератор каноничного JSON для проверки индивидуальной ЭЦП
    std::string BuildCanonicalJson(const std::string& fileType, const std::string& firstBytesHex, const std::string& id, int64_t offsetEnd, int64_t offsetStart, const std::string& remainderHashHex, uint32_t remainderLength, const std::string& status, const std::string& threatName, const std::string& updatedAt);

    // Запрос "битых" подписей с сервера
    void RequestSignaturesByIds(const std::vector<std::string>& failedIds);
};