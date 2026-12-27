#include <cstdint>
#include <cstring>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "CppUE5Parse/Package/ZenPackage.h"
#include "Test.h"

namespace {

using ue5parse::EGame;
using ue5parse::parseZenPackageHeader;
using ue5parse::peekZenHeaderSize;

class Writer {
public:
    template <typename T>
    void put(T value) {
        std::size_t at = bytes.size();
        bytes.resize(at + sizeof(T));
        std::memcpy(bytes.data() + at, &value, sizeof(T));
    }

    void zeros(std::size_t count) { bytes.resize(bytes.size() + count); }

    template <typename T>
    void patch(std::size_t at, T value) {
        std::memcpy(bytes.data() + at, &value, sizeof(T));
    }

    std::vector<std::byte> bytes;
};

constexpr std::uint64_t nullIndex = ~0ull;
constexpr std::uint64_t packageImportType = 2ull << 62;
constexpr std::uint32_t importedExportHash = 0xABCD1234;
constexpr std::uint32_t exportHash = 0xCAFEBABE;
constexpr std::uint32_t exportFlags = 0x1;

//! A UE 5.0 Early Access zen header with one name, one package import and one export.
std::vector<std::byte> writeEarlyAccessHeader() {
    Writer out;
    out.zeros(40);
    out.put<std::uint32_t>(1);
    out.put<std::uint32_t>(4);
    out.zeros(8);
    out.zeros(8);
    out.put<std::uint8_t>(0);
    out.put<std::uint8_t>(4);
    for (char c : std::string_view("Pkg1"))
        out.put(c);
    out.zeros(2);
    std::size_t importMap = out.bytes.size();
    out.put<std::uint64_t>(packageImportType | importedExportHash);
    std::size_t exportMap = out.bytes.size();
    out.put<std::uint64_t>(0);
    out.put<std::uint64_t>(16);
    out.put<std::uint32_t>(0);
    out.put<std::uint32_t>(0);
    out.put<std::uint64_t>(nullIndex);
    out.put<std::uint64_t>(packageImportType | importedExportHash);
    out.put<std::uint64_t>(nullIndex);
    out.put<std::uint64_t>(nullIndex);
    out.put<std::uint32_t>(exportHash);
    out.put<std::uint32_t>(exportFlags);
    out.zeros(8);
    std::size_t bundleEntries = out.bytes.size();
    out.put<std::uint32_t>(0);
    out.put<std::uint32_t>(1);
    std::size_t graphData = out.bytes.size();
    out.put<std::uint64_t>(0);
    out.put<std::uint32_t>(0);
    out.put<std::uint32_t>(1);
    std::size_t headerSize = out.bytes.size();
    out.patch<std::uint32_t>(0, static_cast<std::uint32_t>(headerSize));
    out.patch<std::int32_t>(20, static_cast<std::int32_t>(importMap));
    out.patch<std::int32_t>(24, static_cast<std::int32_t>(exportMap));
    out.patch<std::int32_t>(28, static_cast<std::int32_t>(bundleEntries));
    out.patch<std::int32_t>(32, static_cast<std::int32_t>(graphData));
    return out.bytes;
}

}

TEST(earlyAccessZenHeaderSizeIsFirst) {
    std::vector<std::byte> header = writeEarlyAccessHeader();
    CHECK(peekZenHeaderSize(header, EGame::GAME_UE5_EA_Legacy) == header.size());
    CHECK(peekZenHeaderSize(header, EGame::GAME_TheMatrixAwakens) == header.size());
    CHECK(peekZenHeaderSize(header, EGame::GAME_UE5_0) == 0);
}

TEST(earlyAccessZenHeaderReadsExportHashes) {
    std::vector<std::byte> bytes = writeEarlyAccessHeader();
    auto header = parseZenPackageHeader(bytes, EGame::GAME_UE5_EA_Legacy, std::nullopt, {});
    REQUIRE(header.has_value());
    CHECK(header->common.name.getText() == "Pkg1");
    CHECK(header->importKind == ue5parse::PackageImportKind::HashInIndex);
    REQUIRE(header->imports.size() == 1);
    CHECK(header->imports[0].getImportedPublicExportHashIndex() == importedExportHash);
    CHECK(header->importedPublicExportHashes.empty());
    REQUIRE(header->common.exports.size() == 1);
    CHECK(header->common.exports[0].classIndex == -1);
    CHECK(header->common.exports[0].objectFlags == exportFlags);
    CHECK(header->common.exports[0].dataOffset == bytes.size());
    REQUIRE(header->publicExportHashes.size() == 1);
    CHECK(header->publicExportHashes[0] == exportHash);
}

TEST(earlyAccessZenHeaderNeedsEarlyAccessGame) {
    CHECK(!parseZenPackageHeader(writeEarlyAccessHeader(), EGame::GAME_UE5_0, std::nullopt, {}).has_value());
}
