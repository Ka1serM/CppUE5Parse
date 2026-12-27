#include "CppUE5Parse/Package/ZenPackage.h"

#include <algorithm>
#include <cstring>
#include <format>

#include <ankerl/unordered_dense.h>
#include <oneapi/tbb/collaborative_call_once.h>

#include "CppUE5Parse/Provider/FileProvider.h"

namespace ue5parse {

namespace {

constexpr std::uint32_t exportCommandSerialize = 1;
constexpr std::uint32_t packageFilterEditorOnly = 0x80000000;
constexpr std::uint32_t packageUnversionedProperties = 0x2000;
constexpr std::uint32_t inlineBulkDataSectionVersion = 4;

struct UE4PackageSummary {
    FMappedName name;
    FMappedName sourceName;
    std::uint32_t packageFlags;
    std::uint32_t cookedHeaderSize;
    std::int32_t nameMapNamesOffset;
    std::int32_t nameMapNamesSize;
    std::int32_t nameMapHashesOffset;
    std::int32_t nameMapHashesSize;
    std::int32_t importMapOffset;
    std::int32_t exportMapOffset;
    std::int32_t exportBundlesOffset;
    std::int32_t graphDataOffset;
    std::int32_t graphDataSize;
    std::int32_t pad;

    std::uint32_t getHeaderSize() const { return static_cast<std::uint32_t>(graphDataOffset) + static_cast<std::uint32_t>(graphDataSize); }
};
static_assert(sizeof(UE4PackageSummary) == 64);

struct UE4ExportBundleHeader {
    std::uint32_t firstEntryIndex;
    std::uint32_t entryCount;
};

struct ZenSummary {
    std::uint32_t hasVersioningInfo;
    std::uint32_t headerSize;
    FMappedName name;
    std::uint32_t packageFlags;
    std::uint32_t cookedHeaderSize;
    std::int32_t importedPublicExportHashesOffset;
    std::int32_t importMapOffset;
    std::int32_t exportMapOffset;
    std::int32_t exportBundleEntriesOffset;
    std::int32_t graphDataOffset = 0;
    std::int32_t dependencyBundleHeadersOffset = 0;
    std::int32_t dependencyBundleEntriesOffset = 0;
    std::int32_t importedPackageNamesOffset = 0;
};

struct IdHash {
    using is_avalanching = void;
    std::uint64_t operator()(std::uint64_t value) const noexcept { return value; }
};

bool isRange(std::int64_t begin, std::int64_t end, std::size_t elementSize, std::size_t limit) {
    return begin >= 0 && end >= begin && static_cast<std::size_t>(end) <= limit && (static_cast<std::size_t>(end - begin) % elementSize) == 0;
}

template <class T>
std::vector<T> copyRange(std::span<const std::byte> bytes, std::int64_t begin, std::int64_t end) {
    std::vector<T> out(static_cast<std::size_t>(end - begin) / sizeof(T));
    if (!out.empty())
        std::memcpy(out.data(), bytes.data() + begin, out.size() * sizeof(T));
    return out;
}

Result<std::vector<FName>> readImportedPackageNames(std::span<const std::byte> bytes, Arena& storage) {
    ByteReader reader{bytes};
    Result<std::vector<FName>> entries = readNameBatch(reader, storage);
    if (!entries)
        return entries;
    std::vector<FName> names(entries->size());
    for (std::size_t i = 0; i < names.size(); i++)
        names[i] = makeName(*entries, static_cast<std::uint32_t>(i), reader.read<std::uint32_t>());
    if (reader.hasFailed())
        return std::unexpected(reader.getError());
    return names;
}

std::size_t getZenSummarySize(EGame game) {
    if (usesEarlyAccessZenFormat(game))
        return 40;
    return game >= EGame::GAME_UE5_3 ? 52 : 44;
}

class PackageIndexMapper {
public:
    explicit PackageIndexMapper(std::vector<FPackageObjectIndex>& imports) : imports(imports) {
        for (std::size_t i = 0; i < imports.size(); i++)
            byValue.try_emplace(imports[i].value, static_cast<std::int32_t>(i));
    }

    std::int32_t map(FPackageObjectIndex index) {
        if (index.isNull())
            return 0;
        if (index.isExport())
            return static_cast<std::int32_t>(index.getIndex()) + 1;
        auto [found, inserted] = byValue.try_emplace(index.value, static_cast<std::int32_t>(imports.size()));
        if (inserted)
            imports.push_back(index);
        return -(found->second + 1);
    }

private:
    std::vector<FPackageObjectIndex>& imports;
    ankerl::unordered_dense::map<std::uint64_t, std::int32_t, IdHash> byValue;
};

Result<std::uint64_t> placeExports(std::span<const FExportBundleEntry> entries, std::uint32_t firstEntry, std::uint32_t entryCount, std::uint64_t position,
                                   std::span<const FExportMapEntry> exportMap, std::vector<PackageExport>& exports) {
    if (firstEntry > entries.size() || entryCount > entries.size() - firstEntry)
        return fail(ErrorCode::InvalidData, "parseZenPackageHeader.bundle");
    for (const FExportBundleEntry& entry : entries.subspan(firstEntry, entryCount)) {
        if (entry.commandType != exportCommandSerialize)
            continue;
        if (entry.localExportIndex >= exportMap.size())
            return fail(ErrorCode::InvalidData, "parseZenPackageHeader.bundleEntry");
        exports[entry.localExportIndex].dataOffset = position;
        exports[entry.localExportIndex].cookedOffset = exportMap[entry.localExportIndex].cookedSerialOffset;
        position += exportMap[entry.localExportIndex].cookedSerialSize;
    }
    return position;
}

Result<void> readExportOffsets(std::span<const std::byte> data, const ZenSummary& summary, EGame game, const std::optional<PackageStoreEntry>& storeEntry,
                               std::span<const FExportMapEntry> exportMap, std::vector<PackageExport>& exports) {
    if (game >= EGame::GAME_UE5_3) {
        for (std::size_t i = 0; i < exportMap.size(); i++) {
            exports[i].dataOffset = summary.headerSize + exportMap[i].cookedSerialOffset;
            exports[i].cookedOffset = summary.cookedHeaderSize + exportMap[i].cookedSerialOffset;
        }
        return {};
    }
    std::uint32_t bundleCount = storeEntry ? storeEntry->exportBundleCount : 1;
    std::int64_t entriesEnd = summary.graphDataOffset;
    std::size_t limit = data.size();
    if (!isRange(summary.exportBundleEntriesOffset, entriesEnd, sizeof(FExportBundleEntry), limit)
        || !isRange(summary.graphDataOffset, summary.graphDataOffset + std::int64_t(bundleCount) * 16, 16, limit))
        return fail(ErrorCode::InvalidData, "parseZenPackageHeader.bundles");
    std::vector<FExportBundleEntry> entries = copyRange<FExportBundleEntry>(data, summary.exportBundleEntriesOffset, entriesEnd);
    std::vector<FExportBundleHeader> bundles =
        copyRange<FExportBundleHeader>(data, summary.graphDataOffset, summary.graphDataOffset + std::int64_t(bundleCount) * 16);
    for (const FExportBundleHeader& bundle : bundles) {
        Result<std::uint64_t> end =
            placeExports(entries, bundle.firstEntryIndex, bundle.entryCount, summary.headerSize + bundle.serialOffset, exportMap, exports);
        if (!end)
            return std::unexpected(end.error());
    }
    return {};
}

std::uint64_t getInlineBulkDataMapOffset(std::uint32_t headerSize, std::span<const FExportMapEntry> exportMap, std::span<const FCellExportMapEntry> cells) {
    std::uint64_t exportsEnd = 0;
    for (const FExportMapEntry& entry : exportMap)
        exportsEnd = std::max(exportsEnd, entry.cookedSerialOffset + entry.cookedSerialSize);
    for (const FCellExportMapEntry& cell : cells)
        exportsEnd = std::max(exportsEnd, cell.cookedSerialOffset + cell.cookedSerialSize);
    return (headerSize + exportsEnd + 7) / 8 * 8;
}

void readExports(ZenPackageHeader& header, std::span<const FExportMapEntry> exportMap, std::span<const FName> globalNames) {
    PackageHeader& common = header.common;
    PackageIndexMapper mapper(header.imports);
    common.exports.resize(exportMap.size());
    header.publicExportHashes.resize(exportMap.size());
    for (std::size_t i = 0; i < exportMap.size(); i++) {
        const FExportMapEntry& entry = exportMap[i];
        PackageExport& out = common.exports[i];
        std::span<const FName> nameSource = entry.objectName.isGlobal() ? globalNames : std::span<const FName>(common.names);
        out.name = makeName(nameSource, entry.objectName.getIndex(), entry.objectName.number);
        out.outerIndex = mapper.map(entry.outerIndex);
        out.classIndex = mapper.map(entry.classIndex);
        out.superIndex = mapper.map(entry.superIndex);
        out.templateIndex = mapper.map(entry.templateIndex);
        out.objectFlags = entry.objectFlags;
        out.serialSize = entry.cookedSerialSize;
        header.publicExportHashes[i] = entry.publicExportHash;
        //! The early access export map stores a 32-bit export hash before the object flags.
        if (header.importKind == PackageImportKind::HashInIndex) {
            header.publicExportHashes[i] = entry.publicExportHash & 0xFFFFFFFFu;
            out.objectFlags = static_cast<std::uint32_t>(entry.publicExportHash >> 32);
        }
    }
    common.importCount = header.imports.size();
}

Result<ZenPackageHeader> parseUE4PackageHeader(std::span<const std::byte> data, EGame game, const std::optional<PackageStoreEntry>& storeEntry,
                                               std::span<const FName> globalNames) {
    ZenPackageHeader header;
    PackageHeader& common = header.common;
    ByteReader reader{data};
    const UE4PackageSummary summary = reader.read<UE4PackageSummary>();
    if (reader.hasFailed())
        return std::unexpected(reader.getError());
    const std::uint32_t headerSize = summary.getHeaderSize();
    if (headerSize > data.size() || headerSize < sizeof(UE4PackageSummary))
        return fail(ErrorCode::InvalidData, "parseZenPackageHeader.headerSize");
    std::span<std::byte> owned = common.storage->allocate<std::byte>(headerSize);
    std::memcpy(owned.data(), data.data(), owned.size());
    data = owned;

    const std::uint32_t bundleCount = storeEntry ? storeEntry->exportBundleCount : 1;
    const std::int64_t bundleEntriesOffset = summary.exportBundlesOffset + std::int64_t(bundleCount) * sizeof(UE4ExportBundleHeader);
    const std::size_t limit = data.size();
    if (!isRange(summary.nameMapNamesOffset, std::int64_t(summary.nameMapNamesOffset) + summary.nameMapNamesSize, 1, limit) || summary.nameMapHashesSize < 0
        || !isRange(summary.importMapOffset, summary.exportMapOffset, sizeof(FPackageObjectIndex), limit)
        || !isRange(summary.exportMapOffset, summary.exportBundlesOffset, sizeof(FExportMapEntry), limit)
        || !isRange(bundleEntriesOffset, summary.graphDataOffset, sizeof(FExportBundleEntry), limit))
        return fail(ErrorCode::InvalidData, "parseZenPackageHeader.offsets");

    Result<std::vector<FName>> names =
        readUE4NameBatch(data.subspan(static_cast<std::size_t>(summary.nameMapNamesOffset), static_cast<std::size_t>(summary.nameMapNamesSize)),
                         static_cast<std::size_t>(summary.nameMapHashesSize), *common.storage);
    if (!names)
        return std::unexpected(names.error());
    common.names = std::move(*names);
    common.name = makeName(common.names, summary.name.getIndex(), summary.name.number);
    common.unversionedProperties = (summary.packageFlags & packageUnversionedProperties) != 0;
    common.filterEditorOnly = (summary.packageFlags & packageFilterEditorOnly) != 0;
    common.packageFlags = summary.packageFlags;
    common.fileVersion = getPackageFileVersion(game);

    header.importKind = PackageImportKind::GlobalIndex;
    header.imports = copyRange<FPackageObjectIndex>(data, summary.importMapOffset, summary.exportMapOffset);
    if (storeEntry)
        header.importedPackages.assign(storeEntry->importedPackages.begin(), storeEntry->importedPackages.end());
    const std::vector<FExportMapEntry> exportMap = copyRange<FExportMapEntry>(data, summary.exportMapOffset, summary.exportBundlesOffset);
    readExports(header, exportMap, globalNames);

    const std::vector<UE4ExportBundleHeader> bundles = copyRange<UE4ExportBundleHeader>(data, summary.exportBundlesOffset, bundleEntriesOffset);
    const std::vector<FExportBundleEntry> entries = copyRange<FExportBundleEntry>(data, bundleEntriesOffset, summary.graphDataOffset);
    std::uint64_t position = headerSize;
    for (const UE4ExportBundleHeader& bundle : bundles) {
        Result<std::uint64_t> end = placeExports(entries, bundle.firstEntryIndex, bundle.entryCount, position, exportMap, common.exports);
        if (!end)
            return std::unexpected(end.error());
        position = *end;
    }
    return header;
}

}

std::uint32_t peekZenHeaderSize(std::span<const std::byte> summary, EGame game) {
    if (game < EGame::GAME_UE5_0) {
        ByteReader reader{summary};
        const UE4PackageSummary header = reader.read<UE4PackageSummary>();
        return reader.hasFailed() ? 0 : header.getHeaderSize();
    }
    if (summary.size() < 8)
        return 0;
    std::uint32_t size;
    std::memcpy(&size, summary.data() + (usesEarlyAccessZenFormat(game) ? 0 : 4), 4);
    return size;
}

Result<ZenPackageHeader> parseZenPackageHeader(std::span<const std::byte> data, EGame game, const std::optional<PackageStoreEntry>& storeEntry,
                                               std::span<const FName> globalNames) {
    if (game < EGame::GAME_UE5_0)
        return parseUE4PackageHeader(data, game, storeEntry, globalNames);
    ZenPackageHeader header;
    PackageHeader& common = header.common;
    ByteReader reader{data};

    const bool bEarlyAccess = usesEarlyAccessZenFormat(game);
    if (bEarlyAccess)
        header.importKind = PackageImportKind::HashInIndex;
    ZenSummary summary;
    summary.hasVersioningInfo = bEarlyAccess ? 0 : reader.read<std::uint32_t>();
    summary.headerSize = reader.read<std::uint32_t>();
    summary.name = reader.read<FMappedName>();
    summary.packageFlags = reader.read<std::uint32_t>();
    summary.cookedHeaderSize = reader.read<std::uint32_t>();
    summary.importedPublicExportHashesOffset = bEarlyAccess ? 0 : reader.read<std::int32_t>();
    summary.importMapOffset = reader.read<std::int32_t>();
    summary.exportMapOffset = reader.read<std::int32_t>();
    summary.exportBundleEntriesOffset = reader.read<std::int32_t>();
    //! The early access summary has no imported public export hashes; a package import stores the export hash.
    if (bEarlyAccess)
        summary.importedPublicExportHashesOffset = summary.importMapOffset;
    if (game >= EGame::GAME_UE5_3) {
        summary.dependencyBundleHeadersOffset = reader.read<std::int32_t>();
        summary.dependencyBundleEntriesOffset = reader.read<std::int32_t>();
        summary.importedPackageNamesOffset = reader.read<std::int32_t>();
    } else {
        summary.graphDataOffset = reader.read<std::int32_t>();
    }
    if (reader.hasFailed())
        return std::unexpected(reader.getError());
    if (summary.headerSize > data.size() || summary.headerSize < getZenSummarySize(game))
        return fail(ErrorCode::InvalidData, "parseZenPackageHeader.headerSize");
    std::span<std::byte> owned = common.storage->allocate<std::byte>(summary.headerSize);
    std::memcpy(owned.data(), data.data(), owned.size());
    data = owned;
    reader = ByteReader{data};
    reader.seek(getZenSummarySize(game));

    common.unversionedProperties = summary.hasVersioningInfo == 0;
    common.unversioned = summary.hasVersioningInfo == 0;
    common.filterEditorOnly = (summary.packageFlags & packageFilterEditorOnly) != 0;
    common.packageFlags = summary.packageFlags;
    common.fileVersion = getPackageFileVersion(game);
    std::uint32_t zenVersion = 0;
    if (summary.hasVersioningInfo != 0) {
        zenVersion = reader.read<std::uint32_t>();
        common.fileVersion.fileVersionUE4 = reader.read<std::int32_t>();
        common.fileVersion.fileVersionUE5 = reader.read<std::int32_t>();
        reader.skip(sizeof(std::int32_t));
        common.customVersions.resize(reader.readCount(sizeof(FCustomVersion)));
        for (FCustomVersion& customVersion : common.customVersions)
            customVersion = reader.read<FCustomVersion>();
        std::ranges::sort(common.customVersions, {}, &FCustomVersion::key);
    }
    using V = EUnrealEngineObjectUE5Version;

    std::int64_t cellImportMapOffset = summary.exportBundleEntriesOffset;
    std::int64_t cellExportMapOffset = summary.exportBundleEntriesOffset;
    if (game >= EGame::GAME_UE5_6 && common.fileVersion >= V::VERSE_CELLS) {
        cellImportMapOffset = reader.read<std::int32_t>();
        cellExportMapOffset = reader.read<std::int32_t>();
    }

    Result<std::vector<FName>> names = readNameBatch(reader, *common.storage);
    if (!names)
        return std::unexpected(names.error());
    common.names = std::move(*names);
    common.name = makeName(common.names, summary.name.getIndex(), summary.name.number);

    //! An unversioned UE 6 package has no version; without a bulk data map the export hashes follow the names directly.
    const std::int64_t gapAfterNames = summary.importedPublicExportHashesOffset - static_cast<std::int64_t>(reader.getPosition());
    const bool hasInlineBulkDataSection = summary.hasVersioningInfo != 0 ? zenVersion >= inlineBulkDataSectionVersion
                                                                         : game >= EGame::GAME_UE6_0 && gapAfterNames < std::int64_t(sizeof(std::int64_t));
    if ((!hasInlineBulkDataSection && game >= EGame::GAME_UE5_2 && common.fileVersion >= V::DATA_RESOURCES) || game == EGame::GAME_TheFirstDescendant) {
        if (game >= EGame::GAME_UE5_4) {
            std::uint64_t pad = reader.read<std::uint64_t>();
            if (pad > 8)
                return fail(ErrorCode::InvalidData, "parseZenPackageHeader.bulkDataPad");
            reader.skip(static_cast<std::size_t>(pad));
        }
        std::int64_t size = reader.read<std::int64_t>();
        if (reader.hasFailed())
            return std::unexpected(reader.getError());
        if (size < 0 || static_cast<std::uint64_t>(size) > reader.getRemaining() || size % sizeof(FBulkDataMapEntry) != 0)
            return fail(ErrorCode::InvalidData, "parseZenPackageHeader.bulkDataMap");
        std::size_t at = reader.getPosition();
        common.bulkDataMap = copyRange<FBulkDataMapEntry>(data, static_cast<std::int64_t>(at), static_cast<std::int64_t>(at) + size);
    }
    if (reader.hasFailed())
        return std::unexpected(reader.getError());

    std::size_t limit = data.size();
    if (!isRange(summary.importedPublicExportHashesOffset, summary.importMapOffset, 8, limit)
        || !isRange(summary.importMapOffset, summary.exportMapOffset, 8, limit)
        || !isRange(summary.exportMapOffset, cellImportMapOffset, sizeof(FExportMapEntry), limit)
        || !isRange(cellImportMapOffset, cellExportMapOffset, 8, limit) || !isRange(cellExportMapOffset, summary.exportBundleEntriesOffset, 1, limit))
        return fail(ErrorCode::InvalidData, "parseZenPackageHeader.offsets");
    header.importedPublicExportHashes = copyRange<std::uint64_t>(data, summary.importedPublicExportHashesOffset, summary.importMapOffset);
    header.imports = copyRange<FPackageObjectIndex>(data, summary.importMapOffset, summary.exportMapOffset);
    std::vector<FExportMapEntry> exportMap = copyRange<FExportMapEntry>(data, summary.exportMapOffset, cellImportMapOffset);
    if (hasInlineBulkDataSection)
        header.bulkDataMapOffset = getInlineBulkDataMapOffset(summary.headerSize, exportMap,
                                                              copyRange<FCellExportMapEntry>(data, cellExportMapOffset, summary.exportBundleEntriesOffset));
    if (storeEntry)
        header.importedPackages.assign(storeEntry->importedPackages.begin(), storeEntry->importedPackages.end());

    if (summary.importedPackageNamesOffset > 0 && static_cast<std::uint32_t>(summary.importedPackageNamesOffset) < summary.headerSize) {
        Result<std::vector<FName>> importedNames =
            readImportedPackageNames(data.subspan(static_cast<std::size_t>(summary.importedPackageNamesOffset)), *common.storage);
        if (!importedNames)
            return std::unexpected(importedNames.error());
        header.importedPackageNames = std::move(*importedNames);
    }

    readExports(header, exportMap, globalNames);
    Result<void> offsets = readExportOffsets(data, summary, game, storeEntry, exportMap, common.exports);
    if (!offsets)
        return std::unexpected(offsets.error());
    return header;
}

struct ZenPackage::HashLookup {
    tbb::collaborative_once_flag once;
    ankerl::unordered_dense::map<std::uint64_t, std::uint32_t, IdHash> byPublicHash;
};

ZenPackage::ZenPackage(const FileProvider& provider, ChunkLocation chunk, FPackageId id, ZenPackageHeader header)
    : Package(provider, std::move(header.common)), chunk(chunk), id(id), imports(std::move(header.imports)),
      importedPublicExportHashes(std::move(header.importedPublicExportHashes)), importedPackages(std::move(header.importedPackages)),
      importedPackageNames(std::move(header.importedPackageNames)), publicExportHashes(std::move(header.publicExportHashes)), importKind(header.importKind),
      imported(std::make_unique<std::atomic<const Package*>[]>(importedPackages.size())), hashLookup(std::make_unique<HashLookup>()) {}

ZenPackage::~ZenPackage() = default;

const ZenPackage::HashLookup& ZenPackage::getHashLookup() const {
    tbb::collaborative_call_once(hashLookup->once, [&] {
        hashLookup->byPublicHash.reserve(publicExportHashes.size());
        for (std::uint32_t i = 0; i < publicExportHashes.size(); i++)
            hashLookup->byPublicHash.try_emplace(publicExportHashes[i], i);
    });
    return *hashLookup;
}

std::int64_t ZenPackage::findExportByPublicHash(std::uint64_t publicExportHash) const {
    const HashLookup& lookup = getHashLookup();
    auto found = lookup.byPublicHash.find(publicExportHash);
    return found != lookup.byPublicHash.end() ? found->second : -1;
}

const FPackageObjectIndex* ZenPackage::findImport(std::int32_t packageIndex) const {
    if (packageIndex >= 0)
        return nullptr;
    std::size_t import = static_cast<std::size_t>(-(static_cast<std::int64_t>(packageIndex) + 1));
    return import < imports.size() ? &imports[import] : nullptr;
}

ResolvedObject ZenPackage::resolveImport(std::size_t importIndex, std::stop_token stop) const {
    const FPackageObjectIndex index = imports[importIndex];
    if (index.isExport()) {
        if (index.getIndex() >= getExportCount())
            return {};
        return ResolvedObject::makeExport(this, static_cast<std::uint32_t>(index.getIndex()));
    }
    if (index.isScriptImport()) {
        const FScriptObjectEntry* entry = getProvider().getScriptObjects().find(index);
        if (entry == nullptr)
            return {};
        return ResolvedObject::makeScript(&getProvider(), entry);
    }
    if (!index.isPackageImport())
        return {};
    if (importKind == PackageImportKind::GlobalIndex)
        return resolveGlobalImport(importIndex, stop);
    const bool exportHashInImportIndex = importKind == PackageImportKind::HashInIndex;
    std::uint32_t packageIndex = index.getImportedPackageIndex();
    std::uint32_t hashIndex = index.getImportedPublicExportHashIndex();
    if (packageIndex >= importedPackages.size() || (!exportHashInImportIndex && hashIndex >= importedPublicExportHashes.size()))
        return {};
    Result<const Package*> other = loadImportedPackage(packageIndex, stop);
    if (!other && other.error().code == ErrorCode::MissingPackage)
        return ResolvedObject::makeMissingImport(this, static_cast<std::uint32_t>(importIndex));
    if (!other)
        return {};
    std::int64_t exportIndex = (*other)->findExportByPublicHash(exportHashInImportIndex ? hashIndex : importedPublicExportHashes[hashIndex]);
    if (exportIndex < 0)
        return {};
    return ResolvedObject::makeExport(*other, static_cast<std::uint32_t>(exportIndex));
}

Result<const Package*> ZenPackage::loadImportedPackage(std::size_t packageIndex, std::stop_token stop) const {
    if (const Package* loaded = imported[packageIndex].load(std::memory_order_acquire))
        return loaded;
    Result<const Package*> loaded = getProvider().loadPackage(importedPackages[packageIndex], stop);
    if (loaded)
        imported[packageIndex].store(*loaded, std::memory_order_release);
    return loaded;
}

//! A UE 4 import does not say which imported package has its export, so each one is searched.
ResolvedObject ZenPackage::resolveGlobalImport(std::size_t importIndex, std::stop_token stop) const {
    bool missing = false;
    for (std::size_t i = 0; i < importedPackages.size(); i++) {
        const Result<const Package*> other = loadImportedPackage(i, stop);
        if (!other) {
            missing |= other.error().code == ErrorCode::MissingPackage;
            continue;
        }
        const std::int64_t exportIndex = (*other)->findExportByPublicHash(imports[importIndex].value);
        if (exportIndex >= 0)
            return ResolvedObject::makeExport(*other, static_cast<std::uint32_t>(exportIndex));
    }
    return missing ? ResolvedObject::makeMissingImport(this, static_cast<std::uint32_t>(importIndex)) : ResolvedObject();
}

ResolvedObject ZenPackage::resolve(std::int32_t packageIndex, std::stop_token stop) const {
    if (packageIndex > 0) {
        if (static_cast<std::size_t>(packageIndex) > getExportCount())
            return {};
        return ResolvedObject::makeExport(this, static_cast<std::uint32_t>(packageIndex - 1));
    }
    const FPackageObjectIndex* import = findImport(packageIndex);
    return import != nullptr ? resolveImport(static_cast<std::size_t>(import - imports.data()), stop) : ResolvedObject();
}

void ZenPackage::appendImportPathName(std::size_t importIndex, std::string& out) const {
    if (importIndex >= imports.size() || !imports[importIndex].isPackageImport())
        return;
    if (importKind == PackageImportKind::GlobalIndex) {
        out += std::format("global import {:016X}", imports[importIndex].value);
        return;
    }
    const std::uint32_t packageIndex = imports[importIndex].getImportedPackageIndex();
    if (packageIndex < importedPackageNames.size()) {
        importedPackageNames[packageIndex].appendTo(out);
        return;
    }
    if (packageIndex < importedPackages.size())
        out += std::format("package id {:016X}", importedPackages[packageIndex].value);
}

bool ZenPackage::resolveLoads(std::int32_t packageIndex) const {
    const FPackageObjectIndex* import = findImport(packageIndex);
    if (import == nullptr || !import->isPackageImport())
        return false;
    if (importKind == PackageImportKind::GlobalIndex)
        return std::ranges::any_of(std::span(this->imported.get(), importedPackages.size()),
                                   [](const std::atomic<const Package*>& package) { return package.load(std::memory_order_acquire) == nullptr; });
    const std::uint32_t imported = import->getImportedPackageIndex();
    if (imported >= importedPackages.size())
        return false;
    return this->imported[imported].load(std::memory_order_acquire) == nullptr;
}

std::uint64_t ZenPackage::getExportDataSize() const {
    return getProvider().getFiles().getChunkSize(chunk);
}

Result<void> ZenPackage::readExportData(std::uint64_t offset, std::span<std::byte> out, std::stop_token stop) const {
    std::uint64_t chunkSize = getExportDataSize();
    if (offset > chunkSize || out.size() > chunkSize - offset)
        return fail(ErrorCode::InvalidData, "ZenPackage.readExportData.range");
    return getProvider().getFiles().readChunk(chunk, offset, out, stop);
}

std::optional<ChunkLocation> ZenPackage::findBulkData(EIoChunkType type, std::uint8_t cookedIndex) const {
    return getProvider().getFiles().findChunk(FIoChunkId::create(id.value, cookedIndex, type, getProvider().getGame()));
}

std::optional<std::uint64_t> ZenPackage::getBulkDataSize(EIoChunkType type, std::uint8_t cookedIndex) const {
    std::optional<ChunkLocation> location = findBulkData(type, cookedIndex);
    if (!location)
        return std::nullopt;
    return getProvider().getFiles().getChunkSize(*location);
}

Result<void> ZenPackage::readBulkData(EIoChunkType type, std::uint8_t cookedIndex, std::uint64_t offset, std::span<std::byte> out) const {
    std::optional<ChunkLocation> location = findBulkData(type, cookedIndex);
    if (!location)
        return fail(ErrorCode::MissingChunk, "ZenPackage.readBulkData");
    std::uint64_t chunkSize = getProvider().getFiles().getChunkSize(*location);
    if (offset > chunkSize || out.size() > chunkSize - offset)
        return fail(ErrorCode::InvalidData, "ZenPackage.readBulkData.range");
    return getProvider().getFiles().readChunk(*location, offset, out);
}

}
