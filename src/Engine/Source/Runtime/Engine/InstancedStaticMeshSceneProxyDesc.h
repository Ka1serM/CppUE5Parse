#pragma once

#include "Engine/Source/Runtime/Engine/StaticMeshSceneProxyDesc.h"

namespace ue5parse::runtime {

struct FInstancedStaticMeshSceneProxyDesc : FStaticMeshSceneProxyDesc {
    float InstanceLODDistanceScale = 1.0f;
    int32 InstanceMinDrawDistance = 0;
    int32 InstanceStartCullDistance = 0;
    int32 InstanceEndCullDistance = 0;
    bool bUseGpuLodSelection = true;
};

}
