#include <algorithm>
#include <array>
#include <cstddef>
#include <cstring>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "CppUE5Parse/Crypto/Blake2b.h"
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

//! A zip file that Python made and encrypted: a stored Table.json, a deflated Maps/World.bin and a file with an unsafe path.
constexpr std::string_view archiveHex =
    "43465a5843323031000102030405060708090a0b0c0d0e0f6465666768696a6b6c6d6e6f707172737475767778797a7bf63c9cc616eca9af631f696ca4197ea2"
    "5bf47c5a2364fa1db704440a79e4509a4dcaf130d31494823d20c53c9bf44f12140128a00164c80d1b7f08b2b5e8a4f86ff62e30ff4343b832f04e0ecd0f08cf"
    "5a2224ae5f9d1cf150199e8ca0353ae02158bca5bfd72b89e8b318dde9433352b0f39d1c66b9d8af7692119d7730184b826d8811b75fe1bf69e4ffa17800599b"
    "6a33620d205c5116cfc4057b2f30165655b234c8602c2ad52555ff0705b6ad0f7010421b8dcf2d3c0c0206309ece748992910dffa51de326ed68998897aa456b"
    "f0a740c61725a23ad89bfdc500a5af20ec98acb6177f9edc0199e2a6385e9d695cbeadc99abd039742b5a5f370ab4056fc5843112ba63727cb3e21da3606dcfd"
    "687222f790dc6c7a1bc57d2aa2a808a17ed8e1a23b885b26763a7fc4870629a8a0753909feb3bb0d2ff626cbde016d690287af5f682667a6fadd3a82d9229e5d"
    "fcd44af562dc83d771ea6c3bdbceaadc20f33e5ca876c8692b3c";

std::byte parseDigit(char digit) {
    return static_cast<std::byte>(digit <= '9' ? digit - '0' : digit - 'a' + 10);
}

std::vector<std::byte> parseHex(std::string_view hex) {
    std::vector<std::byte> bytes(hex.size() / 2);
    for (std::size_t i = 0; i < bytes.size(); i++)
        bytes[i] = parseDigit(hex[i * 2]) << 4 | parseDigit(hex[i * 2 + 1]);
    return bytes;
}

ue5parse::Result<ue5parse::ArchiveSet> mountArchive(std::vector<std::byte> bytes, EGame game = EGame::GAME_CinderCity) {
    std::vector<std::unique_ptr<ue5parse::FileSource>> sources;
    sources.push_back(std::make_unique<MemorySource>("ConfigDataValheim.zip", std::move(bytes)));
    return ue5parse::readArchives(std::move(sources), nullptr, nullptr, game);
}

std::string readRange(const ue5parse::FileSystem& system, const ue5parse::FileEntry& file, std::uint64_t offset, std::size_t size) {
    std::string text(size, '\0');
    CHECK(system.readFile(file, offset, std::as_writable_bytes(std::span(text))).has_value());
    return text;
}

}

TEST(blake2bMatchesThePublishedVector) {
    const std::string_view text = "abc";
    const auto digest = ue5parse::hashBlake2b256(std::as_bytes(std::span(text)));
    const std::vector<std::byte> expected = parseHex("bddd813c634239723171ef3fee98579b94964e3bb1cb3e427262c8c068d52319");
    CHECK(std::ranges::equal(digest, expected));
}

TEST(cinderCityArchivesMount) {
    auto set = mountArchive(parseHex(archiveHex));
    REQUIRE(set.has_value());
    CHECK(set->problems.empty());
    REQUIRE(set->archives.size() == 1);
    const ue5parse::FileSystem system(std::move(*set));
    CHECK(system.getFiles().size() == 2);

    const std::optional<ue5parse::FileEntry> table = system.findFile("DataValheim/Config/Table.json");
    REQUIRE(table.has_value());
    REQUIRE(system.getFileSize(*table) == 9);
    CHECK(readRange(system, *table, 0, 9) == "{\"id\": 7}");
    CHECK(readRange(system, *table, 7, 1) == "7");

    const std::optional<ue5parse::FileEntry> map = system.findFile("DataValheim/Config/Maps/World.bin");
    REQUIRE(map.has_value());
    REQUIRE(system.getFileSize(*map) == 3000);
    CHECK(readRange(system, *map, 0, 3000).ends_with("0123456789"));
    CHECK(readRange(system, *map, 1234, 5) == "45678");
}

TEST(cinderCityArchivesReportDamage) {
    std::vector<std::byte> bytes = parseHex(archiveHex);
    bytes[90] ^= std::byte{1};
    auto damaged = mountArchive(bytes);
    REQUIRE(damaged.has_value());
    const ue5parse::FileSystem system(std::move(*damaged));
    const std::optional<ue5parse::FileEntry> table = system.findFile("DataValheim/Config/Table.json");
    REQUIRE(table.has_value());
    std::array<std::byte, 9> output;
    CHECK(!system.readFile(*table, 0, output).has_value());

    bytes.resize(bytes.size() / 2);
    auto cut = mountArchive(bytes);
    REQUIRE(cut.has_value());
    CHECK(cut->archives.empty());
    CHECK(cut->problems.size() == 1);
}

TEST(otherGamesIgnoreZipFiles) {
    auto set = mountArchive(parseHex(archiveHex), EGame::GAME_UE5_5);
    REQUIRE(set.has_value());
    CHECK(set->archives.empty());
    CHECK(set->problems.empty());
}
