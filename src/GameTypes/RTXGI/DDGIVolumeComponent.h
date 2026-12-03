#pragma once

#include "Engine/Source/Runtime/Engine/Components/SceneComponent.h"

#include "DDGIVolumeComponent.generated.h"

namespace ue5parse::runtime {

struct FDDGICustomVersion {
    enum Type : int32 {
        BeforeCustomVersionWasAdded = 0,
        AddingCustomVersion = 1,
        SaveLoadProbeTextures,
        SaveLoadProbeTexturesFmt,
        SaveLoadProbeDataIsOptional,
        V5,
    };

    static constexpr FGuid GUID{0xc12f0537, 0x7346d9c5, 0x336fbba3, 0x738ab145};

    //! Mortal Kombat 1 and Arc Raiders do not save the version, so it comes from the game.
    static int32 Get(const FArchive& Ar);
};

struct FDDGITexturePixels {
    uint32 Width = 0;
    uint32 Height = 0;
    uint32 Stride = 0;
    TArray<uint8> Pixels;
    uint32 PixelFormat = 0;

    friend FArchive& operator<<(FArchive& Ar, FDDGITexturePixels& Texture) {
        return Ar << Texture.Width << Texture.Height << Texture.Stride << Texture.Pixels << Texture.PixelFormat;
    }
};

//! The RTXGI volume saves the probe textures after the properties when the project keeps them.
UCLASS()
class UDDGIVolumeComponent : public USceneComponent {
    GENERATED_BODY()
public:
    explicit UDDGIVolumeComponent(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer) {}

    void Serialize(FArchive& Ar) override;

    FDDGITexturePixels Irradiance;
    FDDGITexturePixels Distance;
    FDDGITexturePixels Offsets;
    FDDGITexturePixels States;
};

}
