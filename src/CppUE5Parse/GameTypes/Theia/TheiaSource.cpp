#include "CppUE5Parse/GameTypes/Theia/TheiaSource.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

#include "CppUE5Parse/Crypto/Blake3.h"

namespace ue5parse {

namespace {

using Words = std::array<std::uint32_t, 8>;

constexpr Words arcRaidersKey = {0xBEDC8A41, 0xC2083AA2, 0x7A40B8E0, 0x07D37C60, 0x16B42333, 0x5F76DE9B, 0x53881F06, 0x107B149C};
constexpr Words marvelTokonKey = {0x99899BE5, 0x3958611C, 0x64BC2227, 0xDDD76F19, 0x356B9B15, 0x3841E7E8, 0xB52A7A85, 0xFA43C8E5};
constexpr Words highguardKey = {0x63490CBF, 0x955C29C9, 0xB8AE5CB3, 0xF6C18D04, 0xA0C7C061, 0xA1F27398, 0xF52305B0, 0x7E12F14A};

constexpr std::uint64_t pageSize = 0x10000;
constexpr std::uint64_t blockSize = 64;
constexpr std::string_view metaMagic = "metadat0";
constexpr std::size_t fileSizeOffset = 80;
constexpr std::size_t masterKeyOffset = fileSizeOffset + 16;
constexpr std::size_t headerSize = 512;
constexpr std::size_t recordSize = 64;
constexpr std::size_t pageKeyOffset = 32;

Words loadWords(std::span<const std::byte, 32> bytes) {
    Words words{};
    std::memcpy(words.data(), bytes.data(), bytes.size());
    return words;
}

const Words* getConstantKey(EGame game) {
    switch (game) {
    case EGame::GAME_ArcRaiders:
        return &arcRaidersKey;
    case EGame::GAME_MARVELTokonFightingSouls:
        return &marvelTokonKey;
    case EGame::GAME_Highguard:
        return &highguardKey;
    default:
        return nullptr;
    }
}

class TheiaSource final : public FileSource {
public:
    TheiaSource(std::unique_ptr<FileSource> encrypted, Words constantKey, Words masterKey, std::vector<Words> pageKeys)
        : encrypted(std::move(encrypted)), constantKey(constantKey), masterKey(masterKey), pageKeys(std::move(pageKeys)) {}

    std::string_view getName() const noexcept override { return encrypted->getName(); }
    std::uint64_t getSize() const noexcept override { return encrypted->getSize(); }

    Result<void> read(std::uint64_t offset, std::span<std::byte> buffer) const noexcept override {
        Result<void> read = encrypted->read(offset, buffer);
        if (!read || buffer.empty())
            return read;
        std::uint64_t end = offset + buffer.size();
        for (std::uint64_t page = offset / pageSize; page <= (end - 1) / pageSize; page++) {
            if (page >= pageKeys.size())
                return fail(ErrorCode::InvalidData, "TheiaSource.read.page", offset);
            std::uint64_t pageStart = page * pageSize;
            std::uint64_t first = std::max(offset, pageStart);
            std::uint64_t last = std::min(end, pageStart + pageSize);
            decryptPage(buffer.subspan(static_cast<std::size_t>(first - offset), static_cast<std::size_t>(last - first)), first - pageStart, page);
        }
        return {};
    }

private:
    void decryptPage(std::span<std::byte> data, std::uint64_t pageOffset, std::uint64_t page) const {
        std::array<std::uint32_t, 16> message{};
        std::ranges::copy(masterKey, message.begin());
        std::ranges::copy(pageKeys[page], message.begin() + 8);
        std::array<std::uint32_t, 16> digest = compressBlake3(constantKey, message, 0, blockSize, 0x11);
        Words state{};
        std::copy_n(digest.begin(), state.size(), state.begin());
        constexpr std::array<std::uint32_t, 16> zeros{};
        std::uint64_t end = pageOffset + data.size();
        for (std::uint64_t block = pageOffset / blockSize; block * blockSize < end; block++) {
            std::array<std::uint32_t, 16> stream = compressBlake3(state, zeros, block, 1, 1 ^ 0x1B);
            std::array<std::byte, blockSize> bytes{};
            std::memcpy(bytes.data(), stream.data(), bytes.size());
            std::uint64_t first = std::max(pageOffset, block * blockSize);
            std::uint64_t last = std::min(end, (block + 1) * blockSize);
            for (std::uint64_t i = first; i < last; i++)
                data[static_cast<std::size_t>(i - pageOffset)] = static_cast<std::byte>(static_cast<std::uint8_t>(data[static_cast<std::size_t>(i - pageOffset)])
                                                                                        - static_cast<std::uint8_t>(bytes[static_cast<std::size_t>(i - block * blockSize)]));
        }
    }

    std::unique_ptr<FileSource> encrypted;
    Words constantKey;
    Words masterKey;
    std::vector<Words> pageKeys;
};

}

bool hasTheiaEncryption(EGame game) {
    return getConstantKey(game) != nullptr;
}

Result<std::unique_ptr<FileSource>> openTheiaSource(std::unique_ptr<FileSource> encrypted, const FileSource& meta, EGame game) {
    const Words* constantKey = getConstantKey(game);
    if (constantKey == nullptr)
        return fail(ErrorCode::UnsupportedVersion, "openTheiaSource.game");
    std::uint64_t pages = (encrypted->getSize() + pageSize - 1) / pageSize;
    if (meta.getSize() < headerSize + pages * recordSize)
        return fail(ErrorCode::InvalidData, "openTheiaSource.metaSize");
    std::vector<std::byte> bytes(static_cast<std::size_t>(headerSize + pages * recordSize));
    Result<void> read = meta.read(0, bytes);
    if (!read)
        return std::unexpected(read.error());
    if (std::memcmp(bytes.data(), metaMagic.data(), metaMagic.size()) != 0)
        return fail(ErrorCode::BadMagic, "openTheiaSource.magic");
    std::uint64_t fileSize = 0;
    std::memcpy(&fileSize, bytes.data() + fileSizeOffset, sizeof(fileSize));
    if (fileSize != encrypted->getSize())
        return fail(ErrorCode::InvalidData, "openTheiaSource.fileSize");
    std::array<std::byte, 64> masterBlock{};
    std::copy_n(bytes.begin() + masterKeyOffset, 32, masterBlock.begin());
    std::array<std::uint8_t, 32> masterHash = hashBlake3(masterBlock);
    std::vector<Words> pageKeys(static_cast<std::size_t>(pages));
    for (std::size_t i = 0; i < pageKeys.size(); i++)
        pageKeys[i] = loadWords(std::span(bytes).subspan(headerSize + i * recordSize + pageKeyOffset).first<32>());
    return std::make_unique<TheiaSource>(std::move(encrypted), *constantKey, loadWords(std::as_bytes(std::span(masterHash))), std::move(pageKeys));
}

}
