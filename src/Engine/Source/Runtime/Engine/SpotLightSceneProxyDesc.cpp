#include "Engine/Source/Runtime/Engine/SpotLightSceneProxyDesc.h"

namespace ue5parse::runtime {

void FSpotLightSceneProxyDesc::Serialize(FArchive& Ar) {
    FPointLightSceneProxyDesc::Serialize(Ar);
    Ar << InnerConeAngle << OuterConeAngle;
}

}
