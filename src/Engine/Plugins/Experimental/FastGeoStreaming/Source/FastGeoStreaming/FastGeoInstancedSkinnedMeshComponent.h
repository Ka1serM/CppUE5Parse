#pragma once

#include "Engine/Plugins/Experimental/FastGeoStreaming/Source/FastGeoStreaming/FastGeoSkinnedMeshComponent.h"
#include "Engine/Source/Runtime/Engine/Components/InstancedSkinnedMeshComponent.h"
#include "Engine/Source/Runtime/Engine/InstancedSkinnedMeshSceneProxyDesc.h"

namespace ue5parse::runtime {

class FFastGeoInstancedSkinnedMeshComponent : public FFastGeoSkinnedMeshComponentBase {
public:
    using Super = FFastGeoSkinnedMeshComponentBase;

    void Serialize(FArchive& Ar) override;
    FSkinnedMeshSceneProxyDesc& GetSkinnedMeshSceneProxyDesc() override { return SceneProxyDesc; }

    FInstancedSkinnedMeshSceneProxyDesc SceneProxyDesc;
    TArray<FSkinnedMeshInstanceData> InstanceData;
    int32 NumCustomDataFloats = 0;
    TArray<float> InstanceCustomData;
};

}
