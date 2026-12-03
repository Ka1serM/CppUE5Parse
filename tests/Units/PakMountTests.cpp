#include <array>
#include <bit>
#include <cstdint>
#include <cstring>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <mbedtls/aes.h>

#include "CppUE5Parse/Crypto/Decryptor.h"
#include "CppUE5Parse/GameTypes/NevernessToEverness/NevernessToEvernessIni.h"
#include "CppUE5Parse/GameTypes/Snowbreak/SnowbreakLua.h"
#include "CppUE5Parse/GameTypes/Strinova/StrinovaLua.h"
#include "CppUE5Parse/GameTypes/Theia/TheiaSource.h"
#include "CppUE5Parse/GameTypes/ValorantSource/ValorantSourceCrypto.h"
#include "CppUE5Parse/IO/FileSource.h"
#include "CppUE5Parse/VFS/FileSystem.h"
#include "Test.h"

namespace {

using ue5parse::EGame;

class MemorySource final : public ue5parse::FileSource {
public:
    MemorySource(std::string name, std::vector<std::byte> bytes) : name(std::move(name)), bytes(std::move(bytes)) {}

    std::string_view getName() const noexcept override { return name; }
    std::uint64_t getSize() const noexcept override { return bytes.size(); }
    ue5parse::Result<void> read(std::uint64_t offset, std::span<std::byte> buffer) const noexcept override {
        if (offset > bytes.size() || buffer.size() > bytes.size() - offset)
            return ue5parse::fail(ue5parse::ErrorCode::ReadPastEnd, "MemorySource.read", offset);
        std::memcpy(buffer.data(), bytes.data() + offset, buffer.size());
        return {};
    }

private:
    std::string name;
    std::vector<std::byte> bytes;
};

class Bytes {
public:
    template <typename T>
    void put(T value) {
        std::size_t at = data.size();
        data.resize(at + sizeof(T));
        std::memcpy(data.data() + at, &value, sizeof(T));
    }

    void fill(std::size_t count, std::uint8_t value) { data.resize(data.size() + count, static_cast<std::byte>(value)); }

    void append(std::span<const std::byte> bytes) { data.insert(data.end(), bytes.begin(), bytes.end()); }

    void string(std::string_view text) {
        put<std::int32_t>(static_cast<std::int32_t>(text.size() + 1));
        append(std::as_bytes(std::span(text)));
        put<std::uint8_t>(0);
    }

    std::vector<std::byte> data;
};

std::vector<std::byte> toBytes(std::string_view text) {
    auto bytes = std::as_bytes(std::span(text));
    return {bytes.begin(), bytes.end()};
}

//! An LZ4 block of one literal run.
std::vector<std::byte> makeLz4Literals(std::span<const std::byte> literals) {
    Bytes block;
    if (literals.size() < 15) {
        block.put<std::uint8_t>(static_cast<std::uint8_t>(literals.size() << 4));
    } else {
        block.put<std::uint8_t>(0xF0);
        block.put<std::uint8_t>(static_cast<std::uint8_t>(literals.size() - 15));
    }
    block.append(literals);
    return block.data;
}

struct GameForPeaceFile {
    std::uint64_t offset;
    std::uint64_t size;
    std::uint64_t uncompressedSize;
    std::uint32_t method;
    std::uint64_t blockStart;
};

void writeGameForPeaceEntry(Bytes& out, const GameForPeaceFile& file) {
    out.fill(20, 0xAA);
    out.put(file.offset);
    out.put(file.uncompressedSize);
    out.put(file.method);
    out.put(file.size);
    out.fill(21, 0);
    if (file.method != 0) {
        out.put<std::uint32_t>(1);
        out.put(file.blockStart);
        out.put(file.blockStart + file.size);
    }
    out.put<std::uint32_t>(file.method != 0 ? 0x10000 : 0);
    out.put<std::uint8_t>(0);
}

//! Writes a file with its entry header at the end of the pak data.
GameForPeaceFile addGameForPeaceFile(Bytes& pak, std::span<const std::byte> content, bool compressed) {
    std::vector<std::byte> stored = compressed ? makeLz4Literals(content) : std::vector<std::byte>(content.begin(), content.end());
    GameForPeaceFile file{pak.data.size(), stored.size(), content.size(), compressed ? 4u : 0u, 0};
    std::uint64_t headerSize = 20 + 8 + 8 + 4 + 8 + 21 + (compressed ? 4 + 16 : 0) + 4 + 1;
    file.blockStart = file.offset + headerSize;
    writeGameForPeaceEntry(pak, file);
    pak.append(stored);
    return file;
}

void writeGameForPeaceFooter(Bytes& pak, std::uint64_t indexOffset, std::uint64_t indexSize) {
    pak.put<std::uint8_t>(0x6C);
    pak.put<std::uint32_t>(0xFF67FF70);
    pak.put<std::int32_t>(11);
    pak.fill(20, 0);
    pak.put<std::uint64_t>(indexSize ^ 0x8924B0E3298B7069);
    pak.put<std::uint64_t>(indexOffset ^ 0xD74AF37FAA6B020D);
}

std::map<std::string, std::vector<std::byte>> readAllFiles(std::vector<std::byte> pak, EGame game,
                                                           std::unique_ptr<ue5parse::Decryptor> decryptor = nullptr) {
    std::map<std::string, std::vector<std::byte>> out;
    std::vector<std::unique_ptr<ue5parse::FileSource>> sources;
    sources.push_back(std::make_unique<MemorySource>("Test_P.pak", std::move(pak)));
    auto set = ue5parse::readArchives(std::move(sources), std::move(decryptor), nullptr, game);
    if (!set || set->archives.size() != 1)
        return out;
    ue5parse::FileSystem system(std::move(*set));
    std::array<char, 256> buffer{};
    for (const ue5parse::FileEntry& file : system.getFiles()) {
        std::vector<std::byte> content(static_cast<std::size_t>(system.getFileSize(file)));
        if (!system.readFile(file, 0, content))
            continue;
        out.emplace(std::string(system.writePath(file, buffer)), std::move(content));
    }
    return out;
}

constexpr std::array<std::uint8_t, 8> gameForPeaceIniStart = {0x7D, 0x5B, 0x5D, 0x5D, 0x58, 0x57, 0x44, 0x4B};
constexpr std::string_view gameForPeaceIniKey = "123456789234567891345678912456789123567891234678912345789123456891234567912345678";

std::vector<std::byte> makeGameForPeaceIni(std::size_t size) {
    std::vector<std::byte> stored(size);
    for (std::size_t i = 0; i < size; i++)
        stored[i] = static_cast<std::byte>(i < gameForPeaceIniStart.size() ? gameForPeaceIniStart[i] : 0x40 + i);
    return stored;
}

//! The plain file drops the eight byte header that the XOR turns into "Linimass".
bool isGameForPeaceIniPlain(std::span<const std::byte> stored, std::span<const std::byte> read) {
    constexpr std::string_view header = "Linimass";
    if (stored.size() != read.size() + header.size())
        return false;
    for (std::size_t i = 0; i < stored.size(); i++) {
        std::byte plain = stored[i] ^ static_cast<std::byte>(gameForPeaceIniKey[i % gameForPeaceIniKey.size()]);
        if (i < header.size() ? plain != static_cast<std::byte>(header[i]) : plain != read[i - header.size()])
            return false;
    }
    return true;
}

//! An uncompressed file with a zero entry header, and its encoded entry with 32-bit fields.
void addEncodedFile(Bytes& pak, Bytes& encoded, std::string_view content) {
    std::uint32_t offset = static_cast<std::uint32_t>(pak.data.size());
    pak.fill(53, 0);
    pak.append(std::as_bytes(std::span(content)));
    encoded.put<std::uint32_t>((1u << 31) | (1u << 30) | (1u << 29));
    encoded.put(offset);
    encoded.put(static_cast<std::uint32_t>(content.size()));
}

void writeStandardFooter(Bytes& pak, std::uint64_t indexOffset, std::uint64_t indexSize, std::int32_t version = 11, bool encryptedIndex = false) {
    pak.fill(16, 0);
    pak.put<std::uint8_t>(encryptedIndex ? 1 : 0);
    pak.put<std::uint32_t>(0x5A6F12E1);
    pak.put<std::int32_t>(version);
    pak.put(indexOffset);
    pak.put(indexSize);
    pak.fill(20 + 32 * 5, 0);
}

//! A primary index with a directory index and no path hash index.
void writePrimaryIndex(Bytes& out, std::string_view mountPoint, std::int32_t count, std::uint64_t directoryOffset, std::uint64_t directorySize,
                       std::span<const std::byte> encoded) {
    out.string(mountPoint);
    out.put(count);
    out.put<std::uint64_t>(0);
    out.put<std::uint32_t>(0);
    out.put<std::uint32_t>(1);
    out.put(directoryOffset);
    out.put(directorySize);
    out.fill(20, 0);
    out.put<std::int32_t>(static_cast<std::int32_t>(encoded.size()));
    out.append(encoded);
    out.put<std::int32_t>(0);
}

ue5parse::AesKey makeTestKey() {
    ue5parse::AesKey key{};
    for (std::size_t i = 0; i < key.size(); i++)
        key[i] = static_cast<std::byte>(i * 5 + 1);
    return key;
}

std::unique_ptr<ue5parse::Decryptor> makeTestDecryptor() {
    ue5parse::KeyRing ring;
    ring.add(ue5parse::FGuid{}, makeTestKey());
    return std::make_unique<ue5parse::AesDecryptor>(ring);
}

void encryptEcb(std::span<std::byte> data) {
    ue5parse::AesKey key = makeTestKey();
    mbedtls_aes_context context;
    mbedtls_aes_init(&context);
    mbedtls_aes_setkey_enc(&context, reinterpret_cast<const unsigned char*>(key.data()), 256);
    auto* bytes = reinterpret_cast<unsigned char*>(data.data());
    for (std::size_t offset = 0; offset + 16 <= data.size(); offset += 16)
        mbedtls_aes_crypt_ecb(&context, MBEDTLS_AES_ENCRYPT, bytes + offset, bytes + offset);
    mbedtls_aes_free(&context);
}

void putXorString(Bytes& out, std::string_view text, std::uint8_t key) {
    out.put<std::int32_t>(static_cast<std::int32_t>(text.size() + 1));
    for (char c : text)
        out.put<std::uint8_t>(static_cast<std::uint8_t>(c) ^ key);
    out.put<std::uint8_t>(key);
}

}

TEST(crystalOfAtlanNamesHashedFilesAfterDirectory) {
    Bytes pak;
    Bytes encoded;
    addEncodedFile(pak, encoded, "alpha");
    addEncodedFile(pak, encoded, "bravo");
    Bytes directory;
    directory.put<std::int32_t>(1);
    directory.string("/");
    directory.put<std::int32_t>(1);
    directory.string("a.txt");
    directory.put<std::int32_t>(0);
    directory.put<std::int32_t>(2);
    directory.put<std::uint64_t>(111);
    directory.put<std::int32_t>(0);
    directory.put<std::uint64_t>(222);
    directory.put<std::int32_t>(12);
    std::uint64_t directoryOffset = pak.data.size();
    pak.append(directory.data);
    std::uint64_t indexOffset = pak.data.size();
    pak.put<std::int32_t>(2);
    pak.string("../../../Seria/Content/");
    pak.fill(3, 0);
    pak.put<std::uint64_t>(0);
    pak.put<std::int32_t>(static_cast<std::int32_t>(encoded.data.size()));
    pak.append(encoded.data);
    pak.fill(8, 0);
    pak.put<std::uint32_t>(1);
    pak.put(directoryOffset);
    pak.put<std::uint64_t>(directory.data.size());
    std::uint64_t indexSize = pak.data.size() - indexOffset;
    pak.put<std::uint8_t>(0);
    pak.put<std::int32_t>(11);
    pak.put(indexSize);
    pak.fill(20, 0);
    pak.put(indexOffset);
    pak.put<std::uint32_t>(0x22CE976A);
    pak.fill(16 + 32 * 5, 0);

    auto files = readAllFiles(std::move(pak.data), EGame::GAME_CrystalOfAtlan);
    REQUIRE(files.size() == 2);
    CHECK(files["Seria/Content/a.txt"] == toBytes("alpha"));
    CHECK(files["Seria/Content/222"] == toBytes("bravo"));
}

TEST(dragonSwordDecodesIndexStrings) {
    Bytes pak;
    Bytes encoded;
    addEncodedFile(pak, encoded, "delta");
    constexpr std::uint8_t entryKey = 0x37;
    for (std::byte& value : encoded.data)
        value ^= std::byte{entryKey};
    REQUIRE(encoded.data[5] == std::byte{entryKey});
    Bytes directory;
    directory.put<std::int32_t>(1);
    putXorString(directory, "/Maps/", 0x21);
    directory.put<std::int32_t>(1);
    putXorString(directory, "d.txt", 0x42);
    directory.put<std::int32_t>(0);
    std::uint64_t directoryOffset = pak.data.size();
    pak.append(directory.data);
    std::uint64_t indexOffset = pak.data.size();
    putXorString(pak, "../../../Game/", 0x5A);
    pak.put<std::int32_t>(1);
    pak.put<std::uint64_t>(0);
    pak.put<std::uint32_t>(1);
    pak.fill(36, 0);
    pak.put<std::uint32_t>(1);
    pak.put(directoryOffset);
    pak.put<std::uint64_t>(directory.data.size());
    pak.fill(20, 0);
    pak.put<std::int32_t>(static_cast<std::int32_t>(encoded.data.size()));
    pak.append(encoded.data);
    pak.put<std::int32_t>(0);
    writeStandardFooter(pak, indexOffset, pak.data.size() - indexOffset);

    auto files = readAllFiles(std::move(pak.data), EGame::GAME_DragonSwordAwakening);
    REQUIRE(files.size() == 1);
    CHECK(files["Game/Maps/d.txt"] == toBytes("delta"));
}

TEST(gameForPeaceOldIndexReadsDirectoryAfterIndex) {
    Bytes pak;
    std::vector<std::byte> ini = makeGameForPeaceIni(100);
    std::vector<std::byte> text = toBytes("plain text");
    GameForPeaceFile iniFile = addGameForPeaceFile(pak, ini, true);
    GameForPeaceFile textFile = addGameForPeaceFile(pak, text, false);
    GameForPeaceFile copyFile = addGameForPeaceFile(pak, ini, false);
    std::uint64_t indexOffset = pak.data.size();
    pak.string("../../../Game/");
    pak.put<std::int32_t>(3);
    writeGameForPeaceEntry(pak, iniFile);
    writeGameForPeaceEntry(pak, textFile);
    writeGameForPeaceEntry(pak, copyFile);
    std::uint64_t indexSize = pak.data.size() - indexOffset;
    Bytes directory;
    directory.put<std::int64_t>(2);
    directory.string("/");
    directory.put<std::int64_t>(1);
    directory.string("Config.ini");
    directory.put<std::int32_t>(0);
    directory.string("/Data/");
    directory.put<std::int64_t>(2);
    directory.string("Notes.txt");
    directory.put<std::int32_t>(1);
    directory.string("Stored.ini");
    directory.put<std::int32_t>(2);
    pak.put<std::int64_t>(static_cast<std::int64_t>(directory.data.size()));
    pak.append(directory.data);
    writeGameForPeaceFooter(pak, indexOffset, indexSize);

    auto files = readAllFiles(std::move(pak.data), EGame::GAME_GameForPeace);
    REQUIRE(files.size() == 3);
    REQUIRE(files.contains("Game/Config.ini"));
    REQUIRE(files.contains("Game/Data/Notes.txt"));
    REQUIRE(files.contains("Game/Data/Stored.ini"));
    CHECK(isGameForPeaceIniPlain(ini, files["Game/Config.ini"]));
    CHECK(files["Game/Data/Notes.txt"] == text);
    CHECK(isGameForPeaceIniPlain(ini, files["Game/Data/Stored.ini"]));
}

TEST(gameForPeaceMapIndexReadsNamesBeforeEntries) {
    Bytes pak;
    std::vector<std::byte> ini = makeGameForPeaceIni(30);
    GameForPeaceFile iniFile = addGameForPeaceFile(pak, ini, true);
    std::uint64_t indexOffset = pak.data.size();
    pak.string("../../../Game/");
    pak.put<std::int32_t>(1);
    pak.string("Config/Default.ini");
    writeGameForPeaceEntry(pak, iniFile);
    writeGameForPeaceFooter(pak, indexOffset, pak.data.size() - indexOffset);

    auto files = readAllFiles(std::move(pak.data), EGame::GAME_GameForPeace);
    REQUIRE(files.contains("Game/Config/Default.ini"));
    CHECK(isGameForPeaceIniPlain(ini, files["Game/Config/Default.ini"]));
}

TEST(snowbreakLuaDecryptsFullBlocks) {
    constexpr std::uint8_t stored[] = {0xBC, 0x08, 0xD7, 0x48, 0xB4, 0x0B, 0xBA, 0xD3, 0x65, 0x83, 0x04, 0xDC, 0x16, 0x3E, 0xD0, 0xDC, 0x58, 0xB1, 0x82, 0x3F,
                                       0x7A, 0xE6, 0x72, 0xF7, 0x39, 0xE7, 0x82, 0xC2, 0x38, 0xF1, 0xD6, 0x5F, 0xA5, 0xB2, 0xBF, 0xCC, 0xD9, 0xE6, 0xF3, 0x00};
    std::vector<std::byte> file(sizeof(stored));
    std::memcpy(file.data(), stored, sizeof(stored));
    ue5parse::decryptSnowbreakLua(file);
    bool plain = true;
    for (std::size_t i = 0; i < file.size(); i++)
        plain = plain && file[i] == static_cast<std::byte>((i * 13 + 5) & 0xFF);
    CHECK(plain);
}

TEST(strinovaLuaRepeatsKey) {
    std::vector<std::byte> file(300);
    ue5parse::decryptStrinovaLua(file);
    CHECK(file[0] != std::byte{0});
    CHECK(file[256] == file[0]);
    CHECK(file[299] == file[43]);
    ue5parse::decryptStrinovaLua(file);
    CHECK(file[0] == std::byte{0});
}

TEST(nevernessToEvernessIniDecryptsLines) {
    std::string text = "\xEF\xBB\xBF[Section]\r\nv6woPXmFxN8/pPP5J2WLPKXwkxXeeP6bMbay8tZrYAk=\r\n\nplain=2\n";
    auto decrypted = ue5parse::decryptNevernessToEvernessIni(toBytes(text));
    REQUIRE(decrypted.has_value());
    CHECK(*decrypted == toBytes("[Section]\r\nKey=Value\r\nOther=1\r\nplain=2\r\n"));

    auto chinese = ue5parse::decryptNevernessToEvernessIni(toBytes("/0oOCXjH1ufQqG0sA6MyAg==\n"));
    REQUIRE(chinese.has_value());
    CHECK(*chinese == toBytes("Cn=1\r\n"));

    auto blank = ue5parse::decryptNevernessToEvernessIni(toBytes(" \r\n"));
    REQUIRE(blank.has_value());
    CHECK(*blank == toBytes(" \r\n"));

    CHECK(!ue5parse::decryptNevernessToEvernessIni(toBytes("AAAAAAAAAAAAAAAAAAAAAA==\n")).has_value());
}

TEST(sortedDirectoryIndexReadsFlatNames) {
    Bytes pak;
    Bytes encoded;
    addEncodedFile(pak, encoded, "alpha");
    addEncodedFile(pak, encoded, "bravo");
    Bytes directory;
    directory.put<std::int32_t>(0x50464451);
    directory.put<std::int32_t>(2);
    directory.put<std::int32_t>(3);
    directory.put<std::int32_t>(1);
    directory.put<std::int32_t>(4 + 4 + 1 + 4 + 4 + 5);
    directory.put<std::int32_t>(15);
    directory.put<std::int32_t>(1);
    directory.put<std::int32_t>(0);
    directory.put<std::uint64_t>(0x1234);
    directory.put<std::int32_t>(0);
    directory.fill(3 * 4, 0);
    for (std::int32_t start : {0, 1, 3})
        directory.put(start);
    for (std::int32_t offset : {0, 5, 10, 15})
        directory.put(offset);
    for (std::int32_t location : {0, 12, INT32_MIN})
        directory.put(location);
    directory.put<std::int32_t>(0);
    directory.put<std::int32_t>(1);
    directory.append(toBytes("/"));
    directory.put<std::int32_t>(1);
    directory.put<std::int32_t>(5);
    directory.append(toBytes("Maps/"));
    directory.append(toBytes("a.txtb.txtc.txt"));
    std::uint64_t directoryOffset = pak.data.size();
    pak.append(directory.data);
    std::uint64_t indexOffset = pak.data.size();
    writePrimaryIndex(pak, "../../../Game/", 2, directoryOffset, directory.data.size(), encoded.data);
    writeStandardFooter(pak, indexOffset, pak.data.size() - indexOffset, 13);

    auto files = readAllFiles(std::move(pak.data), EGame::GAME_UE5_7);
    REQUIRE(files.size() == 2);
    CHECK(files["Game/a.txt"] == toBytes("alpha"));
    CHECK(files["Game/Maps/b.txt"] == toBytes("bravo"));
}

TEST(aesCtrPakDecryptsIndexesAndEntries) {
    ue5parse::KeyRing ring;
    ring.add(ue5parse::FGuid{}, makeTestKey());
    ue5parse::AesDecryptor cipher(ring);
    auto crypt = [&](std::span<std::byte> data, std::uint8_t ivByte) {
        ue5parse::DecryptRequest request;
        request.method = ue5parse::EncryptionMethod::AesCtr;
        request.iv.fill(std::byte{ivByte});
        request.data = data;
        return static_cast<bool>(cipher.decrypt(request));
    };

    Bytes pak;
    std::string_view content = "encrypted with counters";
    std::uint32_t offset = static_cast<std::uint32_t>(pak.data.size());
    pak.fill(53, 0);
    std::vector<std::byte> stored = toBytes(content);
    stored.resize(32, std::byte{0});
    REQUIRE(crypt(stored, 0x31));
    pak.append(stored);
    Bytes encoded;
    encoded.put<std::uint32_t>((1u << 31) | (1u << 30) | (1u << 29) | (1u << 22));
    encoded.put(offset);
    encoded.put(static_cast<std::uint32_t>(content.size()));
    encoded.fill(12, 0x31);

    Bytes directory;
    directory.put<std::int32_t>(1);
    directory.string("/");
    directory.put<std::int32_t>(1);
    std::string_view name = "secret.txt";
    directory.put<std::int32_t>(static_cast<std::int32_t>(name.size()));
    directory.append(std::as_bytes(std::span(name)));
    directory.put<std::int32_t>(0);
    REQUIRE(crypt(directory.data, 0x22));
    std::uint64_t directoryOffset = pak.data.size();
    pak.append(directory.data);
    Bytes primary;
    writePrimaryIndex(primary, "../../../Game/", 1, directoryOffset, directory.data.size(), encoded.data);
    REQUIRE(crypt(primary.data, 0x11));
    std::uint64_t indexOffset = pak.data.size();
    pak.append(primary.data);
    pak.fill(16, 0);
    pak.put<std::uint8_t>(1);
    pak.put<std::uint32_t>(0x5A6F12E1);
    pak.put<std::int32_t>(15);
    pak.put(indexOffset);
    pak.put<std::uint64_t>(primary.data.size());
    pak.fill(20 + 32 * 5, 0);
    pak.put<std::int32_t>(7);
    pak.put<std::uint8_t>(2);
    pak.fill(12, 0x11);
    pak.fill(12, 0x00);
    pak.fill(12, 0x22);

    auto files = readAllFiles(std::move(pak.data), EGame::GAME_UE6_0, makeTestDecryptor());
    REQUIRE(files.size() == 1);
    CHECK(files["Game/secret.txt"] == toBytes(content));
}

TEST(seaOfThievesIndexDecryptsEachString) {
    auto putString = [](Bytes& out, std::string_view text) {
        std::vector<std::byte> stored = toBytes(text);
        stored.resize((text.size() + 15) / 16 * 16, std::byte{0});
        encryptEcb(stored);
        out.put<std::int32_t>(static_cast<std::int32_t>(text.size()));
        out.put<std::int32_t>(static_cast<std::int32_t>(stored.size()));
        out.append(stored);
    };
    Bytes pak;
    std::string_view content = "ship";
    pak.fill(54, 0);
    pak.append(toBytes(content));
    std::uint64_t indexOffset = pak.data.size();
    pak.fill(2, 0);
    putString(pak, "../../../Athena/");
    pak.put<std::int32_t>(1);
    pak.put<std::uint64_t>(0);
    pak.put<std::uint64_t>(content.size());
    pak.put<std::uint64_t>(content.size());
    pak.put<std::uint32_t>(0);
    pak.fill(20, 0);
    pak.put<std::uint8_t>(0);
    pak.put<std::uint8_t>(0);
    pak.put<std::uint32_t>(0);
    putString(pak, "Maps/s.txt");
    std::uint64_t indexSize = pak.data.size() - indexOffset;
    pak.fill(16, 0);
    pak.put<std::uint8_t>(1);
    pak.put<std::uint32_t>(0x5A6F12E1);
    pak.put<std::int32_t>(4);
    pak.put(indexOffset);
    pak.put(indexSize);
    pak.fill(20, 0);

    auto files = readAllFiles(std::move(pak.data), EGame::GAME_SeaOfThieves, makeTestDecryptor());
    REQUIRE(files.size() == 1);
    CHECK(files["Athena/Maps/s.txt"] == toBytes(content));
}

namespace {

//! A Zstd frame with one raw block.
std::vector<std::byte> makeRawZstdFrame(std::span<const std::byte> content) {
    Bytes frame;
    frame.put<std::uint32_t>(0xFD2FB528);
    frame.put<std::uint8_t>(0x20);
    frame.put<std::uint8_t>(static_cast<std::uint8_t>(content.size()));
    std::uint32_t header = 1 | static_cast<std::uint32_t>(content.size() << 3);
    frame.put<std::uint8_t>(static_cast<std::uint8_t>(header));
    frame.put<std::uint8_t>(static_cast<std::uint8_t>(header >> 8));
    frame.put<std::uint8_t>(static_cast<std::uint8_t>(header >> 16));
    frame.append(content);
    return frame.data;
}

void writePubgMobileEntry(Bytes& out, std::uint64_t offset, std::uint64_t size, std::uint64_t uncompressedSize, std::int32_t method,
                          std::span<const ue5parse::FPakCompressedBlock> blocks, std::uint32_t blockSize, bool encrypted, std::int32_t encryptionMethod,
                          std::uint32_t keyId) {
    out.fill(20, 0);
    out.put(offset);
    out.put(uncompressedSize);
    out.put(method);
    out.put(size);
    out.fill(21, 0);
    if (method != 0) {
        out.put(static_cast<std::uint32_t>(blocks.size()));
        for (const ue5parse::FPakCompressedBlock& block : blocks) {
            out.put(block.start);
            out.put(block.end);
        }
    }
    out.put(blockSize);
    out.put<std::uint8_t>(encrypted ? 1 : 0);
    out.put(encryptionMethod);
    out.put(keyId);
}

}

TEST(pubgMobilePakReadsChainedXorAndShuffledBlocks) {
    Bytes pak;
    std::string_view xorContent = "PUBG Mobile chained XOR content.";
    std::vector<std::byte> stored = toBytes(xorContent);
    constexpr std::array<std::uint8_t, 4> xorKey = {0xE5, 0x5B, 0x4E, 0xD1};
    for (std::size_t i = stored.size(); i-- > 4;)
        stored[i] ^= stored[i - 4];
    for (std::size_t i = 0; i < 4; i++)
        stored[i] ^= static_cast<std::byte>(xorKey[i]);
    std::uint64_t xorOffset = pak.data.size();
    pak.append(stored);

    //! CUE4Parse stores logical block 0 of a four-block shuffled entry at position 3, and blocks 1 to 3 at positions 0 to 2.
    std::string_view zstdContent = "pubg shuffled!!!";
    std::vector<std::byte> plain = toBytes(zstdContent);
    constexpr std::size_t storedOrder[] = {1, 2, 3, 0};
    std::vector<ue5parse::FPakCompressedBlock> blocks;
    std::uint64_t zstdOffset = pak.data.size();
    for (std::size_t logical : storedOrder) {
        std::vector<std::byte> frame = makeRawZstdFrame(std::span(plain).subspan(logical * 4, 4));
        blocks.push_back({pak.data.size(), pak.data.size() + frame.size()});
        pak.append(frame);
    }
    std::uint64_t zstdSize = pak.data.size() - zstdOffset;

    Bytes index;
    index.string("../../../Game/");
    index.put<std::int32_t>(2);
    writePubgMobileEntry(index, xorOffset, stored.size(), xorContent.size(), 0, {}, 0, true, 16, 0);
    writePubgMobileEntry(index, zstdOffset, zstdSize, plain.size(), 6, blocks, 4, false, 17, 0x01000005);
    index.put<std::int64_t>(1);
    index.string("/");
    index.put<std::int64_t>(2);
    index.string("xor.txt");
    index.put<std::int32_t>(-1);
    index.string("zstd.txt");
    index.put<std::int32_t>(-2);
    std::uint64_t indexOffset = pak.data.size();
    pak.append(index.data);

    pak.put<std::uint8_t>(0x01);
    pak.put<std::uint32_t>(0x5A6F12E1 ^ 0xA0116E7);
    pak.put<std::int32_t>(11);
    pak.fill(20, 0);
    pak.put<std::uint64_t>(index.data.size() ^ 0x1FFBEE0AB84D0C43);
    pak.put<std::uint64_t>(indexOffset ^ 0xA6D17AB4D4783A41);

    auto files = readAllFiles(std::move(pak.data), EGame::GAME_PUBGMobile);
    REQUIRE(files.size() == 2);
    CHECK(files["Game/xor.txt"] == toBytes(xorContent));
    CHECK(files["Game/zstd.txt"] == plain);
}

namespace {

//! A VALORANT: Source pak with a fake RSA block at the start, an index after it and the XORed footer.
std::vector<std::byte> makeValorantSourcePak(std::int64_t rsaSize) {
    constexpr std::uint64_t indexOffset = 256;
    constexpr std::uint64_t indexSize = 32;
    Bytes pak;
    pak.fill(256 + indexSize, 0x5A);
    Bytes footer;
    footer.put<std::uint32_t>(0x167C2AB4);
    footer.put<std::int32_t>(11);
    footer.put<std::uint32_t>(2);
    footer.put<std::uint32_t>(3);
    footer.put<std::uint32_t>(4);
    footer.put<std::uint32_t>(0);
    footer.put<std::uint8_t>(0);
    footer.put<std::uint8_t>(1);
    footer.put<std::int64_t>(0);
    footer.fill(2 % 5 + 1 + 8, 0);
    footer.put<std::uint64_t>((indexOffset & ue5parse::valorantSourceHighNibbles) | (indexSize & ue5parse::valorantSourceLowNibbles));
    footer.fill(3 % 5 + 1, 0);
    footer.put<std::int64_t>(rsaSize);
    footer.fill(8 + 4 % 5 + 1 + 8, 0);
    footer.put<std::uint64_t>((indexOffset & ue5parse::valorantSourceLowNibbles) | (indexSize & ue5parse::valorantSourceHighNibbles));
    footer.fill(126 - footer.data.size(), 0);
    footer.fill(5 * 32, 0);
    std::memcpy(footer.data.data() + 126, "Oodle", 5);
    ue5parse::xorValorantSourceFooter(footer.data);
    pak.append(footer.data);
    return pak.data;
}

}

TEST(valorantSourceFooterReachesPakKeyBlock) {
    MemorySource pak("Test_P.pak", makeValorantSourcePak(256));
    auto info = ue5parse::readPakInfo(pak, EGame::GAME_ValorantSource);
    REQUIRE(!info);
    CHECK(std::string_view(info.error().where).starts_with("decodeTencentOaep") || std::string_view(info.error().where) == "decryptTencentRsa");
    MemorySource badSize("Test_P.pak", makeValorantSourcePak(255));
    auto badInfo = ue5parse::readPakInfo(badSize, EGame::GAME_ValorantSource);
    REQUIRE(!badInfo);
    CHECK(std::string_view(badInfo.error().where) == "readValorantSourcePakKey.range");
}

TEST(arenaBreakoutFootersFindTheIndex) {
    auto encode = [](std::uint64_t value, std::uint64_t finalXor) { return std::rotl(value ^ finalXor, 23) ^ 0xD72CAC4E59907DA0; };
    Bytes infinite;
    infinite.fill(100, 0);
    infinite.fill(16, 0);
    infinite.put<std::int32_t>(11);
    infinite.put<std::uint32_t>(0x53647586);
    infinite.put<std::uint8_t>(0);
    infinite.fill(20, 0);
    infinite.put<std::uint64_t>(encode(10, 0xD3A512));
    infinite.put<std::uint64_t>(encode(20, 0xB640093C));
    infinite.fill(5 * 32, 0);
    MemorySource infiniteSource("Test_P.pak", infinite.data);
    auto infiniteInfo = ue5parse::readPakInfo(infiniteSource, EGame::GAME_ArenaBreakoutInfinite);
    REQUIRE(infiniteInfo);
    CHECK(infiniteInfo->indexOffset == 10);
    CHECK(infiniteInfo->indexSize == 20);

    Bytes mobile;
    mobile.fill(100, 0);
    mobile.put<std::uint32_t>(0x53647586);
    mobile.put<std::uint8_t>(0);
    mobile.put<std::int64_t>(30);
    mobile.put<std::int64_t>(40);
    mobile.fill(20, 0);
    mobile.put<std::int32_t>(11);
    mobile.fill(5 * 32, 0);
    MemorySource mobileSource("Test_P.pak", mobile.data);
    auto mobileInfo = ue5parse::readPakInfo(mobileSource, EGame::GAME_ArenaBreakoutMobile);
    REQUIRE(mobileInfo);
    CHECK(mobileInfo->indexOffset == 40);
    CHECK(mobileInfo->indexSize == 30);
    CHECK(mobileInfo->footerSize == 205);
}

TEST(theiaSourceMatchesCue4Parse) {
    //! The meta file is 640 bytes of i * 7 + 3 with the magic and the file size written over them.
    constexpr std::uint64_t fileSize = 0x10000 + 200;
    std::vector<std::byte> meta(512 + 2 * 64);
    for (std::size_t i = 0; i < meta.size(); i++)
        meta[i] = static_cast<std::byte>(i * 7 + 3);
    std::memcpy(meta.data(), "metadat0", 8);
    std::memcpy(meta.data() + 80, &fileSize, sizeof(fileSize));
    struct Vector {
        EGame game;
        std::uint64_t offset;
        std::string_view expected;
    };
    constexpr Vector vectors[] = {
        {EGame::GAME_ArcRaiders, 5, "E49FDC672A5239ED8E2AAEDE388BBB8402F2D8ED477F0E26617AEEF8A4C10846B315550A4CCF5545E976B7C4502CF39A70A3A6E52CB808C758B495904A32221EB50E6312622C"},
        {EGame::GAME_ArcRaiders, 0xFFD8, "1D094CAD1C7AAFD51D5EBC3FDFA632E1F5A0FC03F80177CE51DDFA7B100BA3DE7EED5668207F16C65B7C3A1A5B8BC4F51879E937F15CE2D302F8866A0EB85BEA5E9A172F0D9E4F9920EE6914F5020FA11022F18DAE326FFAC999C534DC387D35B00E56AC"},
        {EGame::GAME_MARVELTokonFightingSouls, 5, "E2390CC9F21487E9348C55A3531C63EC40B929308741496BA14C6233967A433F95577F279EE35145CD4C24FABE1D680CF17ECEB0D276D17B132706FA8F0DE05892FB95F916DC"},
        {EGame::GAME_Highguard, 0xFFD8, "0A19A13B9428F4F24498091A1CCF45AF4BD0790716EE141F14D367C2FC3F5DD4330ED70810452353DC752F2737CA2DC052B15F9F5BABDE964F618D5FFBC4A7AA29EA6B7EF603A8926B8CF4C4FA51C8D250350458D42E6131FC30046280CD583E87F15610"},
    };
    for (const Vector& vector : vectors) {
        std::size_t length = vector.expected.size() / 2;
        std::vector<std::byte> encrypted(fileSize);
        for (std::size_t i = 0; i < length; i++)
            encrypted[vector.offset + i] = static_cast<std::byte>(i * 7 + 3);
        MemorySource metaSource("Test.ucas.meta", meta);
        auto source = ue5parse::openTheiaSource(std::make_unique<MemorySource>("Test.ucas", std::move(encrypted)), metaSource, vector.game);
        REQUIRE(source);
        std::vector<std::byte> read(length);
        REQUIRE((*source)->read(vector.offset, read));
        std::string hex;
        for (std::byte value : read) {
            constexpr std::string_view digits = "0123456789ABCDEF";
            hex += digits[static_cast<std::uint8_t>(value) >> 4];
            hex += digits[static_cast<std::uint8_t>(value) & 15];
        }
        CHECK(hex == vector.expected);
    }
    MemorySource metaSource("Test.ucas.meta", meta);
    CHECK(!ue5parse::openTheiaSource(std::make_unique<MemorySource>("Test.ucas", std::vector<std::byte>(100)), metaSource, EGame::GAME_ArcRaiders));
    CHECK(!ue5parse::openTheiaSource(std::make_unique<MemorySource>("Test.ucas", std::vector<std::byte>(fileSize)), metaSource, EGame::GAME_UE5_3));
}

TEST(ue3GamesMountLooseFiles) {
    auto mount = [](EGame game) {
        std::vector<std::unique_ptr<ue5parse::FileSource>> sources;
        sources.push_back(std::make_unique<MemorySource>("Core.u", std::vector<std::byte>{std::byte{1}, std::byte{2}}));
        sources.push_back(std::make_unique<MemorySource>("Textures.tfc", std::vector<std::byte>{std::byte{3}}));
        return ue5parse::readArchives(std::move(sources), nullptr, nullptr, game);
    };
    auto modern = mount(EGame::GAME_UE4_27);
    REQUIRE(modern.has_value());
    CHECK(modern->archives.empty());
    auto set = mount(EGame::GAME_RocketLeague);
    REQUIRE(set.has_value());
    REQUIRE(set->archives.size() == 1);
    CHECK(set->archives[0].kind == ue5parse::ArchiveKind::Loose);
    ue5parse::FileSystem system(std::move(*set));
    CHECK(system.getFiles().size() == 2);
    std::optional<ue5parse::FileEntry> core = system.findFile("Core.u");
    REQUIRE(core.has_value());
    REQUIRE(system.getFileSize(*core) == 2);
    std::array<std::byte, 2> content{};
    REQUIRE(system.readFile(*core, 0, content).has_value());
    CHECK(content[1] == std::byte{2});
    std::optional<ue5parse::FileEntry> cache = system.findFile("Textures.tfc");
    REQUIRE(cache.has_value());
    CHECK(system.getFileSize(*cache) == 1);
}
