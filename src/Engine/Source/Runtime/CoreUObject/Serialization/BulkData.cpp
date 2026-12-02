#include "Engine/Source/Runtime/CoreUObject/Serialization/BulkData.h"

#include "CppUE5Parse/Compress/LegacyCompression.h"
#include "CppUE5Parse/Package/Package.h"
#include "CppUE5Parse/Provider/FileProvider.h"
#include "Engine/Source/Runtime/CoreUObject/CoreUObjectPrivate.h"
#include "Engine/Source/Runtime/CoreUObject/UObject/LinkerLoad.h"

namespace ue5parse::runtime {

namespace {

EIoChunkType GetPayloadChunkType(uint32 Flags) {
    if ((Flags & BULKDATA_OptionalPayload) != 0)
        return EIoChunkType::OptionalBulkData;
    if ((Flags & BULKDATA_MemoryMappedPayload) != 0)
        return EIoChunkType::MemoryMappedBulkData;
    return EIoChunkType::BulkData;
}

//! UE3 bulk data flags: 0x1 stores the payload in a texture file cache, 0x2 and 0x10 compress it with Zlib and LZO.
constexpr uint32 LegacyStoreInSeparateFile = BULKDATA_PayloadAtEndOfFile;
constexpr uint32 LegacyCompressedZlib = BULKDATA_SerializeCompressedZLIB;
constexpr uint32 LegacyCompressedLzo = BULKDATA_CompressedLZO;
//! APB Reloaded marks a payload at OffsetInFile with 0x100.
constexpr uint32 APBInlinePayload = 0x100;

}

void FByteBulkData::SerializeLegacy(FArchive& Ar) {
    const EGame Game = Ar.GetGame();
    Ar << BulkDataFlags;
    if (Game == EGame::GAME_APBReloaded && (BulkDataFlags & APBInlinePayload) != 0)
        BulkDataFlags = (BulkDataFlags & ~APBInlinePayload) | BULKDATA_ForceInlinePayload;
    int32 ElementCount = 0;
    uint32 Size = 0;
    Ar << ElementCount << Size;
    SizeOnDisk = Size;
    UncompressedSize = ElementCount;
    //! Rocket League stores a 64-bit offset only for a payload in a texture file cache.
    if (Game == EGame::GAME_RocketLeague && Linker->GetPackage().getLicenseeVersion() > 22) {
        if ((BulkDataFlags & LegacyStoreInSeparateFile) != 0)
            Ar << OffsetInFile;
        else
            OffsetInFile = Ar.GetExportChunkPosition();
    } else {
        int32 Offset = 0;
        Ar << Offset;
        OffsetInFile = Offset;
    }
    if (Game == EGame::GAME_LetItDie)
        Ar.SkipBytes(8);
    if (SizeOnDisk == 0 || (BulkDataFlags & BULKDATA_Unused) != 0 || (BulkDataFlags & LegacyStoreInSeparateFile) != 0)
        return;
    if ((BulkDataFlags & BULKDATA_ForceInlinePayload) != 0) {
        InlineChunkOffset = OffsetInFile;
        return;
    }
    if (SizeOnDisk > Ar.GetRemaining()) {
        Ar.SetError(ErrorCode::InvalidData, "FByteBulkData.Legacy.Inline");
        return;
    }
    InlineChunkOffset = Ar.GetExportChunkPosition();
    Ar.SkipBytes(SizeOnDisk);
}

bool FByteBulkData::IsLegacy() const {
    return Linker != nullptr && Linker->GetPackage().getProvider().getGame() < EGame::GAME_UE4_0;
}

bool FByteBulkData::IsLegacyCompressed() const {
    return IsLegacy() && (BulkDataFlags & (LegacyCompressedZlib | LegacyCompressedLzo)) != 0;
}

Result<void> FByteBulkData::ReadLegacyInto(std::span<std::byte> Output) const {
    const ue5parse::Package& Package = Linker->GetPackage();
    const ue5parse::FileProvider& Provider = Package.getProvider();
    const bool bCompressed = IsLegacyCompressed();
    std::vector<std::byte> Compressed(bCompressed ? static_cast<std::size_t>(SizeOnDisk) : 0);
    const std::span<std::byte> Stored = bCompressed ? std::span<std::byte>(Compressed) : Output;
    if ((BulkDataFlags & LegacyStoreInSeparateFile) != 0) {
        const std::optional<ue5parse::FileEntry> Cache =
            TextureFileCacheName.isNone() ? std::nullopt : Provider.findTextureFileCache(TextureFileCacheName.getText());
        if (!Cache)
            return fail(ErrorCode::MissingChunk, "FByteBulkData.Legacy.TextureFileCache");
        FLoaderUnlock Unlock;
        Result<void> Read = Provider.getFiles().readFile(*Cache, static_cast<uint64>(OffsetInFile), Stored);
        if (!Read)
            return Read;
    } else {
        if (InlineChunkOffset < 0)
            return fail(ErrorCode::MissingChunk, "FByteBulkData.Legacy.Payload");
        FLoaderUnlock Unlock;
        Result<void> Read = Package.readExportData(static_cast<uint64>(InlineChunkOffset), Stored);
        if (!Read)
            return Read;
    }
    if (!bCompressed)
        return {};
    const ue5parse::Decompressor* Decompressor =
        Provider.getFiles().getCodecs().find(FName((BulkDataFlags & LegacyCompressedZlib) != 0 ? "Zlib" : "LZO"));
    if (Decompressor == nullptr)
        return fail(ErrorCode::UnknownCompression, "FByteBulkData.Legacy.Codec");
    return ue5parse::decompressLegacyBlocks(Compressed, Output, *Decompressor);
}

void FByteBulkData::Serialize(FArchive& Ar) {
    Linker = Ar.GetLinker();
    if (Linker == nullptr) {
        Ar.SetError(ErrorCode::InvalidData, "FByteBulkData.Linker");
        return;
    }
    if (Ar.GetGame() < EGame::GAME_UE4_0) {
        SerializeLegacy(Ar);
        return;
    }
    std::span<const FBulkDataMapEntry> Map = Linker->GetPackage().getBulkDataMap();
    bool bFromMap = false;
    if (!Map.empty()) {
        int64 At = Ar.Tell();
        int32 Index = 0;
        Ar << Index;
        if (Index >= 0 && static_cast<std::size_t>(Index) < Map.size()) {
            const FBulkDataMapEntry& Entry = Map[static_cast<std::size_t>(Index)];
            BulkDataFlags = Entry.flags;
            SizeOnDisk = static_cast<int64>(Entry.serialSize);
            OffsetInFile = static_cast<int64>(Entry.serialOffset);
            CookedIndex = static_cast<uint8>(Entry.pad & 0xFF);
            bFromMap = true;
        } else {
            Ar.Seek(At);
        }
    }
    if (!bFromMap) {
        Ar << BulkDataFlags;
        const bool bSize64 = (BulkDataFlags & BULKDATA_Size64Bit) != 0;
        if (bSize64) {
            int64 ElementCount = 0;
            Ar << ElementCount << SizeOnDisk;
        } else {
            int32 ElementCount = 0;
            uint32 Size = 0;
            Ar << ElementCount << Size;
            SizeOnDisk = Size;
        }
        Ar << OffsetInFile;
        if ((BulkDataFlags & BULKDATA_BadDataVersion) != 0) {
            Ar.SkipBytes(2);
            BulkDataFlags &= ~static_cast<uint32>(BULKDATA_BadDataVersion);
        }
        if ((BulkDataFlags & BULKDATA_DuplicateNonOptionalPayload) != 0)
            Ar.SkipBytes(4 + (bSize64 ? 8 : 4) + 8);
    }
    if (SizeOnDisk == 0 || (BulkDataFlags & BULKDATA_Unused) != 0)
        return;
    if ((BulkDataFlags & BULKDATA_ForceInlinePayload) != 0 || BulkDataFlags == BULKDATA_LazyLoadable || BulkDataFlags == 0) {
        if (SizeOnDisk < 0 || SizeOnDisk > Ar.GetRemaining()) {
            Ar.SetError(ErrorCode::InvalidData, "FByteBulkData.Inline");
            return;
        }
        InlineChunkOffset = Ar.GetExportChunkPosition();
        if (InlineChunkOffset < 0) {
            Ar.SetError(ErrorCode::InvalidData, "FByteBulkData.InlineOutsideExport");
            return;
        }
        Ar.SkipBytes(SizeOnDisk);
    }
}

bool FByteBulkData::IsAvailable() const {
    if (Linker == nullptr || SizeOnDisk <= 0 || (BulkDataFlags & BULKDATA_Unused) != 0)
        return false;
    if (InlineChunkOffset >= 0)
        return true;
    const ue5parse::Package& Package = Linker->GetPackage();
    if (IsLegacy())
        return (BulkDataFlags & LegacyStoreInSeparateFile) != 0 && !TextureFileCacheName.isNone()
               && Package.getProvider().findTextureFileCache(TextureFileCacheName.getText()).has_value();
    if ((BulkDataFlags & (BULKDATA_PayloadInSeperateFile | BULKDATA_OptionalPayload)) == 0)
        return GetEndOfFileOffset() + static_cast<uint64>(SizeOnDisk) <= Package.getExportDataSize();
    return Package.getBulkDataSize(GetPayloadChunkType(BulkDataFlags), CookedIndex).has_value();
}

int64 FByteBulkData::GetOffsetFixUp() const {
    return (BulkDataFlags & BULKDATA_NoOffsetFixUp) != 0 ? 0 : Linker->GetPackage().getBulkDataStartOffset();
}

uint64 FByteBulkData::GetEndOfFileOffset() const {
    const int64 Offset = OffsetInFile + GetOffsetFixUp();
    return Offset < 0 ? UINT64_MAX / 2 : static_cast<uint64>(Offset);
}

std::size_t FByteBulkData::GetPayloadSize() const {
    if (Linker == nullptr || SizeOnDisk <= 0 || (BulkDataFlags & BULKDATA_Unused) != 0)
        return 0;
    if (IsLegacyCompressed())
        return UncompressedSize > 0 ? static_cast<std::size_t>(UncompressedSize) : 0;
    return static_cast<std::size_t>(SizeOnDisk);
}

Result<std::vector<std::byte>> FByteBulkData::Read() const {
    std::vector<std::byte> Out(GetPayloadSize());
    Result<void> Done = ReadInto(Out);
    if (!Done)
        return std::unexpected(Done.error());
    return Out;
}

Result<void> FByteBulkData::ReadInto(std::span<std::byte> Output) const {
    if (Output.size() != GetPayloadSize())
        return fail(ErrorCode::InvalidData, "FByteBulkData.ReadInto.Size");
    if (Output.empty())
        return {};
    if (IsLegacy())
        return ReadLegacyInto(Output);
    const ue5parse::Package& Package = Linker->GetPackage();
    if ((BulkDataFlags & (BULKDATA_SerializeCompressedZLIB | BULKDATA_CompressedLZO)) != 0)
        return fail(ErrorCode::UnknownCompression, "FByteBulkData.Compressed");
    if (InlineChunkOffset >= 0) {
        FLoaderUnlock Unlock;
        return Package.readExportData(static_cast<uint64>(InlineChunkOffset), Output);
    }
    if ((BulkDataFlags & (BULKDATA_PayloadInSeperateFile | BULKDATA_OptionalPayload)) == 0) {
        FLoaderUnlock Unlock;
        return Package.readExportData(GetEndOfFileOffset(), Output);
    }
    const EIoChunkType Type = GetPayloadChunkType(BulkDataFlags);
    std::optional<uint64> ChunkSize = Package.getBulkDataSize(Type, CookedIndex);
    if (!ChunkSize)
        return fail(ErrorCode::MissingChunk, "FByteBulkData.Read");
    uint64 Offset = *ChunkSize == static_cast<uint64>(SizeOnDisk) ? 0 : static_cast<uint64>(OffsetInFile + GetOffsetFixUp());
    if (Offset > *ChunkSize || static_cast<uint64>(SizeOnDisk) > *ChunkSize - Offset)
        return fail(ErrorCode::InvalidData, "FByteBulkData.Range");
    FLoaderUnlock Unlock;
    return Package.readBulkData(Type, CookedIndex, Offset, Output);
}

void FFormatContainer::Serialize(FArchive& Ar) {
    int32 NumFormats = 0;
    Ar << NumFormats;
    for (int32 Index = 0; Index < NumFormats && !Ar.IsError(); Index++) {
        FName Name;
        Ar << Name;
        GetFormat(Name).Serialize(Ar);
    }
}

}
