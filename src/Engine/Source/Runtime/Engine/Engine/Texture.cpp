#include "Engine/Source/Runtime/Engine/Engine/Texture.h"

#include <bit>

#include "Engine/Source/Runtime/Engine/Engine/LightMapTexture2D.h"
#include "Engine/Source/Runtime/Engine/Engine/Texture2D.h"
#include "Engine/Source/Runtime/Engine/Engine/TextureCube.h"
#include "Engine/Source/Runtime/CoreUObject/UObject/UnknownProperties.h"
#include "Engine/Source/Runtime/CoreUObject/UObject/UnrealType.h"
#include "Engine/Source/Runtime/Engine/EngineUtils.h"

namespace ue5parse::runtime {

namespace {

bool IsUE5EarlyAccess(EGame Game) {
    return Game == EGame::GAME_UE5_EA_Legacy || Game == EGame::GAME_UE5_EA || Game == EGame::GAME_TheMatrixAwakens;
}

//! The UE5 early access builds still serialize textures with the UE4 layout.
bool IsUE4(const FArchive& Ar) {
    return Ar.GetGame() < EGame::GAME_UE5_0 || IsUE5EarlyAccess(Ar.GetGame());
}

//! Wuthering Waves stores the skip offset relative to itself like UE5.
bool HasRelativeSkipOffset(const FArchive& Ar) {
    return !IsUE4(Ar) || Ar.GetGame() == EGame::GAME_WutheringWaves;
}

//! Wuthering Waves only writes bSerializeMipData when the platform data does not start right away.
bool ReadWutheringWavesSerializeMipData(FArchive& Ar) {
    const int64 Start = Ar.Tell();
    int32 NameIndex = 0;
    int32 NameNumber = 0;
    int32 SkipOffset = 0;
    Ar << NameIndex << NameNumber << SkipOffset;
    Ar.Seek(Start);
    if (NameIndex > 0 && NameNumber == 0 && SkipOffset > 0)
        return true;
    bool bSerializeMipData = false;
    Ar << bSerializeMipData;
    return bSerializeMipData;
}

bool IsUE3(const FArchive& Ar) {
    return Ar.GetGame() < EGame::GAME_UE4_0;
}

EPixelFormat GetPixelFormatByName(FName Name) {
    //! UE3 names the BGRA byte order of Direct3D A8R8G8B8.
    if (Name == FName("PF_A8R8G8B8"))
        return EPixelFormat::PF_B8G8R8A8;
    const int64 Value = UTexture::GetPixelFormatEnum()->GetValueByName(Name);
    return Value == INDEX_NONE ? EPixelFormat::PF_Unknown : static_cast<EPixelFormat>(Value);
}

//! A UE3 byte property stores the value of EPixelFormat without its name before version 633; the first values match.
EPixelFormat GetLegacyPixelFormat(uint8 Value) {
    if (Value == 2)
        return EPixelFormat::PF_B8G8R8A8;
    return Value <= static_cast<uint8>(EPixelFormat::PF_ShadowDepth) ? static_cast<EPixelFormat>(Value) : EPixelFormat::PF_Unknown;
}

EPixelFormat GetLoadedPixelFormat(FArchive& Ar, const UObject* Object) {
    const FLoadedPropertyValue Found = FindLoadedPropertyValue(Ar, Object->GetClass(), Object, FName("Format"));
    if (const FNameProperty* Name = CastField<FNameProperty>(Found.Property))
        return GetPixelFormatByName(Name->GetPropertyValue(Found.Value));
    if (const FByteProperty* Byte = CastField<FByteProperty>(Found.Property))
        return GetLegacyPixelFormat(Byte->GetPropertyValue(Found.Value));
    return EPixelFormat::PF_Unknown;
}

void SkipLegacyMips(FArchive& Ar) {
    const int32 NumMips = Ar.ReadCount(12);
    for (int32 MipIndex = 0; MipIndex < NumMips && !Ar.IsError(); MipIndex++)
        FTexture2DMipMap().SerializeLegacy(Ar, FName());
}

}

void FTexture2DMipMap::SerializeLegacy(FArchive& Ar, FName TextureFileCacheName) {
    BulkData.Serialize(Ar);
    BulkData.SetTextureFileCache(TextureFileCacheName);
    Ar << SizeX << SizeY;
}

void FTexture2DMipMap::Serialize(FArchive& Ar, bool bSerializeMipData) {
    if (IsUE4(Ar)) {
        bool bCooked = false;
        Ar << bCooked;
    }
    if (bSerializeMipData)
        BulkData.Serialize(Ar);
    if (Ar.GetGame() == EGame::GAME_Borderlands3) {
        uint16 X = 0, Y = 0, Z = 0;
        Ar << X << Y << Z;
        SizeX = X;
        SizeY = Y;
        SizeZ = Z;
        return;
    }
    Ar << SizeX << SizeY;
    if (Ar.GetGame() >= EGame::GAME_UE4_20)
        Ar << SizeZ;
    //! World of Jade Dynasty masks SizeX and stores SizeZ big endian.
    if (Ar.GetGame() == EGame::GAME_WorldofJadeDynasty) {
        SizeX = static_cast<int32>(static_cast<uint32>(SizeX) ^ 0xA537EA93);
        SizeZ = static_cast<int32>(std::byteswap(static_cast<uint32>(SizeZ)));
    }
}

void FTextureCpuImage::Serialize(FArchive& Ar) {
    int64 NumBytes = 0;
    Ar << SizeX << SizeY << NumSlices << Format << GammaSpace << NumBytes;
    if (Ar.IsError())
        return;
    if (NumBytes < 0 || NumBytes > Ar.GetRemaining() || static_cast<uint64>(NumBytes) > RawData.max_size()) {
        Ar.SetError(ErrorCode::InvalidData, "FTextureCpuImage.RawData");
        return;
    }
    RawData.resize(static_cast<size_t>(NumBytes));
    if (NumBytes > 0)
        Ar.Serialize(RawData.data(), NumBytes);
}

void FTexturePlatformData::SerializeMips(FArchive& Ar, bool bSerializeMipData) {
    const EGame Game = Ar.GetGame();
    int32 FirstMipToSerialize = 0;
    Ar << FirstMipToSerialize;
    int32 NumMips = Ar.ReadCount(12);
    //! Final Fantasy VII Remake adds a copy of the first mip.
    if (Game == EGame::GAME_FinalFantasy7Remake) {
        FTexture2DMipMap FirstMip;
        FirstMip.Serialize(Ar, bSerializeMipData);
        Ar.SkipBytes(8);
    }
    if (Game == EGame::GAME_DaysGone)
        Ar.SkipBytes(8);
    Mips.Empty(NumMips);
    for (int32 MipIndex = 0; MipIndex < NumMips && !Ar.IsError(); MipIndex++)
        Mips[Mips.AddDefaulted()].Serialize(Ar, bSerializeMipData);
}

void FTexturePlatformData::SerializeCooked(FArchive& Ar, bool bSerializeMipData) {
    const EGame Game = Ar.GetGame();
    if (!IsUE4(Ar)) {
        uint8 bUsingDerivedData = 0;
        Ar << bUsingDerivedData;
        if (bUsingDerivedData != 0 && Game != EGame::GAME_InfinityNikki) {
            Ar.SetError(ErrorCode::UnsupportedVersion, "FTexturePlatformData.DerivedData");
            return;
        }
        Ar.SkipBytes(15);
    }
    if (Game == EGame::GAME_InfinityNikki)
        Ar.SkipBytes(4);
    if (Game == EGame::GAME_PlayerUnknownsBattlegrounds) {
        int16 X = 0, Y = 0;
        uint8 Packed[3] = {};
        Ar << X << Y << Packed[0] << Packed[1] << Packed[2];
        SizeX = X;
        SizeY = Y;
        PackedData = static_cast<uint32>(Packed[0] | (Packed[1] << 8) | (Packed[2] << 16));
    } else {
        Ar << SizeX << SizeY << PackedData;
    }
    FName PixelFormatName;
    if (Game == EGame::GAME_GearsOfWar4) {
        Ar << PixelFormatName;
    } else {
        FString PixelFormatString;
        Ar << PixelFormatString;
        PixelFormatName = FName(PixelFormatString.ToUtf8());
    }
    PixelFormat = GetPixelFormatByName(PixelFormatName);
    if (Game == EGame::GAME_DragonQuestXI)
        Ar.SkipBytes(4);
    if (Game == EGame::GAME_FinalFantasy7Remake && (PackedData & 0xFFFF) == 16384)
        Ar.SkipBytes(3 * 4);
    if (Game == EGame::GAME_DeadIsland2) {
        if ((PackedData & (1u << 28)) != 0) {
            Ar.SkipBytes(2 * 4);
        } else if ((PackedData & (1u << 29)) != 0) {
            SerializeMips(Ar, bSerializeMipData);
            Ar << bIsVirtual;
            if (Mips.Num() > 0) {
                SizeX = Mips[0].SizeX;
                SizeY = Mips[0].SizeY;
            }
            return;
        }
    }
    if (Game == EGame::GAME_MonsterHunterOutlanders)
        Ar.SkipBytes(8);
    if (GetHasOptData() && (Ar.GetGame() < EGame::GAME_UE5_6 || bSerializeMipData)) {
        if (Game == EGame::GAME_MidnightSuns)
            Ar.SkipBytes(4);
        if (Game == EGame::GAME_Psychonauts2)
            Ar.SkipBytes(24);
        Ar << ExtData << NumMipsInTail;
    }
    if (Ar.GetGame() >= EGame::GAME_UE5_4 && (PackedData & (1u << 29)) != 0) {
        CPUCopy.Serialize(Ar);
        if (Ar.IsError())
            return;
    }
    SerializeMips(Ar, bSerializeMipData);
    if (Ar.GetGame() >= EGame::GAME_UE4_23)
        Ar << bIsVirtual;
    if (bIsVirtual)
        VTData.Serialize(Ar);
    if (Game == EGame::GAME_AssaultFireFuture) {
        bool bHasGameData = false;
        Ar << bHasGameData;
        if (bHasGameData)
            Ar.SkipBytes(112);
    }
    if (Mips.Num() > 0) {
        SizeX = Mips[0].SizeX;
        SizeY = Mips[0].SizeY;
    }
}

UEnum* UTexture::GetPixelFormatEnum() {
    static constinit std::atomic<UEnum*> Cache = nullptr;
    UEnum* Enum = Cache.load(std::memory_order_acquire);
    return Enum ? Enum : FindNativeEnum(Cache, "EPixelFormat");
}

void UTexture::Serialize(FArchive& Ar) {
    if (Ar.GetGame() == EGame::GAME_WorldofJadeDynasty || Ar.GetGame() == EGame::GAME_RocoKingdomWorld)
        Ar.SkipBytes(16);
    Super::Serialize(Ar);
    if (IsUE3(Ar)) {
        FByteBulkData SourceArt;
        SourceArt.Serialize(Ar);
        return;
    }
    FStripDataFlags StripFlags(Ar);
    if (!StripFlags.IsEditorDataStripped())
        Ar.SetError(ErrorCode::UnsupportedVersion, "UTexture.EditorData");
}

void UTexture::SerializeLegacyPlatformData(FArchive& Ar) {
    PlatformData.SizeX = GetLoadedIntPropertyValue(Ar, this, FName("SizeX"));
    PlatformData.SizeY = GetLoadedIntPropertyValue(Ar, this, FName("SizeY"));
    PlatformData.PixelFormat = GetLoadedPixelFormat(Ar, this);
    if (Ar.UEVer() < EUnrealEngineObjectUE3Version::RENDERING_REFACTOR) {
        int32 Format = 0;
        Ar << PlatformData.SizeX << PlatformData.SizeY << Format;
        PlatformData.PixelFormat = GetLegacyPixelFormat(static_cast<uint8>(Format));
    }
    PlatformData.PackedData = 1;
    const FName TextureFileCacheName = GetLoadedNamePropertyValue(Ar, this, FName("TextureFileCacheName"));
    const int32 NumMips = Ar.ReadCount(12);
    PlatformData.Mips.Empty(NumMips);
    for (int32 MipIndex = 0; MipIndex < NumMips && !Ar.IsError(); MipIndex++)
        PlatformData.Mips[PlatformData.Mips.AddDefaulted()].SerializeLegacy(Ar, TextureFileCacheName);
    if (Ar.UEVer() >= EUnrealEngineObjectUE3Version::ADDED_TEXTURE_FILECACHE_GUIDS)
        Ar.SkipBytes(sizeof(FGuid));
    if (Ar.UEVer() >= EUnrealEngineObjectUE3Version::ADDED_CACHED_IPHONE_DATA)
        SkipLegacyMips(Ar);
    if (Ar.UEVer() >= EUnrealEngineObjectUE3Version::VERSION_NUMBER_FIX_FOR_FLASH_TEXTURES) {
        Ar.SkipBytes(sizeof(int32));
        SkipLegacyMips(Ar);
        FByteBulkData CachedFlashMips;
        CachedFlashMips.Serialize(Ar);
    }
    if (Ar.UEVer() >= EUnrealEngineObjectUE3Version::ANDROID_ETC_SEPARATED)
        SkipLegacyMips(Ar);
}

void UTexture::SerializeCookedPlatformData(FArchive& Ar, bool bSerializeMipData) {
    if (IsTemplate())
        return;
    if (Ar.GetGame() == EGame::GAME_WutheringWaves)
        bSerializeMipData = ReadWutheringWavesSerializeMipData(Ar);
    bool bFound = false;
    FName PixelFormatName;
    Ar << PixelFormatName;
    while (!Ar.IsError() && !PixelFormatName.isNone()) {
        const int64 SkipOffsetPosition = Ar.Tell();
        int64 SkipOffset = 0;
        if (Ar.GetGame() >= EGame::GAME_UE4_20) {
            Ar << SkipOffset;
        } else {
            int32 SkipOffset32 = 0;
            Ar << SkipOffset32;
            SkipOffset = SkipOffset32;
        }
        //! UE4 stores the absolute position in the package file, UE5 the distance from the offset itself.
        const int64 Next = HasRelativeSkipOffset(Ar) ? SkipOffsetPosition + SkipOffset : SkipOffset - (Ar.GetCookedPosition() - Ar.Tell());
        if (Next < SkipOffsetPosition || Next > Ar.TotalSize()) {
            Ar.SetError(ErrorCode::InvalidData, "UTexture.PlatformData.Skip");
            return;
        }
        if (!bFound) {
            PlatformData.SerializeCooked(Ar, bSerializeMipData);
            if (Ar.IsError())
                return;
            bFound = true;
        }
        Ar.Seek(Next);
        Ar << PixelFormatName;
    }
}

int32 UTexture::GetFirstMipIndex() const {
    for (int32 i = 0; i < PlatformData.Mips.Num(); i++)
        if (PlatformData.Mips[i].BulkData.IsAvailable())
            return i;
    return INDEX_NONE;
}

void UTexture2D::Serialize(FArchive& Ar) {
    if (Ar.GetGame() == EGame::GAME_WorldofJadeDynasty)
        Ar.SkipBytes(12);
    Super::Serialize(Ar);
    if (Ar.IsError())
        return;
    if (IsUE3(Ar)) {
        SerializeLegacyPlatformData(Ar);
        return;
    }
    FStripDataFlags StripFlags(Ar);
    bool bCooked = false;
    Ar << bCooked;
    if (!bCooked)
        return;
    bool bSerializeMipData = true;
    if (Ar.GetGame() >= EGame::GAME_UE5_3 || Ar.GetGame() == EGame::GAME_TheFirstDescendant)
        Ar << bSerializeMipData;
    SerializeCookedPlatformData(Ar, bSerializeMipData);
}

void UTextureCube::Serialize(FArchive& Ar) {
    Super::Serialize(Ar);
    if (Ar.IsError())
        return;
    if (IsUE3(Ar)) {
        if (Ar.UEVer() < EUnrealEngineObjectUE3Version::RENDERING_REFACTOR)
            Ar.SkipBytes(sizeof(int32) * 2 + sizeof(uint8) + sizeof(int32));
        return;
    }
    FStripDataFlags StripFlags(Ar);
    bool bCooked = false;
    Ar << bCooked;
    if (bCooked)
        SerializeCookedPlatformData(Ar, true);
}

void ULightMapTexture2D::Serialize(FArchive& Ar) {
    Super::Serialize(Ar);
    if (Ar.IsError() || Ar.GetRemaining() < 4)
        return;
    Ar << LightmapFlags;
}

}
