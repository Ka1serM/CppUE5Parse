#include "Engine/Plugins/Experimental/FastGeoStreaming/Source/FastGeoStreaming/FastGeoInstancedSkinnedMeshComponent.h"

namespace ue5parse::runtime {

void FFastGeoInstancedSkinnedMeshComponent::Serialize(FArchive& Ar) {
    Super::Serialize(Ar);
    Ar << InstanceData << NumCustomDataFloats << InstanceCustomData;
    Ar << SceneProxyDesc.AnimationMinScreenSize << SceneProxyDesc.InstanceMinDrawDistance << SceneProxyDesc.InstanceStartCullDistance
       << SceneProxyDesc.InstanceEndCullDistance;
    if (Ar.GetGame() >= EGame::GAME_UE5_8)
        Ar << SceneProxyDesc.TransformProvider << SceneProxyDesc.bUseGpuLodSelection << SceneProxyDesc.bForceAnimateSockets
           << SceneProxyDesc.bAllowAlwaysVisible;
}

}
