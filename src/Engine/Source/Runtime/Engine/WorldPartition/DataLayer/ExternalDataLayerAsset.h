#pragma once

#include "Engine/Source/Runtime/Engine/WorldPartition/DataLayer/DataLayerAsset.h"

#include "ExternalDataLayerAsset.generated.h"

namespace ue5parse::runtime {

USTRUCT()
struct FExternalDataLayerUID {
    GENERATED_BODY()

    UPROPERTY()
    uint32 Value = 0;
};

UCLASS()
class UExternalDataLayerAsset : public UDataLayerAsset {
    GENERATED_BODY()
public:
    UPROPERTY()
    FExternalDataLayerUID UID;
};

}
