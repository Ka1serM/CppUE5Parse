#pragma once

#include "Engine/Plugins/Experimental/FastGeoStreaming/Source/FastGeoStreaming/FastGeoStaticMeshComponent.h"
#include "Engine/Source/Runtime/Engine/Components/InstancedStaticMeshComponent.h"
#include "Engine/Source/Runtime/Engine/InstanceDataSceneProxy.h"
#include "Engine/Source/Runtime/Engine/InstancedStaticMeshSceneProxyDesc.h"

namespace ue5parse::runtime {

void SerializeInstancedStaticMeshSceneProxyDesc(FArchive& Ar, FInstancedStaticMeshSceneProxyDesc& Desc);

class FFastGeoInstancedStaticMeshComponent : public FFastGeoStaticMeshComponentBase {
public:
    using Super = FFastGeoStaticMeshComponentBase;

    void Serialize(FArchive& Ar) override;
    FStaticMeshSceneProxyDesc& GetStaticMeshSceneProxyDesc() override { return SceneProxyDesc; }

    FInstancedStaticMeshSceneProxyDesc SceneProxyDesc;
    bool bUseHighPrecisionPerInstanceSMData = true;
    TArray<FInstancedStaticMeshInstanceData> HighPrecisionPerInstanceSMData;
    TArray<FTransform3f> LowPrecisionPerInstanceSMData;
    int32 LastInstanceBodyIndex = INDEX_NONE;
    int32 InstancingRandomSeed = 0;
    TArray<float> PerInstanceSMCustomData;
    TArray<FInstancedStaticMeshRandomSeed> AdditionalRandomSeeds;
    FBox NavigationBounds;
    TArray<FCompressedSpatialHashItem> SpatialHashes;
    TArray<float> PerInstanceRandomIDs;

private:
    void SerializeInstances(FArchive& Ar);
    void SerializeSpatialHashes(FArchive& Ar);
};

}
