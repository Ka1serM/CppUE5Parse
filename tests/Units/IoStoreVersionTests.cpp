#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "CppUE5Parse/Package/Package.h"
#include "CppUE5Parse/Package/PackageStore.h"
#include "CppUE5Parse/Package/ZenPackage.h"
#include "CppUE5Parse/Package/ZenTypes.h"
#include "CppUE5Parse/Provider/FileProvider.h"
#include "CppUE5Parse/VFS/IoStore.h"
#include "Test.h"

using namespace ue5parse;

namespace {

constexpr std::uint32_t compressionBlockSize = 0x10000;
constexpr std::uint32_t globalNameType = 2u << FMappedName::indexBits;
constexpr FPackageObjectIndex scriptClassIndex{(1ull << FPackageObjectIndex::indexBits) | 0x1234};
constexpr FPackageObjectIndex scriptPackageIndex{(1ull << FPackageObjectIndex::indexBits) | 0x5678};
constexpr FPackageObjectIndex exportedObjectIndex{(2ull << FPackageObjectIndex::indexBits) | 0xBEEF};

class MemorySource final : public FileSource {
public:
    MemorySource(std::string name, std::vector<std::byte> bytes) : name(std::move(name)), bytes(std::move(bytes)) {}

    std::string_view getName() const noexcept override { return name; }
    std::uint64_t getSize() const noexcept override { return bytes.size(); }
    Result<void> read(std::uint64_t offset, std::span<std::byte> buffer) const noexcept override {
        if (offset > bytes.size() || buffer.size() > bytes.size() - offset)
            return fail(ErrorCode::ReadPastEnd, "MemorySource.read", offset);
        std::memcpy(buffer.data(), bytes.data() + offset, buffer.size());
        return {};
    }

private:
    std::string name;
    std::vector<std::byte> bytes;
};

class Writer {
public:
    template <class T>
    void put(const T& value) {
        const auto view = std::as_bytes(std::span(&value, 1));
        bytes.insert(bytes.end(), view.begin(), view.end());
    }
    void put(std::span<const std::byte> data) { bytes.insert(bytes.end(), data.begin(), data.end()); }
    void zeros(std::size_t count) { bytes.resize(bytes.size() + count); }
    void align(std::size_t alignment) { bytes.resize((bytes.size() + alignment - 1) / alignment * alignment); }
    template <class T>
    void patch(std::size_t offset, const T& value) {
        std::memcpy(bytes.data() + offset, &value, sizeof(T));
    }
    std::int32_t getSize() const { return static_cast<std::int32_t>(bytes.size()); }

    std::vector<std::byte> bytes;
};

struct Chunk {
    FIoChunkId id;
    std::vector<std::byte> data;
};

void putBigEndian40(Writer& out, std::uint64_t value) {
    for (int shift = 32; shift >= 0; shift -= 8)
        out.put(static_cast<std::uint8_t>(value >> shift));
}

//! Every chunk starts at its own compression block and is smaller than one.
void addContainer(std::vector<std::unique_ptr<FileSource>>& archives, const std::string& name, std::uint64_t containerId, const std::vector<Chunk>& chunks) {
    constexpr std::string_view magic = "-==--==--==--==-";
    const std::uint32_t count = static_cast<std::uint32_t>(chunks.size());
    Writer toc;
    toc.zeros(144);
    std::memcpy(toc.bytes.data(), magic.data(), magic.size());
    toc.patch(16, EIoStoreTocVersion::PartitionSize);
    toc.patch(20, std::uint32_t(144));
    toc.patch(24, count);
    toc.patch(28, count);
    toc.patch(32, std::uint32_t(12));
    toc.patch(44, compressionBlockSize);
    toc.patch(52, std::uint32_t(1));
    toc.patch(56, containerId);
    toc.patch(88, ~std::uint64_t(0));
    for (const Chunk& chunk : chunks)
        toc.put(chunk.id);
    for (std::uint32_t i = 0; i < count; i++) {
        putBigEndian40(toc, std::uint64_t(i) * compressionBlockSize);
        putBigEndian40(toc, chunks[i].data.size());
    }
    Writer cas;
    for (const Chunk& chunk : chunks) {
        toc.put(std::uint64_t(cas.bytes.size()) | (std::uint64_t(chunk.data.size()) << 40));
        toc.put(static_cast<std::uint32_t>(chunk.data.size()));
        cas.put(std::span<const std::byte>(chunk.data));
        cas.align(16);
    }
    archives.push_back(std::make_unique<MemorySource>(name + ".utoc", std::move(toc.bytes)));
    archives.push_back(std::make_unique<MemorySource>(name + ".ucas", std::move(cas.bytes)));
}

std::vector<std::byte> makeUE4Names(std::span<const std::u16string_view> names) {
    Writer out;
    for (std::u16string_view name : names) {
        const bool wide = std::ranges::any_of(name, [](char16_t c) { return c > 0x7F; });
        out.put(static_cast<std::uint8_t>((wide ? 0x80 : 0) | (name.size() >> 8)));
        out.put(static_cast<std::uint8_t>(name.size()));
        if (wide)
            out.align(2);
        for (char16_t c : name)
            if (wide)
                out.put(c);
            else
                out.put(static_cast<char>(c));
    }
    return std::move(out.bytes);
}

FExportMapEntry makeExport(std::uint32_t name, std::uint64_t cookedOffset, std::uint64_t size, FPackageObjectIndex classIndex, std::uint64_t globalIndex) {
    FExportMapEntry entry{};
    entry.cookedSerialOffset = cookedOffset;
    entry.cookedSerialSize = size;
    entry.objectName = {name, 0};
    entry.classIndex = classIndex;
    entry.publicExportHash = globalIndex;
    return entry;
}

std::vector<std::byte> makeUE4Package(std::span<const std::u16string_view> names, std::span<const FPackageObjectIndex> imports,
                                      std::span<const FExportMapEntry> exports, std::span<const std::uint32_t> loadOrder, std::span<const std::byte> payload) {
    Writer out;
    out.zeros(64);
    const std::vector<std::byte> nameBytes = makeUE4Names(names);
    const std::int32_t namesOffset = out.getSize();
    out.put(std::span<const std::byte>(nameBytes));
    out.align(8);
    const std::int32_t hashesOffset = out.getSize();
    out.zeros((names.size() + 1) * 8);
    const std::int32_t importsOffset = out.getSize();
    out.put(std::as_bytes(imports));
    const std::int32_t exportsOffset = out.getSize();
    out.put(std::as_bytes(exports));
    const std::int32_t bundlesOffset = out.getSize();
    out.put(std::uint32_t(0));
    out.put(static_cast<std::uint32_t>(loadOrder.size()));
    for (std::uint32_t index : loadOrder)
        out.put(FExportBundleEntry{index, 1});
    const std::int32_t graphOffset = out.getSize();
    out.zeros(4);
    const std::array offsets{namesOffset,
                             static_cast<std::int32_t>(nameBytes.size()),
                             hashesOffset,
                             static_cast<std::int32_t>((names.size() + 1) * 8),
                             importsOffset,
                             exportsOffset,
                             bundlesOffset,
                             graphOffset,
                             4};
    out.patch(24, offsets);
    out.put(payload);
    return std::move(out.bytes);
}

struct StoredPackage {
    FPackageId id;
    std::uint32_t exportCount;
    std::vector<FPackageId> imports;
};

std::vector<std::byte> makeUE4ContainerHeader(std::uint64_t containerId, std::span<const StoredPackage> packages) {
    constexpr std::size_t entrySize = 32;
    constexpr std::size_t importsOffset = 24;
    Writer entries;
    entries.zeros(packages.size() * entrySize);
    for (std::size_t i = 0; i < packages.size(); i++) {
        const std::size_t at = i * entrySize;
        entries.patch(at + 8, packages[i].exportCount);
        entries.patch(at + 12, std::uint32_t(1));
        entries.patch(at + importsOffset, static_cast<std::uint32_t>(packages[i].imports.size()));
        entries.patch(at + importsOffset + 4, static_cast<std::uint32_t>(entries.bytes.size() - at - importsOffset));
        entries.put(std::as_bytes(std::span(packages[i].imports)));
    }
    Writer out;
    out.put(containerId);
    out.put(static_cast<std::uint32_t>(packages.size()));
    out.put(std::uint32_t(3));
    out.zeros(3);
    out.put(std::uint32_t(8));
    out.zeros(8);
    out.put(static_cast<std::uint32_t>(packages.size()));
    for (const StoredPackage& package : packages)
        out.put(package.id);
    out.put(static_cast<std::uint32_t>(entries.bytes.size()));
    out.put(std::span<const std::byte>(entries.bytes));
    return std::move(out.bytes);
}

std::vector<Chunk> makeUE4GlobalChunks() {
    constexpr std::array<std::u16string_view, 2> names{u"/Script/Engine", u"StaticMesh"};
    Writer loadMeta;
    loadMeta.put(std::uint32_t(2));
    loadMeta.put(FScriptObjectEntry{{globalNameType | 0, 0}, scriptPackageIndex, {}, {}});
    loadMeta.put(FScriptObjectEntry{{globalNameType | 1, 0}, scriptClassIndex, scriptPackageIndex, {}});
    return {{FIoChunkId::createUE4(0, EIoChunkTypeUE4::LoaderGlobalNames), makeUE4Names(names)},
            {FIoChunkId::createUE4(0, EIoChunkTypeUE4::LoaderGlobalNameHashes), std::vector<std::byte>((names.size() + 1) * 8)},
            {FIoChunkId::createUE4(0, EIoChunkTypeUE4::LoaderInitialLoadMeta), std::move(loadMeta.bytes)}};
}

struct ZenLayout {
    bool versioned = true;
    std::uint32_t zenVersion = 4;
    bool bulkDataMapInHeader = false;
};

std::vector<std::byte> makeZenHeader(const ZenLayout& layout, std::span<const std::byte> payload) {
    Writer out;
    out.zeros(52);
    if (layout.versioned) {
        out.put(layout.zenVersion);
        out.put(std::int32_t(522));
        out.put(std::int32_t(1018));
        out.put(std::int32_t(0));
        out.put(std::uint32_t(0));
    }
    const std::size_t cellOffsets = out.bytes.size();
    out.zeros(8);
    out.put(std::uint32_t(1));
    out.put(std::uint32_t(4));
    out.zeros(8 + 8);
    out.put(std::uint8_t(0));
    out.put(std::uint8_t(4));
    out.put(std::as_bytes(std::span("Mesh", 4)));
    if (layout.bulkDataMapInHeader) {
        const std::uint64_t pad = (8 - (out.bytes.size() + 8) % 8) % 8;
        out.put(pad);
        out.zeros(pad);
        out.put(std::int64_t(sizeof(FBulkDataMapEntry)));
        out.put(FBulkDataMapEntry{7, -1, 9, 0, 0});
    }
    out.align(8);
    const std::int32_t mapsOffset = out.getSize();
    out.put(makeExport(0, 0, payload.size(), scriptClassIndex, 0xCAFE));
    const std::int32_t bundleEntriesOffset = out.getSize();
    out.put(FExportBundleEntry{0, 0});
    out.put(FExportBundleEntry{0, 1});
    const std::int32_t dependenciesOffset = out.getSize();
    out.patch(0, std::uint32_t(layout.versioned));
    out.patch(4, dependenciesOffset);
    const std::array offsets{mapsOffset, mapsOffset, mapsOffset, bundleEntriesOffset, dependenciesOffset, dependenciesOffset, dependenciesOffset};
    out.patch(24, offsets);
    out.patch(cellOffsets, bundleEntriesOffset);
    out.patch(cellOffsets + 4, bundleEntriesOffset);
    out.put(payload);
    return std::move(out.bytes);
}

}

TEST(ue4IoStorePackagesResolveTheirImports) {
    const FPackageId meshId = FPackageId::fromName("/Game/Mesh");
    const FPackageId userId = FPackageId::fromName("/Game/User");
    constexpr std::array<std::u16string_view, 3> meshNames{u"/Game/Mesh", u"Mésh", u"Helper"};
    constexpr std::array<std::u16string_view, 2> userNames{u"/Game/User", u"User"};
    const std::array meshExports{makeExport(1, 1000, 8, scriptClassIndex, exportedObjectIndex.value), makeExport(2, 1008, 4, scriptClassIndex, ~0ull)};
    const std::array userExports{makeExport(1, 500, 4, scriptClassIndex, ~0ull)};
    constexpr std::array<std::uint32_t, 2> meshLoadOrder{1, 0};
    constexpr std::array<std::uint32_t, 1> userLoadOrder{0};
    const std::array userImports{exportedObjectIndex, scriptClassIndex};
    Writer meshPayload;
    meshPayload.put(std::uint32_t(0x11111111));
    meshPayload.put(std::uint64_t(0x2222222222222222));
    Writer userPayload;
    userPayload.put(std::uint32_t(0x33333333));
    const std::array packages{StoredPackage{meshId, 2, {}}, StoredPackage{userId, 1, {meshId}}};

    constexpr std::uint64_t containerId = 0xC0FFEE;
    MountOptions options;
    options.game = EGame::GAME_UE4_27;
    addContainer(options.archives, "global", 1, makeUE4GlobalChunks());
    addContainer(
        options.archives, "game", containerId,
        {{FIoChunkId::createUE4(containerId, EIoChunkTypeUE4::ContainerHeader), makeUE4ContainerHeader(containerId, packages)},
         {FIoChunkId::createUE4(meshId.value, EIoChunkTypeUE4::ExportBundleData), makeUE4Package(meshNames, {}, meshExports, meshLoadOrder, meshPayload.bytes)},
         {FIoChunkId::createUE4(userId.value, EIoChunkTypeUE4::ExportBundleData),
          makeUE4Package(userNames, userImports, userExports, userLoadOrder, userPayload.bytes)}});
    Result<MountedGame> game = mount(std::move(options));
    REQUIRE(game.has_value());
    CHECK(game->files.getProblems().empty());
    CHECK(game->packageStore.getProblems().empty());
    CHECK(game->packageStore.getEntryCount() == 2);

    const FileProvider provider(std::move(*game));
    const FScriptObjectEntry* scriptClass = provider.getScriptObjects().find(scriptClassIndex);
    REQUIRE(scriptClass != nullptr);
    CHECK(provider.getScriptObjects().getName(*scriptClass) == FName("StaticMesh"));

    Result<const Package*> user = provider.loadPackage("/Game/User");
    REQUIRE(user.has_value());
    CHECK((*user)->getExportCount() == 1);
    const ResolvedObject imported = (*user)->resolve(-1);
    CHECK(!imported.isNull());
    CHECK(imported.getName() == FName("Mésh"));
    CHECK((*user)->resolve(-2).getName() == FName("StaticMesh"));

    Result<const Package*> mesh = provider.loadPackage(meshId);
    REQUIRE(mesh.has_value());
    Result<std::vector<std::byte>> helper = (*mesh)->readExportBytes(1);
    Result<std::vector<std::byte>> meshData = (*mesh)->readExportBytes(0);
    REQUIRE(helper.has_value());
    REQUIRE(meshData.has_value());
    CHECK(std::ranges::equal(*helper, std::span(meshPayload.bytes).first(4)));
    CHECK(std::ranges::equal(*meshData, std::span(meshPayload.bytes).subspan(4)));
}

TEST(zenBulkDataMapFollowsTheExportsFromVersion4) {
    constexpr std::array<std::byte, 12> payload{};
    const std::vector<std::byte> package = makeZenHeader({}, payload);
    Result<ZenPackageHeader> header = parseZenPackageHeader(package, EGame::GAME_UE6_0, std::nullopt, {});
    REQUIRE(header.has_value());
    CHECK(header->common.bulkDataMap.empty());
    const std::uint64_t exportsEnd = package.size();
    CHECK(header->bulkDataMapOffset == (exportsEnd + 7) / 8 * 8);
}

TEST(unversionedUE6PackageFindsItsBulkDataMap) {
    constexpr std::array<std::byte, 12> payload{};
    Result<ZenPackageHeader> inlineMap = parseZenPackageHeader(makeZenHeader({.versioned = false}, payload), EGame::GAME_UE6_0, std::nullopt, {});
    REQUIRE(inlineMap.has_value());
    CHECK(inlineMap->common.bulkDataMap.empty() && inlineMap->bulkDataMapOffset.has_value());
    Result<ZenPackageHeader> headerMap =
        parseZenPackageHeader(makeZenHeader({.versioned = false, .bulkDataMapInHeader = true}, payload), EGame::GAME_UE6_0, std::nullopt, {});
    REQUIRE(headerMap.has_value());
    CHECK(headerMap->common.bulkDataMap.size() == 1 && !headerMap->bulkDataMapOffset);
}
