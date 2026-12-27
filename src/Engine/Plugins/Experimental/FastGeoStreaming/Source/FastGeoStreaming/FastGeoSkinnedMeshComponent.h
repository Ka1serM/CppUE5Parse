#pragma once

#include "Engine/Plugins/Experimental/FastGeoStreaming/Source/FastGeoStreaming/FastGeoMeshComponent.h"
#include "Engine/Source/Runtime/Engine/Engine/SkinnedAssetCommon.h"
#include "Engine/Source/Runtime/Engine/SkinnedMeshSceneProxyDesc.h"

namespace ue5parse::runtime {

class FFastGeoSkinnedMeshComponentBase : public FFastGeoMeshComponent {
public:
    using Super = FFastGeoMeshComponent;

    void Serialize(FArchive& Ar) override;
    FPrimitiveSceneProxyDesc& GetSceneProxyDesc() override { return GetSkinnedMeshSceneProxyDesc(); }
    virtual FSkinnedMeshSceneProxyDesc& GetSkinnedMeshSceneProxyDesc() = 0;

    TArray<ESkinCacheUsage> SkinCacheUsage;
    bool bOverrideMinLod = false;
    bool bIncludeComponentLocationIntoBounds = false;
    bool bHideSkin = false;
    int32 MinLodModel = 0;
};

class FFastGeoSkinnedMeshComponent : public FFastGeoSkinnedMeshComponentBase {
public:
    FSkinnedMeshSceneProxyDesc& GetSkinnedMeshSceneProxyDesc() override { return SceneProxyDesc; }

    FSkinnedMeshSceneProxyDesc SceneProxyDesc;
};

}
