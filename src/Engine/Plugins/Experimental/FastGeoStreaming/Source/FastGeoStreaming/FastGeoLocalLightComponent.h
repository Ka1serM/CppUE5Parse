#pragma once

#include "Engine/Plugins/Experimental/FastGeoStreaming/Source/FastGeoStreaming/FastGeoComponent.h"
#include "Engine/Source/Runtime/Engine/PointLightSceneProxyDesc.h"
#include "Engine/Source/Runtime/Engine/RectLightSceneProxyDesc.h"
#include "Engine/Source/Runtime/Engine/SpotLightSceneProxyDesc.h"

namespace ue5parse::runtime {

template <class TSceneProxyDesc>
class TFastGeoLocalLightComponent : public FFastGeoComponent {
public:
    using Super = FFastGeoComponent;

    void Serialize(FArchive& Ar) override {
        Super::Serialize(Ar);
        Ar << bAffectsWorld << bSourceComponentIsVisible;
        SceneProxyDesc.Serialize(Ar);
    }

    bool bAffectsWorld = true;
    bool bSourceComponentIsVisible = true;
    TSceneProxyDesc SceneProxyDesc;
};

using FFastGeoRectLightComponent = TFastGeoLocalLightComponent<FRectLightSceneProxyDesc>;
using FFastGeoSpotLightComponent = TFastGeoLocalLightComponent<FSpotLightSceneProxyDesc>;
using FFastGeoPointLightComponent = TFastGeoLocalLightComponent<FPointLightSceneProxyDesc>;

}
