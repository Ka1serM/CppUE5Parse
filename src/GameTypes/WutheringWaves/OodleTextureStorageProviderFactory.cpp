#include "GameTypes/WutheringWaves/OodleTextureStorageProviderFactory.h"

#include "Engine/Source/Runtime/Engine/Engine/Texture.h"
#include "Engine/Source/Runtime/Engine/Engine/Texture2D.h"

namespace ue5parse::runtime {

void FOodleTexture2DMipMap::Serialize(FArchive& Ar) {
    Ar << SizeX << SizeY << SizeZ << bBC7Prep;
    if (bBC7Prep) {
        Ar << Version << OodleFlags;
        for (int32& Mode : Modes)
            Ar << Mode;
    }
    BulkData.Serialize(Ar);
}

void UOodleTextureStorageProviderFactory::Serialize(FArchive& Ar) {
    Super::Serialize(Ar);
    if (Ar.IsError() || Ar.GetGame() != EGame::GAME_WutheringWaves)
        return;
    bool bFound = false;
    FName PixelFormatName;
    Ar << PixelFormatName;
    while (!Ar.IsError() && !PixelFormatName.isNone()) {
        const int64 SkipOffsetPosition = Ar.Tell();
        int64 SkipOffset = 0;
        Ar << SkipOffset;
        const int64 Next = SkipOffsetPosition + SkipOffset;
        if (Next < SkipOffsetPosition || Next > Ar.TotalSize()) {
            Ar.SetError(ErrorCode::InvalidData, "UOodleTextureStorageProviderFactory.Skip");
            return;
        }
        if (!bFound) {
            const int32 NumMips = Ar.ReadCount(13);
            Mips.SetNum(NumMips);
            for (int32 Index = 0; Index < NumMips && !Ar.IsError(); Index++)
                Mips[Index].Serialize(Ar);
            const int64 PixelFormat = UTexture::GetPixelFormatEnum()->GetValueByName(PixelFormatName);
            Format = PixelFormat == INDEX_NONE ? 0 : static_cast<uint8>(PixelFormat);
            bFound = true;
        }
        Ar.Seek(Next);
        Ar << PixelFormatName;
    }
    Ar << Texture;
}

Result<std::vector<std::byte>> UOodleTextureStorageProviderFactory::GetMipData(int32 MipIndex) const {
    if (!Mips.IsValidIndex(MipIndex))
        return fail(ErrorCode::InvalidData, "UOodleTextureStorageProviderFactory.MipIndex");
    const FOodleTexture2DMipMap& Mip = Mips[MipIndex];
    Result<std::vector<std::byte>> Data = Mip.BulkData.Read();
    if (!Data || !Mip.bBC7Prep)
        return Data;
    return decodeBC7Prep(*Data, Mip.Modes, Mip.OodleFlags);
}

}
