#include "binary_reader.h"
#include <windows.h> 
#include <intrin.h> 

BinaryReader::BinaryReader(const std::vector<uint8_t>& data) : data(data), pos(0) {}

uint8_t BinaryReader::ReadUInt8() {
    if (pos >= data.size()) throw std::out_of_range("EOF");
    return data[pos++];
}

uint16_t BinaryReader::ReadUInt16() {
    if (pos + 2 > data.size()) throw std::out_of_range("EOF");
    uint16_t val; memcpy(&val, data.data() + pos, 2); pos += 2;
    return _byteswap_ushort(val); // Big to Little Endian
}

uint32_t BinaryReader::ReadUInt32() {
    if (pos + 4 > data.size()) throw std::out_of_range("EOF");
    uint32_t val; memcpy(&val, data.data() + pos, 4); pos += 4;
    return _byteswap_ulong(val); // Big to Little Endian
}

uint64_t BinaryReader::ReadInt64() {
    if (pos + 8 > data.size()) throw std::out_of_range("EOF");
    uint64_t val; memcpy(&val, data.data() + pos, 8); pos += 8;
    return _byteswap_uint64(val); // Big to Little Endian
}

std::wstring BinaryReader::ReadString() {
    uint16_t length = ReadUInt16();
    if (length == 0) return L"";
    if (pos + length > data.size()) throw std::out_of_range("EOF");

    std::string utf8Str((char*)data.data() + pos, length);
    pos += length;

    // Конвертируем UTF-8 из Java в UTF-16 для Windows
    int wSize = MultiByteToWideChar(CP_UTF8, 0, utf8Str.c_str(), (int)utf8Str.length(), NULL, 0);
    std::wstring wStr(wSize, 0);
    MultiByteToWideChar(CP_UTF8, 0, utf8Str.c_str(), (int)utf8Str.length(), &wStr[0], wSize);
    return wStr;
}

std::string BinaryReader::ReadStringUtf8() {
    uint16_t length = ReadUInt16();
    if (length == 0) return "";
    if (pos + length > data.size()) throw std::out_of_range("EOF");
    std::string utf8Str((char*)data.data() + pos, length);
    pos += length;
    return utf8Str;
}

std::vector<uint8_t> BinaryReader::ReadByteArrayWithLength() {
    uint16_t length = ReadUInt16();
    return ReadRawBytes(length);
}

std::vector<uint8_t> BinaryReader::ReadRawBytes(size_t length) {
    if (length == 0) return std::vector<uint8_t>();
    if (pos + length > data.size()) throw std::out_of_range("EOF");

    std::vector<uint8_t> result(data.data() + pos, data.data() + pos + length);
    pos += length;
    return result;
}