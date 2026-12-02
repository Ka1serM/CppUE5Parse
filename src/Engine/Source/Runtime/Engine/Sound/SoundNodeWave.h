#pragma once

#include "Engine/Source/Runtime/CoreUObject/Serialization/BulkData.h"
#include "Engine/Source/Runtime/Engine/Sound/SoundNode.h"

#include "SoundNodeWave.generated.h"

namespace ue5parse::runtime {

//! The UE3 sound asset; its compressed PC data is an Ogg Vorbis stream.
UCLASS()
class USoundNodeWave : public USoundNode {
    GENERATED_BODY()
public:
    FByteBulkData RawData;
    FByteBulkData CompressedPCData;
    FByteBulkData CompressedXbox360Data;
    FByteBulkData CompressedPS3Data;
    FByteBulkData CompressedWiiUData;
    FByteBulkData CompressedIPhoneData;
    FByteBulkData CompressedFlashData;

    void Serialize(FArchive& Ar) override;
};

}
