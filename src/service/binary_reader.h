#pragma once
#include <vector>
#include <string>
#include <cstdint>
#include <stdexcept>

class BinaryReader {
public:
    BinaryReader(const std::vector<uint8_t>& data);

    uint8_t ReadUInt8();
    uint16_t ReadUInt16();
    uint32_t ReadUInt32();
    uint64_t ReadInt64();
    std::wstring ReadString(); // Читает UTF-8, конвертирует в wstring
    std::string ReadStringUtf8(); // Читает и оставляет в UTF-8
    std::vector<uint8_t> ReadByteArrayWithLength();
    std::vector<uint8_t> ReadRawBytes(size_t length);

    size_t GetPosition() const { return pos; }
    size_t GetRemaining() const { return data.size() - pos; }

private:
    const std::vector<uint8_t>& data;
    size_t pos;
};