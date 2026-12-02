#include "CppUE5Parse/GameTypes/GameForPeace/GameForPeaceIni.h"

#include <array>
#include <cstdint>
#include <cstring>

namespace ue5parse {

namespace {

constexpr std::uint64_t gameForPeaceIniMagic = 0x4B4457585D5D5B7D;
constexpr char gameForPeacePlainMagic[8] = {'L', 'i', 'n', 'i', 'm', 'a', 's', 's'};

//! The nine rotations of "123456789".
constexpr std::array<std::uint8_t, 81> gameForPeaceIniKey = {
    0x31, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37, 0x38, 0x39,
    0x32, 0x33, 0x34, 0x35, 0x36, 0x37, 0x38, 0x39, 0x31,
    0x33, 0x34, 0x35, 0x36, 0x37, 0x38, 0x39, 0x31, 0x32,
    0x34, 0x35, 0x36, 0x37, 0x38, 0x39, 0x31, 0x32, 0x33,
    0x35, 0x36, 0x37, 0x38, 0x39, 0x31, 0x32, 0x33, 0x34,
    0x36, 0x37, 0x38, 0x39, 0x31, 0x32, 0x33, 0x34, 0x35,
    0x37, 0x38, 0x39, 0x31, 0x32, 0x33, 0x34, 0x35, 0x36,
    0x38, 0x39, 0x31, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37,
    0x39, 0x31, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37, 0x38,
};

bool isEncrypted(std::span<const std::byte> file) {
    std::uint64_t start = 0;
    std::memcpy(&start, file.data(), sizeof(start));
    return start == gameForPeaceIniMagic;
}

bool isPlain(std::span<const std::byte> file) {
    return std::memcmp(file.data(), gameForPeacePlainMagic, sizeof(gameForPeacePlainMagic)) == 0;
}

}

void decryptGameForPeaceIni(std::vector<std::byte>& file) {
    if (file.size() < sizeof(gameForPeacePlainMagic))
        return;
    if (isEncrypted(file)) {
        for (std::size_t i = 0; i < file.size(); i++)
            file[i] ^= static_cast<std::byte>(gameForPeaceIniKey[i % gameForPeaceIniKey.size()]);
    } else if (!isPlain(file)) {
        return;
    }
    file.erase(file.begin(), file.begin() + sizeof(gameForPeacePlainMagic));
}

std::uint64_t getGameForPeaceIniSize(std::span<const std::byte, 8> start, std::uint64_t size) {
    if (size < start.size() || (!isEncrypted(start) && !isPlain(start)))
        return size;
    return size - start.size();
}

}
