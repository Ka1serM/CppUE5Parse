#include "Engine/Source/Runtime/Engine/PointLightSceneProxyDesc.h"

namespace ue5parse::runtime {

void FPointLightSceneProxyDesc::Serialize(FArchive& Ar) {
    FLocalLightSceneProxyDesc::Serialize(Ar);
    Ar << LightFalloffExponent << SourceRadius << SoftSourceRadius << SourceLength << bUseInverseSquaredFalloff;
}

}
