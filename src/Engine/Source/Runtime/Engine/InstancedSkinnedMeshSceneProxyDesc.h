#pragma once

#include "Engine/Source/Runtime/Engine/SkinnedMeshSceneProxyDesc.h"

namespace ue5parse::runtime {

struct FInstancedSkinnedMeshSceneProxyDesc : FSkinnedMeshSceneProxyDesc {
    TObjectPtr<UObject> TransformProvider;
    float AnimationMinScreenSize = 0.0f;
    int32 InstanceMinDrawDistance = 0;
    int32 InstanceStartCullDistance = 0;
    int32 InstanceEndCullDistance = 0;
    bool bUseGpuLodSelection = true;
    bool bForceAnimateSockets = false;
};

}
