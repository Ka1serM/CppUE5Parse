#pragma once

#include "Engine/Plugins/Experimental/FastGeoStreaming/Source/FastGeoStreaming/FastGeoInstancedStaticMeshComponent.h"

namespace ue5parse::runtime {

class FFastGeoProceduralISMComponent : public FFastGeoStaticMeshComponentBase {
public:
    using Super = FFastGeoStaticMeshComponentBase;

    void Serialize(FArchive& Ar) override;
    FStaticMeshSceneProxyDesc& GetStaticMeshSceneProxyDesc() override { return SceneProxyDesc; }

    FInstancedStaticMeshSceneProxyDesc SceneProxyDesc;
    int32 NumInstances = 0;
    int32 NumCustomDataFloats = 0;
    FBox PrimitiveBoundsOverride;
};

}
