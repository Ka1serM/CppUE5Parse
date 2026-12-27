#pragma once

#include "Engine/Plugins/Experimental/FastGeoStreaming/Source/FastGeoStreaming/FastGeoMeshComponent.h"
#include "Engine/Source/Runtime/Engine/StaticMeshSceneProxyDesc.h"

namespace ue5parse::runtime {

class FFastGeoStaticMeshComponentBase : public FFastGeoMeshComponent {
public:
    using Super = FFastGeoMeshComponent;

    void Serialize(FArchive& Ar) override;
    FPrimitiveSceneProxyDesc& GetSceneProxyDesc() override { return GetStaticMeshSceneProxyDesc(); }
    virtual FStaticMeshSceneProxyDesc& GetStaticMeshSceneProxyDesc() = 0;

    bool bUseDefaultCollision = false;
};

class FFastGeoStaticMeshComponent : public FFastGeoStaticMeshComponentBase {
public:
    FStaticMeshSceneProxyDesc& GetStaticMeshSceneProxyDesc() override { return SceneProxyDesc; }

    FStaticMeshSceneProxyDesc SceneProxyDesc;
};

}
