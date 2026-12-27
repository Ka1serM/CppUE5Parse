#pragma once

#include "Engine/Plugins/Experimental/FastGeoStreaming/Source/FastGeoStreaming/FastGeoDecalComponent.h"
#include "Engine/Plugins/Experimental/FastGeoStreaming/Source/FastGeoStreaming/FastGeoInstancedSkinnedMeshComponent.h"
#include "Engine/Plugins/Experimental/FastGeoStreaming/Source/FastGeoStreaming/FastGeoInstancedStaticMeshComponent.h"
#include "Engine/Plugins/Experimental/FastGeoStreaming/Source/FastGeoStreaming/FastGeoLocalLightComponent.h"
#include "Engine/Plugins/Experimental/FastGeoStreaming/Source/FastGeoStreaming/FastGeoProceduralISMComponent.h"
#include "Engine/Plugins/Experimental/FastGeoStreaming/Source/FastGeoStreaming/FastGeoStaticMeshComponent.h"

namespace ue5parse::runtime {

class FFastGeoComponentCluster {
public:
    virtual ~FFastGeoComponentCluster() = default;

    virtual void Serialize(FArchive& Ar);
    friend FArchive& operator<<(FArchive& Ar, FFastGeoComponentCluster& ComponentCluster) {
        ComponentCluster.Serialize(Ar);
        return Ar;
    }

    FString Name;
    int32 ComponentClusterIndex = INDEX_NONE;
    TArray<FFastGeoStaticMeshComponent> StaticMeshComponents;
    TArray<FFastGeoInstancedStaticMeshComponent> InstancedStaticMeshComponents;
    TArray<FFastGeoSkinnedMeshComponent> SkinnedMeshComponents;
    TArray<FFastGeoInstancedSkinnedMeshComponent> InstancedSkinnedMeshComponents;
    TArray<FFastGeoProceduralISMComponent> ProceduralISMComponents;
    TArray<FFastGeoDecalComponent> DecalComponents;
    TArray<FFastGeoRectLightComponent> RectLightComponents;
    TArray<FFastGeoSpotLightComponent> SpotLightComponents;
    TArray<FFastGeoPointLightComponent> PointLightComponents;
};

}
