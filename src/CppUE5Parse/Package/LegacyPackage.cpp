#include "CppUE5Parse/Package/LegacyPackage.h"

#include <algorithm>

#include "CppUE5Parse/Compress/LegacyCompression.h"
#include "CppUE5Parse/Core/ByteReader.h"
#include "CppUE5Parse/Core/Text.h"
#include "CppUE5Parse/GameTypes/RocketLeague/RocketLeagueDecrypt.h"
#include "CppUE5Parse/Provider/FileProvider.h"

namespace ue5parse {

namespace {

constexpr std::uint32_t packageFileTag = 0x9E2A83C1;
constexpr std::uint32_t swappedPackageFileTag = 0xC1832A9E;
//! State of Decay 2 starts its packages with "one" and omits the version fields.
constexpr std::uint32_t stateOfDecay2PackageTag = 0x00656E6F;
//! Ash Echoes replaces the package tag; the rest of the summary is standard.
constexpr std::uint32_t ashEchoesPackageTag = 0x56DE5ECA;
//! Line of Sight replaces the package tag; the rest of the summary is standard.
constexpr std::uint32_t lineOfSightPackageTag = 0x180477E3;
//! Tower of Fantasy XORs the summary counts and offsets with this value.
constexpr std::uint32_t towerOfFantasySummaryMask = 0xEEB2CEC7;
constexpr std::uint32_t packageFilterEditorOnly = 0x80000000;
constexpr std::uint32_t packageUncookedOnly = 0x00000100;
constexpr std::uint32_t packageUnversionedProperties = 0x2000;
constexpr std::int32_t oldestLegacyFileVersion = -9;
constexpr std::uint32_t dataResourceAddedCookedIndex = 2;
//! UE3 compression flags: the value 2 means LZO there, not Gzip, and 4 means LZX.
constexpr std::uint32_t compressZlib = 0x1;
constexpr std::uint32_t compressLzo = 0x2;
constexpr std::uint32_t compressCustom = 0x4;
constexpr std::uint32_t validCompressionFlags = 0xFFF;

using V3 = EUnrealEngineObjectUE3Version;
using V4 = EUnrealEngineObjectUE4Version;
using V5 = EUnrealEngineObjectUE5Version;

std::int32_t unpackLegacyFileVersion(std::int32_t legacyFileVersion) {
    if (legacyFileVersion == 0xF7)
        legacyFileVersion = static_cast<std::int32_t>(0xFFFFFF00u | 0xF7u);
    if (legacyFileVersion >= 0 || (static_cast<std::uint32_t>(legacyFileVersion) >> 8) == 0xFFFFFF)
        return legacyFileVersion;
    return static_cast<std::int32_t>(0xFFFFFF00u | (static_cast<std::uint32_t>(legacyFileVersion) & 0xFF));
}

void skipString(ByteReader& reader) {
    bool wide = false;
    reader.readStringBytes(wide);
}

void skipEngineVersion(ByteReader& reader) {
    reader.skip(3 * sizeof(std::uint16_t) + sizeof(std::uint32_t));
    skipString(reader);
}

void skipArray(ByteReader& reader, std::size_t elementSize) {
    std::uint32_t count = reader.readCount(elementSize);
    reader.skip(std::size_t(count) * elementSize);
}

void readCustomVersions(ByteReader& reader, std::int32_t legacyFileVersion, std::vector<FCustomVersion>& out) {
    std::uint32_t count = reader.readCount(legacyFileVersion == -2 ? 8 : 20);
    out.reserve(count);
    for (std::uint32_t i = 0; i < count && !reader.hasFailed(); i++) {
        FCustomVersion version;
        if (legacyFileVersion == -2) {
            version.key.d = reader.read<std::uint32_t>();
            version.version = reader.read<std::int32_t>();
        } else {
            version.key = reader.read<FGuid>();
            version.version = reader.read<std::int32_t>();
            if (legacyFileVersion >= -5)
                skipString(reader);
        }
        out.push_back(version);
    }
    std::ranges::sort(out, {}, &FCustomVersion::key);
}

FName readName(ByteReader& reader, std::span<const FName> names) {
    std::uint32_t index = reader.read<std::uint32_t>();
    std::uint32_t number = reader.read<std::uint32_t>();
    return makeName(names, index, number);
}

bool readBool(ByteReader& reader) {
    return reader.read<std::int32_t>() != 0;
}

struct SummaryOffsets {
    std::int32_t nameCount = 0;
    std::int32_t nameOffset = 0;
    std::int32_t exportCount = 0;
    std::int32_t exportOffset = 0;
    std::int32_t importCount = 0;
    std::int32_t importOffset = 0;
    std::int32_t dataResourceOffset = -1;
    std::uint32_t packageFlags = 0;
    //! State of Decay 2 stores its table offsets as if the summary had the standard size.
    std::int64_t offsetShift = 0;
};

std::size_t getTableOffset(const SummaryOffsets& summary, std::int32_t offset) {
    std::int64_t shifted = offset - summary.offsetShift;
    return shifted < 0 ? SIZE_MAX : static_cast<std::size_t>(shifted);
}

Result<SummaryOffsets> readSummary(ByteReader& reader, EGame game, PackageHeader& header) {
    SummaryOffsets summary;
    std::uint32_t tag = reader.read<std::uint32_t>();
    bool stateOfDecay2 = tag == stateOfDecay2PackageTag && game == EGame::GAME_StateOfDecay2;
    if (tag != packageFileTag && tag != ashEchoesPackageTag && tag != lineOfSightPackageTag && !stateOfDecay2)
        return fail(ErrorCode::InvalidData, "parseLegacyPackageHeader.tag");
    std::int32_t legacyFileVersion = 0;
    std::int32_t licenseeVersion = 0;
    if (stateOfDecay2) {
        legacyFileVersion = reader.read<std::int32_t>();
        header.fileVersion = getPackageFileVersion(game);
        summary.packageFlags = packageFilterEditorOnly;
    } else {
        std::int32_t storedLegacyFileVersion = reader.read<std::int32_t>();
        //! Delta Force multiplies the legacy file version by 659.
        if (isDeltaForce(game))
            storedLegacyFileVersion /= 659;
        legacyFileVersion = unpackLegacyFileVersion(storedLegacyFileVersion);
        if (legacyFileVersion >= 0 || legacyFileVersion < oldestLegacyFileVersion)
            return fail(ErrorCode::UnsupportedVersion, "parseLegacyPackageHeader.legacyFileVersion");
        if (legacyFileVersion != -4)
            reader.skip(sizeof(std::int32_t));
        FPackageFileVersion fileVersion;
        fileVersion.fileVersionUE4 = reader.read<std::int32_t>();
        //! Days Gone stores a wrong UE4 file version.
        if (game == EGame::GAME_DaysGone)
            fileVersion.fileVersionUE4 = 498;
        //! The First Berserker: Khazan stores a wrong UE4 file version.
        if (game == EGame::GAME_TheFirstBerserkerKhazan)
            fileVersion.fileVersionUE4 = static_cast<std::int32_t>(V4::AUTOMATIC_VERSION);
        if (legacyFileVersion <= -8)
            fileVersion.fileVersionUE5 = reader.read<std::int32_t>();
        licenseeVersion = reader.read<std::int32_t>();
        header.licenseeVersion = licenseeVersion;
        header.unversioned = fileVersion.fileVersionUE4 == 0 && fileVersion.fileVersionUE5 == 0 && licenseeVersion == 0;
        header.fileVersion = header.unversioned ? getPackageFileVersion(game) : fileVersion;
    }
    const FPackageFileVersion& version = header.fileVersion;
    if (version < V4::OLDEST_LOADABLE_PACKAGE)
        return fail(ErrorCode::UnsupportedVersion, "parseLegacyPackageHeader.fileVersion");

    if (!stateOfDecay2) {
        if (version >= V5::PACKAGE_SAVED_HASH)
            reader.skip(20 + sizeof(std::int32_t));
        if (legacyFileVersion <= -2)
            readCustomVersions(reader, legacyFileVersion, header.customVersions);
        if (version < V5::PACKAGE_SAVED_HASH)
            reader.skip(sizeof(std::int32_t));
        skipString(reader);
        summary.packageFlags = reader.read<std::uint32_t>();
    }
    bool filterEditorOnly = (summary.packageFlags & packageFilterEditorOnly) != 0;
    header.filterEditorOnly = filterEditorOnly;
    summary.nameCount = reader.read<std::int32_t>();
    summary.nameOffset = reader.read<std::int32_t>();
    if (version >= V5::ADD_SOFTOBJECTPATH_LIST)
        reader.skip(2 * sizeof(std::int32_t));
    if (!filterEditorOnly && version >= V4::ADDED_PACKAGE_SUMMARY_LOCALIZATION_ID)
        skipString(reader);
    if (version >= V4::SERIALIZE_TEXT_IN_PACKAGES)
        reader.skip(2 * sizeof(std::int32_t));
    summary.exportCount = reader.read<std::int32_t>();
    summary.exportOffset = reader.read<std::int32_t>();
    summary.importCount = reader.read<std::int32_t>();
    summary.importOffset = reader.read<std::int32_t>();
    if (version >= V5::VERSE_CELLS)
        reader.skip(4 * sizeof(std::int32_t));
    if (version >= V5::METADATA_SERIALIZATION_OFFSET)
        reader.skip(sizeof(std::int32_t));
    reader.skip(sizeof(std::int32_t));
    if (version >= V4::ADD_STRING_ASSET_REFERENCES_MAP)
        reader.skip(2 * sizeof(std::int32_t));
    if (version >= V4::ADDED_SEARCHABLE_NAMES)
        reader.skip(sizeof(std::int32_t));
    //! Days Gone stores 4 more bytes before the thumbnail table offset in uncooked-only packages.
    if (game == EGame::GAME_DaysGone && (summary.packageFlags & packageUncookedOnly) != 0)
        reader.skip(sizeof(std::int32_t));
    reader.skip(sizeof(std::int32_t));
    if (version >= V5::IMPORT_TYPE_HIERARCHIES || isDeltaForce(game))
        reader.skip(2 * sizeof(std::int32_t));
    if (version < V5::PACKAGE_SAVED_HASH)
        reader.skip(sizeof(FGuid));
    if (game == EGame::GAME_Valorant_PRE_11_2 || game == EGame::GAME_HYENAS)
        reader.skip(8);
    if (!filterEditorOnly && version >= V4::ADDED_PACKAGE_OWNER)
        reader.skip(sizeof(FGuid) * (version < V4::NON_OUTER_PACKAGE_IMPORT ? 2 : 1));
    skipArray(reader, 2 * sizeof(std::int32_t));
    if (version >= V4::ENGINE_VERSION_OBJECT)
        skipEngineVersion(reader);
    else
        reader.skip(sizeof(std::int32_t));
    if (version >= V4::PACKAGE_SUMMARY_HAS_COMPATIBLE_ENGINE_VERSION)
        skipEngineVersion(reader);
    reader.skip(sizeof(std::uint32_t));
    if (reader.read<std::int32_t>() != 0)
        return fail(ErrorCode::UnknownCompression, "parseLegacyPackageHeader.compressedChunks");
    reader.skip(sizeof(std::uint32_t));
    if (game == EGame::GAME_ArkSurvivalEvolved && licenseeVersion >= 10)
        reader.skip(8);
    std::uint32_t additionalPackages = reader.readCount(sizeof(std::int32_t));
    for (std::uint32_t i = 0; i < additionalPackages && !reader.hasFailed(); i++)
        skipString(reader);
    if (legacyFileVersion > -7)
        reader.skip(sizeof(std::int32_t));
    reader.skip(sizeof(std::int32_t));
    if (game == EGame::GAME_TowerOfFantasy)
        for (std::int32_t* field :
             {&summary.nameCount, &summary.nameOffset, &summary.exportCount, &summary.exportOffset, &summary.importCount, &summary.importOffset})
            *field = static_cast<std::int32_t>(static_cast<std::uint32_t>(*field) ^ towerOfFantasySummaryMask);
    if (game == EGame::GAME_SeaOfThieves || game == EGame::GAME_GearsOfWar4)
        reader.skip(6);
    header.bulkDataStartOffset = reader.read<std::int64_t>();
    if (version >= V4::WORLD_LEVEL_INFO)
        reader.skip(sizeof(std::int32_t));
    if (version >= V4::CHANGED_CHUNKID_TO_BE_AN_ARRAY_OF_CHUNKIDS)
        skipArray(reader, sizeof(std::int32_t));
    else if (version >= V4::ADDED_CHUNKID_TO_ASSETDATA_AND_UPACKAGE)
        reader.skip(sizeof(std::int32_t));
    if (version >= V4::PRELOAD_DEPENDENCIES_IN_COOKED_EXPORTS)
        reader.skip(2 * sizeof(std::int32_t));
    if (version >= V5::NAMES_REFERENCED_FROM_EXPORT_DATA)
        reader.skip(sizeof(std::int32_t));
    if (version >= V5::PAYLOAD_TOC)
        reader.skip(sizeof(std::int64_t));
    if (version >= V5::DATA_RESOURCES || game == EGame::GAME_TheFirstDescendant)
        summary.dataResourceOffset = reader.read<std::int32_t>();
    if (reader.hasFailed())
        return std::unexpected(reader.getError());
    if (stateOfDecay2)
        summary.offsetShift = summary.nameOffset - static_cast<std::int64_t>(reader.getPosition());
    header.unversionedProperties = (summary.packageFlags & packageUnversionedProperties) != 0;
    header.packageFlags = summary.packageFlags;
    return summary;
}

Result<void> readNames(ByteReader& reader, const SummaryOffsets& summary, EGame game, PackageHeader& header,
                       const std::unordered_map<std::string, std::string>* nameReplacements) {
    if (summary.nameCount < 0 || summary.nameOffset < 0)
        return fail(ErrorCode::InvalidData, "parseLegacyPackageHeader.names");
    if (header.fileVersion < V3::Release64)
        return fail(ErrorCode::UnsupportedVersion, "parseLegacyPackageHeader.ansiNames");
    reader.seek(getTableOffset(summary, summary.nameOffset));
    if (static_cast<std::size_t>(summary.nameCount) > reader.getRemaining() / 5)
        return fail(ErrorCode::ReadPastEnd, "parseLegacyPackageHeader.nameCount");
    bool hashes = header.fileVersion >= V4::NAME_HASHES_SERIALIZED || game == EGame::GAME_GearsOfWar4 || game == EGame::GAME_DaysGone;
    header.names.reserve(static_cast<std::size_t>(summary.nameCount));
    for (std::int32_t i = 0; i < summary.nameCount && !reader.hasFailed(); i++) {
        bool wide = false;
        std::span<const std::byte> bytes = reader.readStringBytes(wide);
        std::string_view text = header.storage->copy(StringView(bytes, wide).toUtf8(*header.storage));
        if (nameReplacements != nullptr)
            if (auto found = nameReplacements->find(std::string(text)); found != nameReplacements->end())
                text = header.storage->copy(found->second);
        if (game == EGame::GAME_AvaGlobal)
            reader.skip(((bytes.size() / (wide ? 2 : 1)) ^ 7) & 0xF);
        if (game < EGame::GAME_UE4_0)
            reader.skip(header.fileVersion >= V3::Use64BitFlag ? sizeof(std::uint64_t) : sizeof(std::uint32_t));
        if (hashes)
            reader.skip(2 * sizeof(std::uint16_t));
        header.names.push_back(FName(text, hashName(text), 0));
    }
    return reader.getResult();
}

Result<std::vector<LegacyImport>> readImports(ByteReader& reader, const SummaryOffsets& summary, EGame game, const PackageHeader& header) {
    if (summary.importCount < 0 || summary.importOffset < 0)
        return fail(ErrorCode::InvalidData, "parseLegacyPackageHeader.imports");
    reader.seek(getTableOffset(summary, summary.importOffset));
    if (static_cast<std::size_t>(summary.importCount) > reader.getRemaining() / 28)
        return fail(ErrorCode::ReadPastEnd, "parseLegacyPackageHeader.importCount");
    bool filterEditorOnly = (summary.packageFlags & packageFilterEditorOnly) != 0;
    bool packageName = header.fileVersion >= V4::NON_OUTER_PACKAGE_IMPORT && (!filterEditorOnly || game >= EGame::GAME_UE5_8);
    std::vector<LegacyImport> imports(static_cast<std::size_t>(summary.importCount));
    for (LegacyImport& import : imports) {
        import.classPackage = readName(reader, header.names);
        import.className = readName(reader, header.names);
        import.outerIndex = reader.read<std::int32_t>();
        import.objectName = readName(reader, header.names);
        if (packageName)
            reader.skip(2 * sizeof(std::uint32_t));
        if (game == EGame::GAME_RacingMaster)
            reader.skip(1);
        if (header.fileVersion >= V5::OPTIONAL_RESOURCES)
            reader.skip(sizeof(std::int32_t));
    }
    if (reader.hasFailed())
        return std::unexpected(reader.getError());
    return imports;
}

Result<void> readExports(ByteReader& reader, const SummaryOffsets& summary, PackageHeader& header) {
    if (summary.exportCount < 0 || summary.exportOffset < 0)
        return fail(ErrorCode::InvalidData, "parseLegacyPackageHeader.exports");
    reader.seek(getTableOffset(summary, summary.exportOffset));
    if (static_cast<std::size_t>(summary.exportCount) > reader.getRemaining() / 40)
        return fail(ErrorCode::ReadPastEnd, "parseLegacyPackageHeader.exportCount");
    const FPackageFileVersion& version = header.fileVersion;
    header.exports.resize(static_cast<std::size_t>(summary.exportCount));
    for (PackageExport& entry : header.exports) {
        entry.classIndex = reader.read<std::int32_t>();
        entry.superIndex = reader.read<std::int32_t>();
        if (version >= V4::TemplateIndex_IN_COOKED_EXPORTS)
            entry.templateIndex = reader.read<std::int32_t>();
        entry.outerIndex = reader.read<std::int32_t>();
        entry.name = readName(reader, header.names);
        entry.objectFlags = reader.read<std::uint32_t>();
        std::int64_t serialSize = 0;
        std::int64_t serialOffset = 0;
        if (version < V4::e64BIT_EXPORTMAP_SERIALSIZES) {
            serialSize = reader.read<std::int32_t>();
            serialOffset = reader.read<std::int32_t>();
        } else {
            serialSize = reader.read<std::int64_t>();
            serialOffset = reader.read<std::int64_t>();
        }
        if (serialSize < 0 || serialOffset < 0)
            return fail(ErrorCode::InvalidData, "parseLegacyPackageHeader.serialRange");
        entry.serialSize = static_cast<std::uint64_t>(serialSize);
        entry.dataOffset = static_cast<std::uint64_t>(serialOffset);
        entry.cookedOffset = entry.dataOffset;
        reader.skip(3 * sizeof(std::int32_t));
        if (version < V5::REMOVE_OBJECT_EXPORT_PACKAGE_GUID)
            reader.skip(sizeof(FGuid));
        if (version >= V5::TRACK_OBJECT_EXPORT_IS_INHERITED)
            reader.skip(sizeof(std::int32_t));
        reader.skip(sizeof(std::uint32_t));
        if (version >= V4::LOAD_FOR_EDITOR_GAME)
            reader.skip(sizeof(std::int32_t));
        if (version >= V4::COOKED_ASSETS_IN_EDITOR_SUPPORT)
            reader.skip(sizeof(std::int32_t));
        if (version >= V5::OPTIONAL_RESOURCES)
            reader.skip(sizeof(std::int32_t));
        if (version >= V4::PRELOAD_DEPENDENCIES_IN_COOKED_EXPORTS)
            reader.skip(5 * sizeof(std::int32_t));
        if (!header.unversionedProperties && version >= V5::SCRIPT_SERIALIZATION_OFFSET)
            reader.skip(2 * sizeof(std::int64_t));
    }
    return reader.getResult();
}

struct CompressedChunk {
    std::int64_t uncompressedOffset = 0;
    std::int32_t uncompressedSize = 0;
    std::int64_t compressedOffset = 0;
    std::int32_t compressedSize = 0;
};

struct UE3Summary {
    SummaryOffsets offsets;
    std::int32_t licensee = 0;
    std::int32_t totalHeaderSize = 0;
    std::uint32_t compressionFlags = 0;
    std::vector<CompressedChunk> chunks;
};

//! Rocket League stores 64-bit offsets after licensee version 22.
bool hasRocketLeagueWideOffsets(EGame game, std::int32_t licensee) {
    return game == EGame::GAME_RocketLeague && licensee > 22;
}

std::vector<CompressedChunk> readCompressedChunks(ByteReader& reader, EGame game, std::int32_t licensee) {
    bool wide = hasRocketLeagueWideOffsets(game, licensee);
    bool padded = game == EGame::GAME_RocketLeague && licensee >= 33;
    std::uint32_t count = reader.readCount((wide ? 24 : 16) + (padded ? 12 : 0));
    std::vector<CompressedChunk> chunks(count);
    for (CompressedChunk& chunk : chunks) {
        chunk.uncompressedOffset = wide ? reader.read<std::int64_t>() : reader.read<std::int32_t>();
        chunk.uncompressedSize = reader.read<std::int32_t>();
        chunk.compressedOffset = wide ? reader.read<std::int64_t>() : reader.read<std::int32_t>();
        chunk.compressedSize = reader.read<std::int32_t>();
        if (padded)
            reader.skip(12);
    }
    return chunks;
}

Result<UE3Summary> readSummaryUE3(ByteReader& reader, EGame game, PackageHeader& header) {
    UE3Summary summary;
    SummaryOffsets& offsets = summary.offsets;
    std::uint32_t tag = reader.read<std::uint32_t>();
    if (tag == swappedPackageFileTag)
        return fail(ErrorCode::UnsupportedVersion, "parseUE3PackageHeader.bigEndian");
    if (tag != packageFileTag)
        return fail(ErrorCode::InvalidData, "parseUE3PackageHeader.tag");
    std::int32_t legacyFileVersion = reader.read<std::int32_t>();
    //! Mortal Royale stores the version in 16 bits and 4 more bytes after it.
    if (game == EGame::GAME_MortalRoyale) {
        legacyFileVersion = static_cast<std::int16_t>(legacyFileVersion);
        reader.skip(sizeof(std::int32_t));
    }
    if (legacyFileVersion < 0)
        return fail(ErrorCode::UnsupportedVersion, "parseUE3PackageHeader.legacyFileVersion");
    summary.licensee = legacyFileVersion >> 16;
    header.fileVersion = FPackageFileVersion{0, 0, legacyFileVersion & 0xFFFF};
    header.licenseeVersion = summary.licensee;
    header.unversioned = false;
    header.unversionedProperties = false;
    const FPackageFileVersion& version = header.fileVersion;
    if (version >= V3::MOVED_EXPORTIMPORTMAPS_ADDED_TOTALHEADERSIZE)
        summary.totalHeaderSize = reader.read<std::int32_t>();
    if (version >= V3::FOLDER_ADDED)
        skipString(reader);
    offsets.packageFlags = reader.read<std::uint32_t>();
    header.filterEditorOnly = (offsets.packageFlags & packageFilterEditorOnly) != 0;
    offsets.nameCount = reader.read<std::int32_t>();
    offsets.nameOffset = reader.read<std::int32_t>();
    offsets.exportCount = reader.read<std::int32_t>();
    offsets.exportOffset = reader.read<std::int32_t>();
    if (game == EGame::GAME_APBReloaded && summary.licensee > 29)
        reader.skip(sizeof(std::int32_t));
    if (game == EGame::GAME_APBReloaded && summary.licensee > 28)
        reader.skip(5 * sizeof(std::int32_t));
    offsets.importCount = reader.read<std::int32_t>();
    offsets.importOffset = reader.read<std::int32_t>();
    if (version < V3::DeprecatedHeritageTable) {
        reader.skip(2 * sizeof(std::int32_t));
        if (reader.hasFailed())
            return std::unexpected(reader.getError());
        return summary;
    }
    if (version >= V3::ADDED_LINKER_DEPENDENCIES)
        reader.skip(sizeof(std::int32_t));
    if (version >= V3::ADDED_CROSSLEVEL_REFERENCES)
        reader.skip(3 * sizeof(std::int32_t));
    if (version >= V3::ASSET_THUMBNAILS_IN_PACKAGES)
        reader.skip(sizeof(std::int32_t));
    reader.skip(sizeof(FGuid));
    std::size_t generationSize = (version > V3::LINKERFREE_PACKAGEMAP ? 3 : 2) * sizeof(std::int32_t);
    std::uint32_t generations = reader.readCount(generationSize);
    if (game == EGame::GAME_APBReloaded && summary.licensee > 32)
        reader.skip(sizeof(FGuid));
    reader.skip(generations * generationSize);
    if (version >= V3::PACKAGEFILESUMMARY_CHANGE)
        reader.skip(sizeof(std::int32_t));
    if (version >= V3::PACKAGEFILESUMMARY_CHANGE_COOK_VER_ADDED)
        reader.skip(sizeof(std::int32_t));
    if (version >= V3::ADDED_PACKAGE_COMPRESSION_SUPPORT) {
        summary.compressionFlags = reader.read<std::uint32_t>();
        if ((summary.compressionFlags & ~validCompressionFlags) != 0)
            return fail(ErrorCode::InvalidData, "parseUE3PackageHeader.compressionFlags");
        summary.chunks = readCompressedChunks(reader, game, summary.licensee);
    }
    if (version >= V3::AddedPackageSource)
        reader.skip(sizeof(std::int32_t));
    if (version >= V3::ADDITIONAL_COOK_PACKAGE_SUMMARY) {
        std::uint32_t additionalPackages = reader.readCount(sizeof(std::int32_t));
        for (std::uint32_t i = 0; i < additionalPackages && !reader.hasFailed(); i++)
            skipString(reader);
    }
    if (version >= V3::TEXTURE_PREALLOCATION) {
        std::uint32_t allocations = reader.readCount(6 * sizeof(std::int32_t));
        for (std::uint32_t i = 0; i < allocations && !reader.hasFailed(); i++) {
            reader.skip(5 * sizeof(std::int32_t));
            skipArray(reader, sizeof(std::int32_t));
        }
    }
    if (game == EGame::GAME_SuddenAttack2)
        reader.skip(2 * sizeof(std::int32_t));
    if (reader.hasFailed())
        return std::unexpected(reader.getError());
    return summary;
}

//! Rocket League encrypts the tables after the summary and moves the chunk table into them.
Result<void> decryptRocketLeague(ByteReader& reader, UE3Summary& summary, std::span<const std::byte> bytes, std::vector<std::byte>& body) {
    std::int32_t checksumSize = reader.read<std::int32_t>();
    std::int32_t chunkInfoOffset = reader.read<std::int32_t>();
    std::int32_t lastBlockSize = reader.read<std::int32_t>();
    if (reader.hasFailed())
        return std::unexpected(reader.getError());
    if (summary.compressionFlags == 0)
        return {};
    auto headerEnd = static_cast<std::int64_t>(reader.getPosition());
    std::int64_t checksumOffset = summary.totalHeaderSize - headerEnd - checksumSize;
    std::int64_t encryptedSize = summary.totalHeaderSize - lastBlockSize - headerEnd;
    if (summary.licensee >= 33)
        encryptedSize -= encryptedSize % 16;
    std::int64_t nameOffset = summary.offsets.nameOffset;
    if (nameOffset < 0 || encryptedSize < 0 || static_cast<std::uint64_t>(nameOffset + encryptedSize) > bytes.size())
        return fail(ErrorCode::InvalidData, "parseUE3PackageHeader.encryptedSize");
    body.assign(bytes.begin(), bytes.end());
    std::span<std::byte> encrypted = std::span<std::byte>(body).subspan(static_cast<std::size_t>(nameOffset), static_cast<std::size_t>(encryptedSize));
    Result<void> decrypted = decryptRocketLeaguePackage(encrypted, checksumOffset, lastBlockSize);
    if (!decrypted)
        return decrypted;
    ByteReader chunkReader{body};
    chunkReader.seek(static_cast<std::size_t>(nameOffset + chunkInfoOffset));
    summary.chunks = readCompressedChunks(chunkReader, EGame::GAME_RocketLeague, summary.licensee);
    return chunkReader.getResult();
}

Result<void> decompressChunks(const UE3Summary& summary, const Codecs& codecs, std::span<const std::byte> data, std::vector<std::byte>& body) {
    if ((summary.compressionFlags & compressCustom) != 0)
        return fail(ErrorCode::UnknownCompression, "parseUE3PackageHeader.custom");
    if ((summary.compressionFlags & (compressZlib | compressLzo)) == 0)
        return {};
    const Decompressor* decompressor = codecs.find(FName((summary.compressionFlags & compressZlib) != 0 ? "Zlib" : "LZO"));
    if (decompressor == nullptr)
        return fail(ErrorCode::UnknownCompression, "parseUE3PackageHeader.codec");
    std::uint64_t totalSize = data.size();
    for (const CompressedChunk& chunk : summary.chunks) {
        if (chunk.uncompressedOffset < 0 || chunk.uncompressedSize < 0 || chunk.compressedOffset < 0
            || static_cast<std::uint64_t>(chunk.compressedOffset) > data.size())
            return fail(ErrorCode::InvalidData, "parseUE3PackageHeader.chunk");
        totalSize =
            std::max<std::uint64_t>(totalSize, static_cast<std::uint64_t>(chunk.uncompressedOffset) + static_cast<std::uint64_t>(chunk.uncompressedSize));
    }
    std::vector<std::byte> buffer(totalSize);
    std::ranges::copy(data, buffer.begin());
    for (const CompressedChunk& chunk : summary.chunks) {
        std::span<std::byte> target =
            std::span<std::byte>(buffer).subspan(static_cast<std::size_t>(chunk.uncompressedOffset), static_cast<std::size_t>(chunk.uncompressedSize));
        Result<void> result = decompressLegacyBlocks(data.subspan(static_cast<std::size_t>(chunk.compressedOffset)), target, *decompressor);
        if (!result)
            return result;
    }
    body = std::move(buffer);
    return {};
}

Result<void> readExportsUE3(ByteReader& reader, const UE3Summary& summary, EGame game, PackageHeader& header) {
    const SummaryOffsets& offsets = summary.offsets;
    if (offsets.exportCount < 0 || offsets.exportOffset < 0)
        return fail(ErrorCode::InvalidData, "parseUE3PackageHeader.exports");
    reader.seek(static_cast<std::size_t>(offsets.exportOffset));
    if (static_cast<std::size_t>(offsets.exportCount) > reader.getRemaining() / 24)
        return fail(ErrorCode::ReadPastEnd, "parseUE3PackageHeader.exportCount");
    const FPackageFileVersion& version = header.fileVersion;
    header.exports.resize(static_cast<std::size_t>(offsets.exportCount));
    for (PackageExport& entry : header.exports) {
        entry.classIndex = reader.read<std::int32_t>();
        entry.superIndex = reader.read<std::int32_t>();
        if (version >= V3::Release50)
            entry.outerIndex = reader.read<std::int32_t>();
        entry.name = readName(reader, header.names);
        if (version >= V3::AddedArcheType)
            reader.skip(sizeof(std::int32_t));
        if (version >= V3::Use64BitFlag) {
            entry.legacyObjectFlags = reader.read<std::uint64_t>();
        } else {
            entry.objectFlags = reader.read<std::uint32_t>();
            entry.legacyObjectFlags = entry.objectFlags;
        }
        std::int32_t serialSize = reader.read<std::int32_t>();
        std::int64_t serialOffset = 0;
        if (hasRocketLeagueWideOffsets(game, summary.licensee))
            serialOffset = reader.read<std::int64_t>();
        else if (serialSize > 0 || version >= V3::MOVED_EXPORTIMPORTMAPS_ADDED_TOTALHEADERSIZE)
            serialOffset = reader.read<std::int32_t>();
        if (serialSize < 0 || serialOffset < 0)
            return fail(ErrorCode::InvalidData, "parseUE3PackageHeader.serialRange");
        entry.serialSize = static_cast<std::uint64_t>(serialSize);
        entry.dataOffset = static_cast<std::uint64_t>(serialOffset);
        entry.cookedOffset = entry.dataOffset;
        if (version >= V3::AddedComponentMapToExports && version < V3::REMOVED_COMPONENT_MAP)
            skipArray(reader, 2 * sizeof(std::uint32_t) + sizeof(std::int32_t));
        if (version >= V3::FOBJECTEXPORT_EXPORTFLAGS)
            reader.skip(sizeof(std::int32_t));
        if (version >= V3::LINKERFREE_PACKAGEMAP) {
            skipArray(reader, sizeof(std::int32_t));
            reader.skip(sizeof(FGuid));
            if (version >= V3::AddedPackageFlags)
                reader.skip(sizeof(std::uint32_t));
        }
    }
    return reader.getResult();
}

Result<void> readDataResources(ByteReader& reader, const SummaryOffsets& summary, PackageHeader& header) {
    if (summary.dataResourceOffset <= 0)
        return {};
    reader.seek(getTableOffset(summary, summary.dataResourceOffset));
    std::uint32_t version = reader.read<std::uint32_t>();
    bool hasCookedIndex = version >= dataResourceAddedCookedIndex;
    std::size_t entrySize = hasCookedIndex ? 45 : 44;
    std::uint32_t count = reader.readCount(entrySize);
    header.bulkDataMap.reserve(count);
    for (std::uint32_t i = 0; i < count && !reader.hasFailed(); i++) {
        FBulkDataMapEntry entry{};
        reader.skip(sizeof(std::uint32_t));
        std::uint8_t cookedIndex = hasCookedIndex ? reader.read<std::uint8_t>() : 0;
        entry.serialOffset = reader.read<std::int64_t>();
        entry.duplicateSerialOffset = reader.read<std::int64_t>();
        entry.serialSize = reader.read<std::int64_t>();
        reader.skip(sizeof(std::int64_t) + sizeof(std::int32_t));
        entry.flags = reader.read<std::uint32_t>();
        entry.pad = cookedIndex;
        header.bulkDataMap.push_back(entry);
    }
    return reader.getResult();
}

}

std::optional<std::string> getLegacyPackageName(std::string_view path) {
    std::size_t dot = path.rfind('.');
    if (dot == std::string_view::npos)
        return std::nullopt;
    std::string_view extension = path.substr(dot);
    if (extension != ".uasset" && extension != ".umap")
        return std::nullopt;
    std::size_t content = path.find("/Content/");
    if (content == std::string_view::npos)
        return std::nullopt;
    std::string_view root = path.substr(0, content);
    std::string_view mount = root.substr(root.rfind('/') == std::string_view::npos ? 0 : root.rfind('/') + 1);
    std::string_view rest = path.substr(content + 9, dot - content - 9);
    std::string name = "/";
    if (mount == "Engine")
        name += "Engine";
    else if (root.find("/Plugins/") != std::string_view::npos || root.starts_with("Plugins/"))
        name += mount;
    else
        name += "Game";
    name.push_back('/');
    name += rest;
    return name;
}

namespace {

struct UE3FileName {
    std::string_view stem;
    std::string extension;
};

std::optional<UE3FileName> splitUE3FileName(std::string_view path) {
    std::size_t slash = path.rfind('/');
    std::string_view fileName = slash == std::string_view::npos ? path : path.substr(slash + 1);
    std::size_t dot = fileName.rfind('.');
    if (dot == std::string_view::npos || dot == 0)
        return std::nullopt;
    std::string extension(fileName.substr(dot + 1));
    std::ranges::transform(extension, extension.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; });
    return UE3FileName{fileName.substr(0, dot), std::move(extension)};
}

}

std::optional<std::string> getUE3PackageName(std::string_view path) {
    static constexpr std::string_view extensions[] = {"upk", "xxx", "udk", "u",   "mbamap", "sword", "rbd", "aa3", "ut3",  "ut2", "utx",
                                                      "unr", "umx", "uax", "usx", "ukx",    "map",   "lm",  "s8m", "ccpk", "mo"};
    std::optional<UE3FileName> name = splitUE3FileName(path);
    if (!name || std::ranges::find(extensions, std::string_view(name->extension)) == std::end(extensions))
        return std::nullopt;
    return std::string(name->stem);
}

std::optional<std::string> getUE3TextureFileCacheName(std::string_view path) {
    std::optional<UE3FileName> name = splitUE3FileName(path);
    if (!name || name->extension != "tfc")
        return std::nullopt;
    return std::string(name->stem);
}

LegacyPackageFiles findLegacyPackageFiles(const FileSystem& fileSystem, FileEntry header, std::string_view headerPath) {
    LegacyPackageFiles files{header};
    std::string base(headerPath.substr(0, headerPath.rfind('.')));
    auto find = [&](std::string_view extension) { return fileSystem.findFile(base + std::string(extension)); };
    files.exports = find(".uexp");
    files.bulkData = find(".ubulk");
    files.optionalBulkData = find(".uptnl");
    files.memoryMappedBulkData = find(".m.ubulk");
    return files;
}

Result<LegacyPackageHeader> parseLegacyPackageHeader(std::span<const std::byte> bytes, std::string_view packageName, EGame game,
                                                     const std::unordered_map<std::string, std::string>* nameReplacements) {
    LegacyPackageHeader header;
    PackageHeader& common = header.common;
    ByteReader reader{bytes};
    Result<SummaryOffsets> summary = readSummary(reader, game, common);
    if (!summary)
        return std::unexpected(summary.error());
    common.name = FName(common.storage->copy(packageName));
    Result<void> names = readNames(reader, *summary, game, common, nameReplacements);
    if (!names)
        return std::unexpected(names.error());
    Result<std::vector<LegacyImport>> imports = readImports(reader, *summary, game, common);
    if (!imports)
        return std::unexpected(imports.error());
    header.imports = std::move(*imports);
    common.importCount = header.imports.size();
    Result<void> exports = readExports(reader, *summary, common);
    if (!exports)
        return std::unexpected(exports.error());
    Result<void> resources = readDataResources(reader, *summary, common);
    if (!resources)
        return std::unexpected(resources.error());
    return header;
}

Result<LegacyPackageHeader> parseUE3PackageHeader(std::span<const std::byte> bytes, std::string_view packageName, EGame game, const Codecs& codecs) {
    LegacyPackageHeader header;
    PackageHeader& common = header.common;
    ByteReader reader{bytes};
    Result<UE3Summary> summary = readSummaryUE3(reader, game, common);
    if (!summary)
        return std::unexpected(summary.error());
    common.name = FName(common.storage->copy(packageName));
    if (game == EGame::GAME_RocketLeague) {
        Result<void> decrypted = decryptRocketLeague(reader, *summary, bytes, header.body);
        if (!decrypted)
            return std::unexpected(decrypted.error());
    }
    std::vector<std::byte> decompressed;
    Result<void> decompressedResult = decompressChunks(*summary, codecs, header.body.empty() ? bytes : std::span<const std::byte>(header.body), decompressed);
    if (!decompressedResult)
        return std::unexpected(decompressedResult.error());
    if (!decompressed.empty())
        header.body = std::move(decompressed);
    ByteReader tables{header.body.empty() ? bytes : std::span<const std::byte>(header.body)};
    Result<void> names = readNames(tables, summary->offsets, game, common, nullptr);
    if (!names)
        return std::unexpected(names.error());
    Result<std::vector<LegacyImport>> imports = readImports(tables, summary->offsets, game, common);
    if (!imports)
        return std::unexpected(imports.error());
    header.imports = std::move(*imports);
    common.importCount = header.imports.size();
    Result<void> exports = readExportsUE3(tables, *summary, game, common);
    if (!exports)
        return std::unexpected(exports.error());
    return header;
}

std::string_view getAceCombat7FileName(std::string_view path) {
    std::string_view name = path.substr(0, path.rfind('.'));
    std::size_t slash = name.rfind('/');
    return slash == std::string_view::npos ? name : name.substr(slash + 1);
}

void decryptAceCombat7Header(std::span<std::byte> bytes, std::uint64_t offset, AceCombat7Stream stream, std::span<const std::byte> key) {
    constexpr std::uint64_t tagSize = sizeof(packageFileTag);
    for (std::uint64_t i = offset; i < tagSize && i - offset < bytes.size(); i++)
        bytes[i - offset] = static_cast<std::byte>(packageFileTag >> (i * 8));
    const std::uint64_t skip = offset < tagSize ? tagSize - offset : 0;
    if (skip < bytes.size())
        decryptAceCombat7(bytes.subspan(skip), stream, offset + skip - tagSize, key.first<aceCombat7KeySize>());
}

void decryptAceCombat7Exports(std::span<std::byte> bytes, std::uint64_t offset, std::uint64_t headerSize, std::uint64_t exportsSize, AceCombat7Stream stream,
                              std::span<const std::byte> key) {
    constexpr std::uint64_t tagSize = sizeof(packageFileTag);
    decryptAceCombat7(bytes, stream, headerSize - tagSize + offset, key.first<aceCombat7KeySize>());
    const std::uint64_t tagStart = exportsSize >= tagSize ? exportsSize - tagSize : 0;
    for (std::uint64_t i = std::max(offset, tagStart); i < offset + bytes.size(); i++)
        bytes[i - offset] = static_cast<std::byte>(packageFileTag >> ((i - tagStart) * 8));
}

LegacyPackage::LegacyPackage(const FileProvider& provider, LegacyPackageFiles files, std::uint64_t headerFileSize, LegacyPackageHeader header,
                             std::optional<AceCombat7Stream> aceCombat7)
    : Package(provider, std::move(header.common)), files(files), headerFileSize(headerFileSize), aceCombat7(aceCombat7), imports(std::move(header.imports)),
      body(std::move(header.body)), loaded(std::make_unique<std::atomic<const Package*>[]>(imports.size())) {}

LegacyPackage::~LegacyPackage() = default;

FName LegacyPackage::getImportName(std::size_t importIndex) const {
    return importIndex < imports.size() ? imports[importIndex].objectName : FName();
}

std::int32_t LegacyPackage::getImportOuterIndex(std::size_t importIndex) const {
    return importIndex < imports.size() ? imports[importIndex].outerIndex : 0;
}

FName LegacyPackage::getImportClassName(std::size_t importIndex) const {
    return importIndex < imports.size() ? imports[importIndex].className : FName();
}

std::optional<std::size_t> LegacyPackage::findTopImport(std::size_t importIndex) const {
    std::size_t current = importIndex;
    for (std::size_t depth = 0; depth < imports.size(); depth++) {
        std::int32_t outer = imports[current].outerIndex;
        if (outer == 0)
            return current;
        if (outer > 0)
            return std::nullopt;
        std::size_t next = static_cast<std::size_t>(-(static_cast<std::int64_t>(outer) + 1));
        if (next >= imports.size())
            return std::nullopt;
        current = next;
    }
    return std::nullopt;
}

bool LegacyPackage::isNativeImport(std::size_t topImport, std::size_t importIndex) const {
    if (imports[topImport].objectName.getText().starts_with("/Script/"))
        return true;
    if (getProvider().getGame() >= EGame::GAME_UE4_0)
        return false;
    //! UE3 script packages such as Engine hold the classes and their default objects; the native classes replace them.
    const LegacyImport& import = imports[importIndex];
    return import.className == FName("Class") || import.objectName.getText().starts_with("Default__");
}

Result<const Package*> LegacyPackage::loadImportedPackage(std::size_t topImport, std::stop_token stop) const {
    const Package* other = loaded[topImport].load(std::memory_order_acquire);
    if (other != nullptr)
        return other;
    Result<const Package*> result = getProvider().loadPackage(imports[topImport].objectName.toString(), stop);
    if (!result)
        return result;
    loaded[topImport].store(*result, std::memory_order_release);
    return *result;
}

std::string LegacyPackage::getImportPathBelow(std::size_t topImport, std::size_t importIndex) const {
    std::size_t chain[64];
    std::size_t depth = 0;
    for (std::size_t current = importIndex; current != topImport && depth < 64;) {
        chain[depth++] = current;
        current = static_cast<std::size_t>(-(static_cast<std::int64_t>(imports[current].outerIndex) + 1));
    }
    std::string path;
    for (std::size_t i = depth; i-- > 0;) {
        imports[chain[i]].objectName.appendTo(path);
        if (i > 0)
            path.push_back(i == depth - 1 ? ':' : '.');
    }
    return path;
}

ResolvedObject LegacyPackage::resolve(std::int32_t packageIndex, std::stop_token stop) const {
    if (packageIndex > 0) {
        if (static_cast<std::size_t>(packageIndex) > getExportCount())
            return {};
        return ResolvedObject::makeExport(this, static_cast<std::uint32_t>(packageIndex - 1));
    }
    if (packageIndex == 0)
        return {};
    std::size_t importIndex = static_cast<std::size_t>(-(static_cast<std::int64_t>(packageIndex) + 1));
    if (importIndex >= imports.size())
        return {};
    std::optional<std::size_t> top = findTopImport(importIndex);
    if (!top)
        return {};
    ResolvedObject import = ResolvedObject::makeImport(this, static_cast<std::uint32_t>(importIndex));
    if (isNativeImport(*top, importIndex) || *top == importIndex)
        return import;
    Result<const Package*> other = loadImportedPackage(*top, stop);
    if (!other)
        return other.error().code == ErrorCode::MissingPackage ? ResolvedObject::makeMissingImport(this, static_cast<std::uint32_t>(importIndex)) : import;
    std::int64_t exportIndex = (*other)->findExportByPath(getImportPathBelow(*top, importIndex));
    if (exportIndex < 0)
        return import;
    return ResolvedObject::makeExport(*other, static_cast<std::uint32_t>(exportIndex));
}

bool LegacyPackage::resolveLoads(std::int32_t packageIndex) const {
    if (packageIndex >= 0)
        return false;
    std::size_t importIndex = static_cast<std::size_t>(-(static_cast<std::int64_t>(packageIndex) + 1));
    if (importIndex >= imports.size())
        return false;
    std::optional<std::size_t> top = findTopImport(importIndex);
    if (!top || *top == importIndex || isNativeImport(*top, importIndex))
        return false;
    return loaded[*top].load(std::memory_order_acquire) == nullptr;
}

std::uint64_t LegacyPackage::getExportDataSize() const {
    if (!body.empty())
        return body.size();
    std::uint64_t size = headerFileSize;
    if (files.exports)
        size += getProvider().getFiles().getFileSize(*files.exports);
    return size;
}

Result<void> LegacyPackage::readExportData(std::uint64_t offset, std::span<std::byte> out, std::stop_token stop) const {
    std::uint64_t dataSize = getExportDataSize();
    if (offset > dataSize || out.size() > dataSize - offset)
        return fail(ErrorCode::InvalidData, "LegacyPackage.readExportData.range");
    if (!body.empty()) {
        std::copy_n(body.begin() + static_cast<std::ptrdiff_t>(offset), out.size(), out.begin());
        return {};
    }
    const FileSystem& fileSystem = getProvider().getFiles();
    if (offset < headerFileSize) {
        std::size_t inHeader = static_cast<std::size_t>(std::min<std::uint64_t>(out.size(), headerFileSize - offset));
        Result<void> read = fileSystem.readFile(files.header, offset, out.first(inHeader), stop);
        if (!read)
            return read;
        if (aceCombat7)
            decryptAceCombat7Header(out.first(inHeader), offset, *aceCombat7, getProvider().getGameData().aceCombat7Key);
        out = out.subspan(inHeader);
        offset = headerFileSize;
    }
    if (out.empty())
        return {};
    Result<void> read = fileSystem.readFile(*files.exports, offset - headerFileSize, out, stop);
    if (read && aceCombat7)
        decryptAceCombat7Exports(out, offset - headerFileSize, headerFileSize, fileSystem.getFileSize(*files.exports), *aceCombat7,
                                 getProvider().getGameData().aceCombat7Key);
    return read;
}

std::optional<FileEntry> LegacyPackage::findBulkData(EIoChunkType type, std::uint8_t cookedIndex) const {
    if (cookedIndex != 0)
        return std::nullopt;
    if (type == EIoChunkType::OptionalBulkData)
        return files.optionalBulkData;
    if (type == EIoChunkType::MemoryMappedBulkData)
        return files.memoryMappedBulkData;
    return files.bulkData;
}

std::optional<std::uint64_t> LegacyPackage::getBulkDataSize(EIoChunkType type, std::uint8_t cookedIndex) const {
    std::optional<FileEntry> file = findBulkData(type, cookedIndex);
    if (!file)
        return std::nullopt;
    return getProvider().getFiles().getFileSize(*file);
}

Result<void> LegacyPackage::readBulkData(EIoChunkType type, std::uint8_t cookedIndex, std::uint64_t offset, std::span<std::byte> out) const {
    std::optional<FileEntry> file = findBulkData(type, cookedIndex);
    if (!file)
        return fail(ErrorCode::MissingChunk, "LegacyPackage.readBulkData");
    std::uint64_t size = getProvider().getFiles().getFileSize(*file);
    if (offset > size || out.size() > size - offset)
        return fail(ErrorCode::InvalidData, "LegacyPackage.readBulkData.range");
    return getProvider().getFiles().readFile(*file, offset, out);
}

}
