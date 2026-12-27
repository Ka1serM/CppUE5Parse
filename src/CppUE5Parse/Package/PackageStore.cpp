#include "CppUE5Parse/Package/PackageStore.h"

#include <cstring>
#include <optional>

#include <ankerl/unordered_dense.h>
#include <tbb/parallel_for.h>

#include "CppUE5Parse/Core/HashIndex.h"

namespace ue5parse {

namespace {

constexpr std::uint32_t containerHeaderSignature = 0x496f436e;

enum class EIoContainerHeaderVersion : std::uint32_t {
    Initial = 0,
    LocalizedPackages = 1,
    OptionalSegmentPackages = 2,
    NoExportInfo = 3,
    SoftPackageReferences = 4,
    SoftPackageReferencesOffset = 5,
    RefOnlyPackages = 6,
    AlignedArrays = 7,
};
constexpr EIoContainerHeaderVersion latestContainerHeaderVersion = EIoContainerHeaderVersion::AlignedArrays;

//! The top two bits of an object index are its type, which is the same for all script objects.
std::uint64_t hashObjectIndex(FPackageObjectIndex index) {
    return index.value << 2;
}

}

ScriptObjects::ScriptObjects() : storage(std::make_unique<Arena>()) {}
ScriptObjects::ScriptObjects(ScriptObjects&&) noexcept = default;
ScriptObjects& ScriptObjects::operator=(ScriptObjects&&) noexcept = default;
ScriptObjects::~ScriptObjects() = default;

const FScriptObjectEntry* ScriptObjects::find(FPackageObjectIndex objectIndex) const {
    if (!objectIndex.isScriptImport())
        return nullptr;
    std::optional<std::uint32_t> found =
        index.find(hashObjectIndex(objectIndex), [&](std::uint32_t entry) { return entries[entry].globalIndex == objectIndex; });
    return found ? &entries[*found] : nullptr;
}

FName ScriptObjects::getName(const FScriptObjectEntry& entry) const {
    return makeName(names, entry.objectName.getIndex(), entry.objectName.number);
}

Result<ScriptObjects> parseScriptObjects(std::span<const std::byte> chunk) {
    ScriptObjects objects;
    objects.data.assign(chunk.begin(), chunk.end());
    ByteReader reader{objects.data};
    Result<std::vector<FName>> names = readNameBatch(reader, *objects.storage);
    if (!names)
        return std::unexpected(names.error());
    objects.names = std::move(*names);
    Result<void> entries = objects.readEntries(reader);
    if (!entries)
        return std::unexpected(entries.error());
    return objects;
}

Result<ScriptObjects> parseUE4ScriptObjects(std::vector<std::byte> nameBytes, std::size_t nameHashesSize, std::span<const std::byte> loadMeta) {
    ScriptObjects objects;
    objects.data = std::move(nameBytes);
    Result<std::vector<FName>> names = readUE4NameBatch(objects.data, nameHashesSize, *objects.storage);
    if (!names)
        return std::unexpected(names.error());
    objects.names = std::move(*names);
    ByteReader reader{loadMeta};
    Result<void> entries = objects.readEntries(reader);
    if (!entries)
        return std::unexpected(entries.error());
    return objects;
}

Result<void> ScriptObjects::readEntries(ByteReader& reader) {
    std::uint32_t count = reader.readCount(sizeof(FScriptObjectEntry));
    entries.resize(count);
    reader.readInto(std::span(entries));
    if (reader.hasFailed())
        return std::unexpected(reader.getError());
    index = HashIndex(count);
    for (std::uint32_t i = 0; i < count; i++) {
        FPackageObjectIndex globalIndex = entries[i].globalIndex;
        index.findOrAdd(hashObjectIndex(globalIndex), i, [&](std::uint32_t other) { return entries[other].globalIndex == globalIndex; });
    }
    return {};
}

namespace {

Result<ScriptObjects> readUE4ScriptObjects(const FileSystem& files, std::stop_token stop) {
    std::optional<ChunkLocation> hashes = files.findChunk(FIoChunkId::createUE4(0, EIoChunkTypeUE4::LoaderGlobalNameHashes));
    if (!hashes)
        return fail(ErrorCode::MissingChunk, "readScriptObjects.nameHashes");
    Result<std::vector<std::byte>> names = files.readChunk(FIoChunkId::createUE4(0, EIoChunkTypeUE4::LoaderGlobalNames), stop);
    if (!names)
        return std::unexpected(names.error());
    Result<std::vector<std::byte>> loadMeta = files.readChunk(FIoChunkId::createUE4(0, EIoChunkTypeUE4::LoaderInitialLoadMeta), stop);
    if (!loadMeta)
        return std::unexpected(loadMeta.error());
    return parseUE4ScriptObjects(std::move(*names), static_cast<std::size_t>(files.getChunkSize(*hashes)), *loadMeta);
}

}

Result<ScriptObjects> readScriptObjects(const FileSystem& files, EGame game, std::stop_token stop) {
    if (game < EGame::GAME_UE5_0)
        return readUE4ScriptObjects(files, stop);
    Result<std::vector<std::byte>> chunk = files.readChunk(FIoChunkId::create(0, 0, EIoChunkType::ScriptObjects), stop);
    if (!chunk)
        return std::unexpected(chunk.error());
    return parseScriptObjects(*chunk);
}

namespace {

struct ExportCounts {
    std::uint32_t exports = 0;
    std::uint32_t exportBundles = 0;
};

struct StoreEntryLayout {
    std::size_t size;
    std::int64_t exportCountOffset;
    std::size_t importsOffset;
};

StoreEntryLayout getStoreEntryLayout(EIoContainerHeaderVersion version, EGame game) {
    //! An early access entry starts with the export bundles size and ends with the shader map hashes; Need for Speed Mobile adds as many bytes.
    if (usesEarlyAccessZenFormat(game) || game == EGame::GAME_NeedForSpeedMobile)
        return {40, 8, 24};
    if (game < EGame::GAME_UE5_0)
        return {32, 8, 24};
    if (version < EIoContainerHeaderVersion::NoExportInfo)
        return {24, 0, 8};
    return {16, -1, 0};
}

}

struct PackageStore::Container {
    std::vector<FPackageId> ids;
    std::vector<FPackageId> imports;
    std::vector<std::uint32_t> importEnds;
    std::vector<ExportCounts> exportCounts;
    HashIndex byId;

    Result<void> readEntries(ByteReader& reader, EIoContainerHeaderVersion version, StoreEntryLayout layout);
    void indexIds();
};

PackageStore::PackageStore() = default;
PackageStore::PackageStore(PackageStore&&) noexcept = default;
PackageStore& PackageStore::operator=(PackageStore&&) noexcept = default;
PackageStore::~PackageStore() = default;

std::optional<PackageStoreEntry> PackageStore::find(std::uint32_t archive, FPackageId id) const {
    if (archive >= containers.size() || containers[archive] == nullptr)
        return std::nullopt;
    const Container& container = *containers[archive];
    std::optional<std::uint32_t> found = container.byId.find(id.value, [&](std::uint32_t entry) { return container.ids[entry].value == id.value; });
    if (!found)
        return std::nullopt;
    std::size_t start = *found == 0 ? 0 : container.importEnds[*found - 1];
    PackageStoreEntry entry{std::span(container.imports).subspan(start, container.importEnds[*found] - start)};
    if (!container.exportCounts.empty()) {
        entry.exportCount = container.exportCounts[*found].exports;
        entry.exportBundleCount = container.exportCounts[*found].exportBundles;
    }
    return entry;
}

Result<void> PackageStore::Container::readEntries(ByteReader& reader, EIoContainerHeaderVersion version, StoreEntryLayout layout) {
    std::uint32_t idCount = reader.readCount(sizeof(FPackageId));
    std::uint32_t blobSize = version >= EIoContainerHeaderVersion::AlignedArrays ? reader.readCount(1) : 0;
    std::span<const std::byte> idBytes = reader.readBytes(std::size_t(idCount) * sizeof(FPackageId));
    if (version < EIoContainerHeaderVersion::AlignedArrays)
        blobSize = reader.readCount(1);
    std::span<const std::byte> blob = reader.readBytes(blobSize);
    if (reader.hasFailed())
        return std::unexpected(reader.getError());

    std::size_t entriesSize = std::size_t(idCount) * layout.size;
    if (entriesSize > blob.size())
        return fail(ErrorCode::InvalidData, "readPackageStore.entries");
    std::size_t first = ids.size();
    ids.resize(first + idCount);
    if (idCount > 0)
        std::memcpy(ids.data() + first, idBytes.data(), idBytes.size());
    importEnds.reserve(first + idCount);
    imports.reserve(imports.size() + (blob.size() - entriesSize) / sizeof(FPackageId));
    if (layout.exportCountOffset >= 0)
        exportCounts.reserve(first + idCount);
    for (std::uint32_t i = 0; i < idCount; i++) {
        std::size_t at = std::size_t(i) * layout.size;
        if (layout.exportCountOffset >= 0)
            std::memcpy(&exportCounts.emplace_back(), blob.data() + at + layout.exportCountOffset, sizeof(ExportCounts));
        at += layout.importsOffset;
        std::int32_t count;
        std::int32_t offset;
        std::memcpy(&count, blob.data() + at, 4);
        std::memcpy(&offset, blob.data() + at + 4, 4);
        if (count < 0
            || (count > 0
                && (offset < 0 || static_cast<std::size_t>(offset) > blob.size() - at || std::size_t(count) * sizeof(FPackageId) > blob.size() - at - offset)))
            return fail(ErrorCode::InvalidData, "readPackageStore.imports");
        if (imports.size() + static_cast<std::size_t>(count) > UINT32_MAX)
            return fail(ErrorCode::InvalidData, "readPackageStore.importCount");
        for (std::int32_t k = 0; k < count; k++) {
            FPackageId id;
            std::memcpy(&id.value, blob.data() + at + offset + std::size_t(k) * 8, 8);
            imports.push_back(id);
        }
        importEnds.push_back(static_cast<std::uint32_t>(imports.size()));
    }
    return {};
}

void PackageStore::Container::indexIds() {
    byId = HashIndex(ids.size());
    for (std::uint32_t i = 0; i < ids.size(); i++)
        byId.findOrAdd(ids[i].value, i, [&](std::uint32_t other) { return ids[other].value == ids[i].value; });
}

Result<PackageStore> readPackageStore(const FileSystem& files, EGame game, std::stop_token stop) {
    //! The container header of UE 4 and of early access has no signature and no version.
    const bool bVersioned = game >= EGame::GAME_UE5_0 && !usesEarlyAccessZenFormat(game);
    PackageStore store;
    std::size_t archiveCount = files.getArchiveCount();
    store.containers.resize(archiveCount);
    std::vector<std::optional<Error>> errors(archiveCount);

    tbb::parallel_for(std::size_t(0), archiveCount, [&](std::size_t archiveIndex) {
        if (stop.stop_requested())
            return;
        const MountedArchive& archive = files.getArchive(archiveIndex);
        if (archive.ioStore == nullptr)
            return;
        const IoStoreToc& toc = archive.ioStore->getToc();
        std::int64_t chunk = toc.findChunk(FIoChunkId::create(toc.getContainerId(), 0, EIoChunkType::ContainerHeader, game));
        if (chunk < 0)
            return;

        std::vector<std::byte> data(archive.ioStore->getChunkSize(static_cast<std::size_t>(chunk)));
        Result<void> read = archive.ioStore->read(static_cast<std::size_t>(chunk), 0, data, stop);
        if (!read) {
            errors[archiveIndex] = read.error();
            return;
        }

        ByteReader reader{data};
        std::uint32_t signature = bVersioned ? reader.read<std::uint32_t>() : containerHeaderSignature;
        EIoContainerHeaderVersion version =
            bVersioned ? static_cast<EIoContainerHeaderVersion>(reader.read<std::uint32_t>()) : EIoContainerHeaderVersion::Initial;
        reader.skip(8);
        if (!reader.hasFailed() && version < EIoContainerHeaderVersion::OptionalSegmentPackages)
            reader.skip(4);
        if (game < EGame::GAME_UE5_0) {
            reader.skip(reader.readCount(1));
            reader.skip(reader.readCount(1));
        }
        if (reader.hasFailed()) {
            errors[archiveIndex] = reader.getError();
            return;
        }
        if (signature != containerHeaderSignature) {
            errors[archiveIndex] = Error{ErrorCode::BadMagic, "readPackageStore.signature", 0};
            return;
        }
        if (version > latestContainerHeaderVersion) {
            errors[archiveIndex] = Error{ErrorCode::UnsupportedVersion, "readPackageStore.version", 0};
            return;
        }
        auto container = std::make_unique<PackageStore::Container>();
        const StoreEntryLayout layout = getStoreEntryLayout(version, game);
        Result<void> main = container->readEntries(reader, version, layout);
        if (main && version >= EIoContainerHeaderVersion::OptionalSegmentPackages)
            main = container->readEntries(reader, version, layout);
        if (!main) {
            errors[archiveIndex] = main.error();
            return;
        }
        container->indexIds();
        store.containers[archiveIndex] = std::move(container);
    });
    if (stop.stop_requested())
        return fail(ErrorCode::Cancelled, "readPackageStore");

    for (std::size_t i = 0; i < archiveCount; i++)
        if (errors[i])
            store.problems.push_back(ArchiveProblem{files.getArchive(i).name, *errors[i]});
    for (const std::unique_ptr<PackageStore::Container>& container : store.containers)
        store.entryCount += container != nullptr ? container->ids.size() : 0;
    return store;
}

}
