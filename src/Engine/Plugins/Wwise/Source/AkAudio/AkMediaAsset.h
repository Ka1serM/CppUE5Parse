#pragma once

#include "Engine/Source/Runtime/CoreUObject/Serialization/BulkData.h"
#include "Engine/Source/Runtime/CoreUObject/UObject/Object.h"

#include "AkMediaAsset.generated.h"

namespace ue5parse::runtime {

//! A cooked media asset saves the media asset data it uses after the properties.
UCLASS()
class UAkMediaAsset : public UObject {
    GENERATED_BODY()
public:
    void Serialize(FArchive& Ar) override;

    UObject* CurrentMediaAssetData = nullptr;
    FByteBulkData GearsofWarEDayData;
};

}
