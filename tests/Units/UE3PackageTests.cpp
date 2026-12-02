#include <algorithm>
#include <cstdint>
#include <cstring>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include <mbedtls/aes.h>

#include "CppUE5Parse/Compress/Decompressor.h"
#include "CppUE5Parse/Core/Result.h"
#include "CppUE5Parse/Package/LegacyPackage.h"
#include "Test.h"

namespace {

using ue5parse::Codecs;
using ue5parse::EGame;
using ue5parse::ErrorCode;
using ue5parse::parseUE3PackageHeader;

constexpr std::uint32_t packageTag = 0x9E2A83C1;
constexpr std::uint32_t exportData = 0xDEADBEEF;
constexpr std::string_view names[] = {"None", "Core", "Package", "Class", "Engine", "StaticMesh", "MyMesh"};

class Writer {
public:
    template <typename T>
    void put(T value) {
        std::size_t at = bytes.size();
        bytes.resize(at + sizeof(T));
        std::memcpy(bytes.data() + at, &value, sizeof(T));
    }

    void zeros(std::size_t count) { bytes.resize(bytes.size() + count); }

    void string(std::string_view text) {
        put<std::int32_t>(static_cast<std::int32_t>(text.size() + 1));
        for (char c : text)
            put(c);
        put('\0');
    }

    void name(std::int32_t index) {
        put(index);
        put<std::int32_t>(0);
    }

    template <typename T>
    void patch(std::size_t at, T value) {
        std::memcpy(bytes.data() + at, &value, sizeof(T));
    }

    std::size_t size() const { return bytes.size(); }

    std::vector<std::byte> bytes;
};

struct UE3Fields {
    EGame game = EGame::GAME_UE3_0;
    std::int32_t version = 845;
    std::int32_t licensee = 0;
    std::uint32_t compressionFlags = 0;
    bool chunk = false;
};

struct UE3Package {
    Writer out;
    std::size_t totalHeaderSizeAt = 0;
    std::size_t nameOffsetAt = 0;
    std::size_t exportOffsetAt = 0;
    std::size_t importOffsetAt = 0;
    std::size_t chunkAt = 0;
    std::size_t rocketLeagueAt = 0;
    std::size_t summaryEnd = 0;
    std::size_t serialOffsetAt = 0;
};

bool hasWideOffsets(const UE3Fields& fields) {
    return fields.game == EGame::GAME_RocketLeague && fields.licensee > 22;
}

std::size_t chunkSize(const UE3Fields& fields) {
    return (hasWideOffsets(fields) ? 24 : 16) + (fields.game == EGame::GAME_RocketLeague && fields.licensee >= 33 ? 12 : 0);
}

void writeChunk(Writer& out, const UE3Fields& fields, std::int64_t uncompressedOffset, std::int32_t uncompressedSize, std::int64_t compressedOffset,
                std::int32_t compressedSize) {
    if (hasWideOffsets(fields))
        out.put(uncompressedOffset);
    else
        out.put(static_cast<std::int32_t>(uncompressedOffset));
    out.put(uncompressedSize);
    if (hasWideOffsets(fields))
        out.put(compressedOffset);
    else
        out.put(static_cast<std::int32_t>(compressedOffset));
    out.put(compressedSize);
    if (fields.game == EGame::GAME_RocketLeague && fields.licensee >= 33)
        out.zeros(12);
}

void writeSummary(const UE3Fields& fields, UE3Package& package) {
    Writer& out = package.out;
    const std::int32_t version = fields.version;
    out.put(packageTag);
    out.put<std::int32_t>((fields.licensee << 16) | version);
    if (fields.game == EGame::GAME_MortalRoyale)
        out.zeros(4);
    package.totalHeaderSizeAt = out.size();
    out.put<std::int32_t>(0);
    out.string("None");
    out.put<std::uint32_t>(0x8);
    out.put<std::int32_t>(static_cast<std::int32_t>(std::size(names)));
    package.nameOffsetAt = out.size();
    out.put<std::int32_t>(0);
    out.put<std::int32_t>(1);
    package.exportOffsetAt = out.size();
    out.put<std::int32_t>(0);
    if (fields.game == EGame::GAME_APBReloaded && fields.licensee > 29)
        out.zeros(4);
    if (fields.game == EGame::GAME_APBReloaded && fields.licensee > 28)
        out.zeros(20);
    out.put<std::int32_t>(2);
    package.importOffsetAt = out.size();
    out.put<std::int32_t>(0);
    if (version >= 415)
        out.zeros(4);
    if (version >= 623)
        out.zeros(12);
    if (version >= 584)
        out.zeros(4);
    out.zeros(16);
    out.put<std::int32_t>(1);
    if (fields.game == EGame::GAME_APBReloaded && fields.licensee > 32)
        out.zeros(16);
    out.zeros(version > 322 ? 12 : 8);
    out.zeros(8);
    out.put(fields.compressionFlags);
    out.put<std::int32_t>(fields.chunk ? 1 : 0);
    package.chunkAt = out.size();
    if (fields.chunk)
        out.zeros(chunkSize(fields));
    out.zeros(4);
    if (version >= 516) {
        out.put<std::int32_t>(1);
        out.string("Extra");
    }
    if (version >= 767) {
        out.put<std::int32_t>(1);
        out.zeros(20);
        out.put<std::int32_t>(1);
        out.zeros(4);
    }
    if (fields.game == EGame::GAME_SuddenAttack2)
        out.zeros(8);
    package.rocketLeagueAt = out.size();
    if (fields.game == EGame::GAME_RocketLeague)
        out.zeros(12);
    package.summaryEnd = out.size();
}

void writeTables(const UE3Fields& fields, UE3Package& package) {
    Writer& out = package.out;
    const std::int32_t version = fields.version;
    out.patch(package.nameOffsetAt, static_cast<std::int32_t>(out.size()));
    for (std::string_view text : names) {
        out.string(text);
        if (fields.game == EGame::GAME_AvaGlobal)
            out.zeros((text.size() ^ 7) & 0xF);
        out.put<std::uint64_t>(0);
    }
    out.patch(package.importOffsetAt, static_cast<std::int32_t>(out.size()));
    out.name(1);
    out.name(2);
    out.put<std::int32_t>(0);
    out.name(4);
    out.name(1);
    out.name(3);
    out.put<std::int32_t>(-1);
    out.name(5);
    out.patch(package.exportOffsetAt, static_cast<std::int32_t>(out.size()));
    out.put<std::int32_t>(-2);
    out.put<std::int32_t>(0);
    out.put<std::int32_t>(0);
    out.name(6);
    out.put<std::int32_t>(0);
    out.put<std::uint64_t>(0);
    out.put<std::int32_t>(sizeof(exportData));
    package.serialOffsetAt = out.size();
    if (hasWideOffsets(fields))
        out.put<std::int64_t>(0);
    else
        out.put<std::int32_t>(0);
    if (version >= 178 && version < 543) {
        out.put<std::int32_t>(1);
        out.name(0);
        out.put<std::int32_t>(0);
    }
    out.zeros(4);
    out.put<std::int32_t>(1);
    out.zeros(4);
    out.zeros(16);
    out.zeros(4);
}

void setSerialOffset(const UE3Fields& fields, UE3Package& package, std::size_t offset) {
    if (hasWideOffsets(fields))
        package.out.patch(package.serialOffsetAt, static_cast<std::int64_t>(offset));
    else
        package.out.patch(package.serialOffsetAt, static_cast<std::int32_t>(offset));
}

//! A cooked package with the names above, two imports and the export MyMesh of 4 bytes.
std::vector<std::byte> writeUE3Package(const UE3Fields& fields) {
    UE3Package package;
    writeSummary(fields, package);
    writeTables(fields, package);
    setSerialOffset(fields, package, package.out.size());
    package.out.patch(package.totalHeaderSizeAt, static_cast<std::int32_t>(package.out.size()));
    package.out.put(exportData);
    return package.out.bytes;
}

std::uint32_t adler32(std::span<const std::byte> data) {
    std::uint32_t a = 1;
    std::uint32_t b = 0;
    for (std::byte value : data) {
        a = (a + static_cast<std::uint8_t>(value)) % 65521;
        b = (b + a) % 65521;
    }
    return (b << 16) | a;
}

//! A Zlib stream with one stored block, as UE3 SerializeCompressed writes it with one block.
std::vector<std::byte> writeCompressedBlocks(std::span<const std::byte> data) {
    Writer zlib;
    zlib.put<std::uint8_t>(0x78);
    zlib.put<std::uint8_t>(0x01);
    zlib.put<std::uint8_t>(0x01);
    zlib.put(static_cast<std::uint16_t>(data.size()));
    zlib.put(static_cast<std::uint16_t>(~data.size()));
    zlib.bytes.insert(zlib.bytes.end(), data.begin(), data.end());
    std::uint32_t checksum = adler32(data);
    for (int shift = 24; shift >= 0; shift -= 8)
        zlib.put(static_cast<std::uint8_t>(checksum >> shift));
    Writer out;
    out.put(packageTag);
    out.put<std::uint32_t>(131072);
    out.put(static_cast<std::uint32_t>(zlib.size()));
    out.put(static_cast<std::uint32_t>(data.size()));
    out.put(static_cast<std::uint32_t>(zlib.size()));
    out.put(static_cast<std::uint32_t>(data.size()));
    out.bytes.insert(out.bytes.end(), zlib.bytes.begin(), zlib.bytes.end());
    return out.bytes;
}

std::uint32_t readExportData(std::span<const std::byte> bytes, std::uint64_t offset) {
    std::uint32_t value = 0;
    if (offset + sizeof(value) <= bytes.size())
        std::memcpy(&value, bytes.data() + offset, sizeof(value));
    return value;
}

void checkTables(const ue5parse::LegacyPackageHeader& header) {
    REQUIRE(header.common.names.size() == std::size(names));
    CHECK(header.common.names[6].getText() == "MyMesh");
    REQUIRE(header.imports.size() == 2);
    CHECK(header.imports[0].objectName.getText() == "Engine");
    CHECK(header.imports[0].className.getText() == "Package");
    CHECK(header.imports[1].objectName.getText() == "StaticMesh");
    CHECK(header.imports[1].outerIndex == -1);
    REQUIRE(header.common.exports.size() == 1);
    CHECK(header.common.exports[0].name.getText() == "MyMesh");
    CHECK(header.common.exports[0].classIndex == -2);
    CHECK(header.common.exports[0].serialSize == sizeof(exportData));
}

void encryptRocketLeague(std::span<std::byte> data) {
    constexpr unsigned char key[32] = {0xC7, 0xDF, 0x6B, 0x13, 0x25, 0x2A, 0xCC, 0x71, 0x47, 0xBB, 0x51, 0xC9, 0x8A, 0xD7, 0xE3, 0x4B,
                                       0x7F, 0xE5, 0x00, 0xB7, 0x7F, 0xA5, 0xFA, 0xB2, 0x93, 0xE2, 0xF2, 0x4E, 0x6B, 0x17, 0xE7, 0x79};
    mbedtls_aes_context context;
    mbedtls_aes_init(&context);
    mbedtls_aes_setkey_enc(&context, key, 256);
    auto* bytes = reinterpret_cast<unsigned char*>(data.data());
    for (std::size_t offset = 0; offset < data.size(); offset += 16)
        mbedtls_aes_crypt_ecb(&context, MBEDTLS_AES_ENCRYPT, bytes + offset, bytes + offset);
    mbedtls_aes_free(&context);
}

}

TEST(ue3PackageReadsTables) {
    std::vector<std::byte> bytes = writeUE3Package({});
    Codecs codecs;
    auto header = parseUE3PackageHeader(bytes, "MyPackage", EGame::GAME_UE3_0, codecs);
    REQUIRE(header.has_value());
    CHECK(header->common.name.getText() == "MyPackage");
    CHECK(header->common.fileVersion.fileVersionUE3 == 845);
    CHECK(header->common.fileVersion.fileVersionUE4 == 0);
    CHECK(header->body.empty());
    checkTables(*header);
    CHECK(readExportData(bytes, header->common.exports[0].dataOffset) == exportData);
}

TEST(ue3PackageReadsOldVersions) {
    for (std::int32_t version : {300, 500, 600, 700}) {
        std::vector<std::byte> bytes = writeUE3Package({.version = version});
        Codecs codecs;
        auto header = parseUE3PackageHeader(bytes, "MyPackage", EGame::GAME_UE3_0, codecs);
        REQUIRE(header.has_value());
        CHECK(header->common.fileVersion.fileVersionUE3 == version);
        checkTables(*header);
        CHECK(readExportData(bytes, header->common.exports[0].dataOffset) == exportData);
    }
}

TEST(ue3PackageReadsGameLayouts) {
    const UE3Fields games[] = {
        {.game = EGame::GAME_APBReloaded, .licensee = 33},
        {.game = EGame::GAME_SuddenAttack2},
        {.game = EGame::GAME_AvaGlobal},
        {.game = EGame::GAME_MortalRoyale, .licensee = 5},
        {.game = EGame::GAME_RocketLeague, .licensee = 30},
        {.game = EGame::GAME_Dishonored},
    };
    for (const UE3Fields& fields : games) {
        std::vector<std::byte> bytes = writeUE3Package(fields);
        Codecs codecs;
        auto header = parseUE3PackageHeader(bytes, "MyPackage", fields.game, codecs);
        REQUIRE(header.has_value());
        CHECK(header->common.fileVersion.fileVersionUE3 == fields.version);
        checkTables(*header);
        CHECK(readExportData(bytes, header->common.exports[0].dataOffset) == exportData);
    }
}

TEST(ue3PackageRejectsOtherLayouts) {
    Codecs codecs;
    std::vector<std::byte> swapped = writeUE3Package({});
    std::uint32_t swappedTag = 0xC1832A9E;
    std::memcpy(swapped.data(), &swappedTag, sizeof(swappedTag));
    auto bigEndian = parseUE3PackageHeader(swapped, "MyPackage", EGame::GAME_UE3_0, codecs);
    REQUIRE(!bigEndian.has_value());
    CHECK(bigEndian.error().code == ErrorCode::UnsupportedVersion);
    auto lzo = parseUE3PackageHeader(writeUE3Package({.compressionFlags = 2}), "MyPackage", EGame::GAME_UE3_0, codecs);
    REQUIRE(!lzo.has_value());
    CHECK(lzo.error().code == ErrorCode::UnknownCompression);
    auto lzx = parseUE3PackageHeader(writeUE3Package({.compressionFlags = 4}), "MyPackage", EGame::GAME_UE3_0, codecs);
    REQUIRE(!lzx.has_value());
    CHECK(lzx.error().code == ErrorCode::UnknownCompression);
}

TEST(ue3PackageDecompressesChunks) {
    const UE3Fields fields{.compressionFlags = 1, .chunk = true};
    std::vector<std::byte> plain = writeUE3Package(fields);
    UE3Package layout;
    writeSummary(fields, layout);
    const std::size_t summaryEnd = layout.summaryEnd;
    std::span<const std::byte> body = std::span<const std::byte>(plain).subspan(summaryEnd);
    std::vector<std::byte> blocks = writeCompressedBlocks(body);
    Writer chunk;
    writeChunk(chunk, fields, static_cast<std::int64_t>(summaryEnd), static_cast<std::int32_t>(body.size()), static_cast<std::int64_t>(summaryEnd),
               static_cast<std::int32_t>(blocks.size()));
    std::vector<std::byte> file(plain.begin(), plain.begin() + static_cast<std::ptrdiff_t>(summaryEnd));
    std::ranges::copy(chunk.bytes, file.begin() + static_cast<std::ptrdiff_t>(layout.chunkAt));
    file.insert(file.end(), blocks.begin(), blocks.end());
    Codecs codecs;
    auto header = parseUE3PackageHeader(file, "MyPackage", EGame::GAME_UE3_0, codecs);
    REQUIRE(header.has_value());
    checkTables(*header);
    REQUIRE(header->body.size() >= plain.size());
    CHECK(std::ranges::equal(std::span<const std::byte>(header->body).subspan(summaryEnd, body.size()), body));
    CHECK(readExportData(header->body, header->common.exports[0].dataOffset) == exportData);
}

TEST(ue3PackageDecryptsRocketLeague) {
    constexpr std::int32_t checksumSize = 64;
    constexpr std::int32_t lastBlockSize = 32;
    const UE3Fields fields{.game = EGame::GAME_RocketLeague, .licensee = 32, .compressionFlags = 1};
    UE3Package package;
    writeSummary(fields, package);
    writeTables(fields, package);
    Writer& out = package.out;
    const std::size_t nameOffset = package.summaryEnd;
    const std::size_t chunkTable = out.size();
    out.put<std::int32_t>(1);
    const std::size_t chunkEntry = out.size();
    out.zeros(chunkSize(fields));
    const std::size_t encryptedSize = (out.size() + lastBlockSize - nameOffset + 15) / 16 * 16;
    const std::size_t totalHeaderSize = nameOffset + encryptedSize + lastBlockSize;
    out.zeros(totalHeaderSize - checksumSize - out.size());
    for (std::int32_t i = 0; i < checksumSize; i++)
        out.put(static_cast<std::uint8_t>(i));
    std::vector<std::byte> data{std::byte{0xEF}, std::byte{0xBE}, std::byte{0xAD}, std::byte{0xDE}};
    std::vector<std::byte> blocks = writeCompressedBlocks(data);
    Writer chunk;
    writeChunk(chunk, fields, static_cast<std::int64_t>(totalHeaderSize), static_cast<std::int32_t>(data.size()), static_cast<std::int64_t>(totalHeaderSize),
               static_cast<std::int32_t>(blocks.size()));
    std::ranges::copy(chunk.bytes, out.bytes.begin() + static_cast<std::ptrdiff_t>(chunkEntry));
    setSerialOffset(fields, package, totalHeaderSize);
    out.patch(package.totalHeaderSizeAt, static_cast<std::int32_t>(totalHeaderSize));
    out.patch(package.rocketLeagueAt, checksumSize);
    out.patch(package.rocketLeagueAt + 4, static_cast<std::int32_t>(chunkTable - nameOffset));
    out.patch(package.rocketLeagueAt + 8, lastBlockSize);
    out.bytes.insert(out.bytes.end(), blocks.begin(), blocks.end());
    encryptRocketLeague(std::span<std::byte>(out.bytes).subspan(nameOffset, encryptedSize));
    Codecs codecs;
    auto header = parseUE3PackageHeader(out.bytes, "MyPackage", EGame::GAME_RocketLeague, codecs);
    REQUIRE(header.has_value());
    checkTables(*header);
    CHECK(header->common.exports[0].dataOffset == totalHeaderSize);
    CHECK(readExportData(header->body, header->common.exports[0].dataOffset) == exportData);
    out.bytes[totalHeaderSize - checksumSize] ^= std::byte{0x01};
    auto broken = parseUE3PackageHeader(out.bytes, "MyPackage", EGame::GAME_RocketLeague, codecs);
    CHECK(!broken.has_value());
}

TEST(ue3PackageNamesComeFromFileNames) {
    CHECK(ue5parse::getUE3PackageName("TAGame/CookedPCConsole/Body_Octane_SF.upk") == "Body_Octane_SF");
    CHECK(ue5parse::getUE3PackageName("CookedPC/Maps/Level.UDK") == "Level");
    CHECK(ue5parse::getUE3PackageName("Engine.u") == "Engine");
    CHECK(ue5parse::getUE3PackageName("CookedPC/Textures.tfc") == std::nullopt);
    CHECK(ue5parse::getUE3PackageName("Content/Asset.uasset") == std::nullopt);
}
