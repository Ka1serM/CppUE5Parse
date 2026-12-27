#pragma once

#include "Engine/Plugins/Experimental/FastGeoStreaming/Source/FastGeoStreaming/FastGeoHLOD.h"
#include "Engine/Plugins/Experimental/FastGeoStreaming/Source/FastGeoStreaming/FastGeoSurrogateActor.h"
#include "Engine/Source/Runtime/CoreUObject/UObject/SoftObjectPtr.h"
#include "Engine/Source/Runtime/Engine/Engine/AssetUserData.h"

#include "FastGeoContainer.generated.h"

namespace ue5parse::runtime {

class UMaterialInterface;

UCLASS()
class UFastGeoContainer : public UAssetUserData {
    GENERATED_BODY()
public:
    void Serialize(FArchive& Ar) override;

    TArray<FFastGeoComponentCluster> ComponentClusters;
    TArray<FFastGeoHLOD> HLODs;
    UPROPERTY()
    TArray<TObjectPtr<UObject>> Assets;
    TArray<TObjectPtr<UMaterialInterface>> MaterialAssetHardRefs;
    UPROPERTY()
    TArray<TSoftObjectPtr<UMaterialInterface>> MaterialAssetNaniteOverrideSoftRefs;
    UPROPERTY()
    TObjectPtr<AFastGeoSurrogateActor> SurrogateActor = nullptr;
};

}
