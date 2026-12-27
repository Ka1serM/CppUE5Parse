#include "Engine/Source/Runtime/Engine/RectLightSceneProxyDesc.h"

namespace ue5parse::runtime {

void FRectLightSceneProxyDesc::Serialize(FArchive& Ar) {
    FLocalLightSceneProxyDesc::Serialize(Ar);
    Ar << SourceWidth << SourceHeight << BarnDoorAngle << BarnDoorLength << LightFunctionConeAngle << SourceTexture << SourceTextureScale
       << SourceTextureOffset;
}

}
