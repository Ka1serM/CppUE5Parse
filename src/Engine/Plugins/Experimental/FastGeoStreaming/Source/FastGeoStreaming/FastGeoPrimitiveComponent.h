#pragma once

#include "Engine/Plugins/Experimental/FastGeoStreaming/Source/FastGeoStreaming/FastGeoComponent.h"
#include "Engine/Source/Runtime/Engine/AI/Navigation/NavRelevantInterface.h"
#include "Engine/Source/Runtime/Engine/PhysicsEngine/BodyInstance.h"
#include "Engine/Source/Runtime/Engine/PrimitiveSceneProxyDesc.h"

namespace ue5parse::runtime {

class URuntimeVirtualTexture;

class FFastGeoPrimitiveComponent : public FFastGeoComponent {
public:
    using Super = FFastGeoComponent;

    void Serialize(FArchive& Ar) override;
    virtual FPrimitiveSceneProxyDesc& GetSceneProxyDesc() = 0;

    FBoxSphereBounds LocalBounds;
    FBoxSphereBounds WorldBounds;
    bool bIsVisible = true;
    bool bStaticWhenNotMoveable = true;
    bool bFillCollisionUnderneathForNavmesh = false;
    bool bRasterizeAsFilledConvexVolume = false;
    bool bCanEverAffectNavigation = false;
    bool bMultiBodyOverlap = false;
    int32 SurrogateComponentDescriptorIndex = INDEX_NONE;
    FCustomPrimitiveData CustomPrimitiveData;
    TEnumAsByte<EHasCustomNavigableGeometry::Type> bHasCustomNavigableGeometry = EHasCustomNavigableGeometry::No;
    FBodyInstance BodyInstance;
    int32 InstanceBodyIndex = INDEX_NONE;
    TArray<TObjectPtr<URuntimeVirtualTexture>> RuntimeVirtualTextures;

private:
    void SerializeSilverPalace(FArchive& Ar);
    void SerializeWutheringWaves(FArchive& Ar);
};

}
