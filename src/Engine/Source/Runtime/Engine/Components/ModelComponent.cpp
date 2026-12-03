#include "Engine/Source/Runtime/Engine/Components/ModelComponent.h"

#include "Engine/Source/Runtime/Core/UObject/DevObjectVersion.h"
#include "Engine/Source/Runtime/Engine/LightMap.h"
#include "Engine/Source/Runtime/Engine/Model.h"
#include "Engine/Source/Runtime/Engine/ShadowMap.h"

namespace ue5parse::runtime {

namespace {

FArchive& SerializeLegacyModelElement(FArchive& Ar, FModelElement& Element) {
    if (Ar.UEVer() < EUnrealEngineObjectUE3Version::LIGHTMAP_NON_UOBJECT) {
        int32 LightMapIndex = 0;
        Ar << LightMapIndex;
    } else {
        FLightMapRef LightMap;
        Ar << LightMap;
    }
    Ar << Element.Component << Element.Material << Element.Nodes;
    TArray<int32> ShadowMaps;
    TArray<FGuid> IrrelevantLights;
    return Ar << ShadowMaps << IrrelevantLights;
}

}

FArchive& operator<<(FArchive& Ar, FModelElement& Element) {
    if (Ar.GetGame() < EGame::GAME_UE4_0)
        return SerializeLegacyModelElement(Ar, Element);
    const bool bLegacyMapBuildData =
        !Ar.CustomVerAtLeast(FRenderingObjectVersion::GUID, FRenderingObjectVersion::MapBuildDataSeparatePackage, EGame::GAME_UE4_14);
    if (bLegacyMapBuildData) {
        FLightMapRef LightMap;
        FShadowMapRef ShadowMap;
        Ar << LightMap << ShadowMap;
    }
    if (Ar.CustomVerAtLeast(FRenderingObjectVersion::GUID, FRenderingObjectVersion::FixedBSPLightmaps, EGame::GAME_UE4_14))
        Ar << Element.MapBuildDataId;
    Ar << Element.Component << Element.Material << Element.Nodes;
    if (!bLegacyMapBuildData)
        return Ar;
    TArray<FGuid> IrrelevantLights;
    return Ar << IrrelevantLights;
}

UModelComponent::UModelComponent(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer) {
    CastShadow = true;
    bUseAsOccluder = true;
    Mobility = EComponentMobility::Static;
    bGenerateOverlapEvents = false;
}

void UModelComponent::Serialize(FArchive& Ar) {
    Super::Serialize(Ar);
    if (Ar.IsError() || Ar.AtEnd())
        return;
    Ar << Model;
    if (Ar.UEVer() < EUnrealEngineObjectUE4Version::REMOVE_ZONES_FROM_MODEL) {
        int32 DummyZoneIndex = 0;
        Ar << DummyZoneIndex;
    }
    Ar << Elements;
    if (Ar.GetGame() < EGame::GAME_UE4_0) {
        uint16 LegacyComponentIndex = 0;
        Ar << LegacyComponentIndex;
        ComponentIndex = LegacyComponentIndex;
    } else {
        Ar << ComponentIndex;
    }
    Ar << Nodes;
}

}
