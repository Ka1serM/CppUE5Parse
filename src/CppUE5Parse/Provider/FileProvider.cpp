#include "CppUE5Parse/Provider/FileProvider.h"

#include <mutex>
#include <optional>

#include <ankerl/unordered_dense.h>
#include <oneapi/tbb/collaborative_call_once.h>
#include <oneapi/tbb/concurrent_unordered_map.h>
#include <oneapi/tbb/task_arena.h>

#include "CppUE5Parse/Package/LegacyPackage.h"
#include "CppUE5Parse/Package/Package.h"
#include "CppUE5Parse/Package/ZenPackage.h"
#include "CppUE5Parse/Registry/AssetRegistry.h"

namespace ue5parse {

namespace {

struct PackageSlot {
    tbb::collaborative_once_flag once;
    Result<std::unique_ptr<Package>> result;
};

struct RegistrySlot {
    tbb::collaborative_once_flag once;
    Result<FAssetRegistryState> result;
};

std::string_view getPackageName(std::string_view path) {
    std::size_t slash = path.rfind('/');
    std::size_t dot = path.find('.', slash == std::string_view::npos ? 0 : slash);
    std::size_t colon = path.find(':', slash == std::string_view::npos ? 0 : slash);
    std::size_t end = dot < colon ? dot : colon;
    return end == std::string_view::npos ? path : path.substr(0, end);
}

bool isPackageFileName(std::string_view name) {
    return name.ends_with(".uasset") || name.ends_with(".umap");
}

struct IdHash {
    using is_avalanching = void;
    std::uint64_t operator()(std::uint64_t value) const noexcept { return value; }
};

bool hasIoStore(const FileSystem& files) {
    for (std::size_t i = 0; i < files.getArchiveCount(); i++)
        if (files.getArchive(i).ioStore != nullptr)
            return true;
    return false;
}

Result<std::vector<FBulkDataMapEntry>> readInlineBulkDataMap(const FileSystem& files, ChunkLocation location, std::uint64_t offset, std::uint64_t chunkSize) {
    std::int64_t mapSize = 0;
    if (offset > chunkSize || chunkSize - offset < sizeof(mapSize))
        return fail(ErrorCode::ReadPastEnd, "FileProvider.loadPackage.bulkDataMap", offset);
    Result<void> read = files.readChunk(location, offset, std::as_writable_bytes(std::span(&mapSize, 1)));
    if (!read)
        return std::unexpected(read.error());
    if (mapSize < 0 || static_cast<std::uint64_t>(mapSize) > chunkSize - offset - sizeof(mapSize) || mapSize % sizeof(FBulkDataMapEntry) != 0)
        return fail(ErrorCode::InvalidData, "FileProvider.loadPackage.bulkDataMap", offset);
    std::vector<FBulkDataMapEntry> map(static_cast<std::size_t>(mapSize) / sizeof(FBulkDataMapEntry));
    read = files.readChunk(location, offset + sizeof(mapSize), std::as_writable_bytes(std::span(map)));
    if (!read)
        return std::unexpected(read.error());
    return map;
}

}

struct FileProvider::Cache {
    tbb::concurrent_unordered_map<std::uint64_t, PackageSlot, IdHash> packages;
    tbb::collaborative_once_flag legacyOnce;
    std::vector<FileEntry> legacyFiles;
    std::vector<std::string> legacyNames;
    ankerl::unordered_dense::map<std::uint64_t, std::uint32_t, IdHash> legacyById;
    std::unique_ptr<PackageSlot[]> legacyPackages;
    ankerl::unordered_dense::map<std::uint64_t, FileEntry, IdHash> textureFileCaches;
    std::mutex registriesMutex;
    ankerl::unordered_dense::map<std::string, std::unique_ptr<RegistrySlot>> registries;
};

namespace {

constexpr int maxMountThreads = 4;

Result<MountedGame> mountArchives(MountOptions& options, std::stop_token stop) {
    std::unique_ptr<Codecs> codecs = options.codecs != nullptr ? std::move(options.codecs) : std::make_unique<Codecs>();
    Mappings mappings;
    if (options.mappings != nullptr) {
        Result<Mappings> parsed = readMappings(*options.mappings, *codecs);
        if (!parsed)
            return std::unexpected(parsed.error());
        mappings = std::move(*parsed);
    }
    if (!options.gameData.aceCombat7Key.empty() && options.gameData.aceCombat7Key.size() != aceCombat7KeySize)
        return fail(ErrorCode::InvalidData, "mount.aceCombat7Key");
    Result<ArchiveSet> set = readArchives(std::move(options.archives), std::move(options.decryptor), std::move(codecs), options.game, stop);
    if (!set)
        return std::unexpected(set.error());
    FileSystem files(std::move(*set));
    if (stop.stop_requested())
        return fail(ErrorCode::Cancelled, "mount");
    Result<ScriptObjects> scripts = hasIoStore(files) ? readScriptObjects(files, options.game, stop) : ScriptObjects();
    if (!scripts)
        return std::unexpected(scripts.error());
    Result<PackageStore> store = readPackageStore(files, options.game, stop);
    if (!store)
        return std::unexpected(store.error());
    return MountedGame{std::move(files), std::move(mappings), std::move(*scripts), std::move(*store), options.game, std::move(options.gameData)};
}

}

Result<MountedGame> mount(MountOptions options, std::stop_token stop) {
    return tbb::task_arena(maxMountThreads).execute([&] { return mountArchives(options, stop); });
}

FileProvider::FileProvider(MountedGame game) : game(std::move(game)), cache(std::make_unique<Cache>()) {}

FileProvider::~FileProvider() = default;

Result<const Package*> FileProvider::loadPackage(std::string_view path, std::stop_token stop) const {
    return loadPackage(FPackageId::fromName(getPackageName(path)), stop);
}

Result<const Package*> FileProvider::loadPackage(FPackageId id, std::stop_token stop) const {
    if (stop.stop_requested())
        return fail(ErrorCode::Cancelled, "FileProvider.loadPackage");
    std::optional<ChunkLocation> location = game.files.findChunk(FIoChunkId::create(id.value, 0, EIoChunkType::ExportBundleData, game.game));
    if (!location)
        return loadLegacyPackage(id, stop);
    std::optional<PackageStoreEntry> entry = game.packageStore.find(location->archive, id);
    if (!entry)
        return fail(ErrorCode::MissingPackage, "FileProvider.loadPackage.store");
    PackageSlot& slot = cache->packages[id.value];
    tbb::collaborative_call_once(slot.once, [&] { slot.result = readPackage(id, *location, *entry); });
    if (!slot.result)
        return std::unexpected(slot.result.error());
    return slot.result->get();
}

void FileProvider::indexLegacyPackages() const {
    tbb::collaborative_call_once(cache->legacyOnce, [&] {
        std::vector<char> buffer(4096);
        bool unreal3 = game.game < EGame::GAME_UE4_0;
        for (const FileEntry& file : game.files.getFiles()) {
            if (!unreal3 && !isPackageFileName(game.files.getFileName(file)))
                continue;
            std::optional<std::string> cacheName = unreal3 ? getUE3TextureFileCacheName(game.files.getFileName(file)) : std::nullopt;
            if (cacheName) {
                cache->textureFileCaches.try_emplace(FPackageId::fromName(*cacheName).value, file);
                continue;
            }
            std::optional<std::string> name =
                unreal3 ? getUE3PackageName(game.files.getFileName(file)) : getLegacyPackageName(game.files.writePath(file, buffer));
            if (!name)
                continue;
            auto [found, inserted] = cache->legacyById.try_emplace(FPackageId::fromName(*name).value, static_cast<std::uint32_t>(cache->legacyFiles.size()));
            if (!inserted)
                continue;
            cache->legacyFiles.push_back(file);
            cache->legacyNames.push_back(std::move(*name));
        }
        cache->legacyPackages = std::make_unique<PackageSlot[]>(cache->legacyFiles.size());
    });
}

std::optional<FileEntry> FileProvider::findTextureFileCache(std::string_view name) const {
    indexLegacyPackages();
    auto found = cache->textureFileCaches.find(FPackageId::fromName(name).value);
    if (found == cache->textureFileCaches.end())
        return std::nullopt;
    return found->second;
}

Result<const Package*> FileProvider::loadLegacyPackage(FPackageId id, std::stop_token stop) const {
    indexLegacyPackages();
    auto found = cache->legacyById.find(id.value);
    if (found == cache->legacyById.end())
        return fail(ErrorCode::MissingPackage, "FileProvider.loadPackage");
    PackageSlot& slot = cache->legacyPackages[found->second];
    tbb::collaborative_call_once(slot.once, [&] { slot.result = readLegacyPackage(found->second, stop); });
    if (!slot.result)
        return std::unexpected(slot.result.error());
    return slot.result->get();
}

Result<std::unique_ptr<Package>> FileProvider::readLegacyPackage(std::uint32_t index, std::stop_token stop) const {
    const FileEntry& file = cache->legacyFiles[index];
    std::uint64_t size = game.files.getFileSize(file);
    std::vector<std::byte> bytes(size);
    Result<void> read = game.files.readFile(file, 0, bytes, stop);
    if (!read)
        return std::unexpected(read.error());
    if (game.game < EGame::GAME_UE4_0) {
        Result<LegacyPackageHeader> header = parseUE3PackageHeader(bytes, cache->legacyNames[index], game.game, game.files.getCodecs());
        if (!header)
            return std::unexpected(header.error());
        return std::make_unique<LegacyPackage>(*this, LegacyPackageFiles{file}, size, std::move(*header));
    }
    std::vector<char> buffer(4096);
    const std::string_view path = game.files.writePath(file, buffer);
    std::optional<AceCombat7Stream> aceCombat7;
    if (game.game == EGame::GAME_AceCombat7 && !game.gameData.aceCombat7Key.empty()) {
        aceCombat7 = getAceCombat7Stream(getAceCombat7FileName(path));
        decryptAceCombat7Header(bytes, 0, *aceCombat7, game.gameData.aceCombat7Key);
    }
    const bool replacesNames = game.game == EGame::GAME_PlayerUnknownsBattlegrounds || game.game == EGame::GAME_PUBGNewState;
    const auto* names = replacesNames ? &game.gameData.playerUnknownsBattlegroundsNames : nullptr;
    Result<LegacyPackageHeader> header = parseLegacyPackageHeader(bytes, cache->legacyNames[index], game.game, names);
    if (!header)
        return std::unexpected(header.error());
    LegacyPackageFiles files = findLegacyPackageFiles(game.files, file, path);
    return std::make_unique<LegacyPackage>(*this, files, size, std::move(*header), aceCombat7);
}

Result<std::unique_ptr<Package>> FileProvider::readPackage(FPackageId id, ChunkLocation location, const PackageStoreEntry& entry) const {
    std::uint64_t size = game.files.getChunkSize(location);
    std::vector<std::byte> bytes(size < 65536 ? size : 65536);
    Result<void> read = game.files.readChunk(location, 0, bytes);
    if (!read)
        return std::unexpected(read.error());
    std::uint32_t headerSize = peekZenHeaderSize(bytes, game.game);
    if (headerSize == 0 || headerSize > size)
        return fail(ErrorCode::InvalidData, "FileProvider.loadPackage.headerSize");
    if (headerSize > bytes.size()) {
        bytes.resize(headerSize);
        read = game.files.readChunk(location, 0, bytes);
        if (!read)
            return std::unexpected(read.error());
    }
    bytes.resize(headerSize);
    Result<ZenPackageHeader> header = parseZenPackageHeader(bytes, game.game, entry, game.scriptObjects.getNames());
    if (!header)
        return std::unexpected(header.error());
    if (header->bulkDataMapOffset && size > headerSize) {
        Result<std::vector<FBulkDataMapEntry>> map = readInlineBulkDataMap(game.files, location, *header->bulkDataMapOffset, size);
        if (!map)
            return std::unexpected(map.error());
        header->common.bulkDataMap = std::move(*map);
    }
    return std::make_unique<ZenPackage>(*this, location, id, std::move(*header));
}

Result<std::vector<std::byte>> FileProvider::readPackageSibling(FName packageName, std::string_view extension) const {
    indexLegacyPackages();
    auto found = cache->legacyById.find(FPackageId::fromName(packageName.getText()).value);
    if (found == cache->legacyById.end())
        return fail(ErrorCode::MissingPackage, "FileProvider.readPackageSibling");
    std::vector<char> buffer(4096);
    std::string path(game.files.writePath(cache->legacyFiles[found->second], buffer));
    path.replace(path.rfind('.'), std::string::npos, extension);
    return readFile(path);
}

Result<std::vector<std::byte>> FileProvider::readFile(std::string_view path, std::stop_token stop) const {
    std::optional<FileEntry> file = game.files.findFile(path);
    if (!file)
        return fail(ErrorCode::MissingFile, "FileProvider.readFile");
    std::vector<std::byte> bytes(game.files.getFileSize(*file));
    Result<void> read = game.files.readFile(*file, 0, bytes, stop);
    if (!read)
        return std::unexpected(read.error());
    return bytes;
}

Result<const FAssetRegistryState*> FileProvider::getAssetRegistry(std::string_view path) const {
    RegistrySlot* slot = nullptr;
    {
        std::lock_guard lock(cache->registriesMutex);
        std::unique_ptr<RegistrySlot>& found = cache->registries[std::string(path)];
        if (found == nullptr)
            found = std::make_unique<RegistrySlot>();
        slot = found.get();
    }
    tbb::collaborative_call_once(slot->once, [&] {
        Result<std::vector<std::byte>> bytes = readFile(path);
        slot->result = bytes ? parseAssetRegistry(*bytes, getGame()) : std::unexpected(bytes.error());
    });
    if (!slot->result)
        return std::unexpected(slot->result.error());
    return &*slot->result;
}

}
