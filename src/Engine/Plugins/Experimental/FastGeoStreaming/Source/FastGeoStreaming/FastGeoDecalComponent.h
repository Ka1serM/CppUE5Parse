#pragma once

#include "Engine/Plugins/Experimental/FastGeoStreaming/Source/FastGeoStreaming/FastGeoComponent.h"
#include "Engine/Source/Runtime/Engine/DeferredDecalSceneProxyDesc.h"

namespace ue5parse::runtime {

class FFastGeoDecalComponent : public FFastGeoComponent {
public:
    using Super = FFastGeoComponent;

    void Serialize(FArchive& Ar) override;

    FVector DecalSize;
    bool bIsVisible = true;
    bool bDestroyOwnerAfterFade = false;
    FDeferredDecalSceneProxyDesc SceneProxyDesc;
};

}
