#pragma once

#include <array>
#include <vector>

#include "CppUE5Parse/Core/Result.h"
#include "CppUE5Parse/GameTypes/WutheringWaves/BC7Prep.h"
#include "Engine/Source/Runtime/CoreUObject/Serialization/BulkData.h"
#include "Engine/Source/Runtime/Engine/Engine/TextureAllMipDataProviderFactory.h"

#include "OodleTextureStorageProviderFactory.generated.h"

namespace ue5parse::runtime {

class UTexture2D;

//! A Wuthering Waves texture mip whose BC7 blocks may be stored rearranged by Oodle Texture BC7Prep.
struct FOodleTexture2DMipMap {
    int32 SizeX = 0;
    int32 SizeY = 0;
    int32 SizeZ = 0;
    bool bBC7Prep = false;
    int32 Version = 0;
    uint32 OodleFlags = 0;
    std::array<int32, bc7PrepModeCount> Modes{};
    FByteBulkData BulkData;

    void Serialize(FArchive& Ar);
};

UCLASS()
class UOodleTextureStorageProviderFactory : public UTextureAllMipDataProviderFactory {
    GENERATED_BODY()
public:
    uint8 Format = 0;
    TArray<FOodleTexture2DMipMap> Mips;
    TObjectPtr<UTexture2D> Texture = nullptr;

    void Serialize(FArchive& Ar) override;
    //! The mip as plain blocks of Format, with BC7Prep undone.
    Result<std::vector<std::byte>> GetMipData(int32 MipIndex) const;
};

}
