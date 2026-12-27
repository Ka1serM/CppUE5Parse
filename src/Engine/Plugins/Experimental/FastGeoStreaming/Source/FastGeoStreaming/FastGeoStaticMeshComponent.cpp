#include "Engine/Plugins/Experimental/FastGeoStreaming/Source/FastGeoStreaming/FastGeoStaticMeshComponent.h"

namespace ue5parse::runtime {

namespace {

//! These games changed the fields after the materials, and only their size is known.
bool SkipGameFields(FArchive& Ar) {
    switch (Ar.GetGame()) {
    case EGame::GAME_GearsofWarEDay:
        Ar.SkipBytes(84);
        return true;
    case EGame::GAME_PhantomBladeZero:
        Ar.SkipBytes(108);
        return true;
    case EGame::GAME_Splitgate2:
        Ar.SkipBytes(72);
        Ar.SkipBytes(static_cast<int64>(Ar.ReadCount(34)) * 34);
        Ar.SkipBytes(17);
        return true;
    default:
        return false;
    }
}

void SerializeStaticMeshSceneProxyDesc(FArchive& Ar, FStaticMeshSceneProxyDesc& Desc) {
    const EGame Game = Ar.GetGame();
    Ar << Desc.StaticMesh;
    if (Game == EGame::GAME_WutheringWaves || Game == EGame::GAME_SilverPalace) {
        Ar.SkipBytes(Game == EGame::GAME_WutheringWaves ? 84 : 92);
        return;
    }
    if (Game >= EGame::GAME_UE5_8 || Game == EGame::GAME_GearsofWarEDay)
        Ar << Desc.MeshPaintTexture;
    Ar << Desc.OverlayMaterial << Desc.MaterialSlotsOverlayMaterial;
    if (SkipGameFields(Ar))
        return;
    Ar << Desc.OverlayMaterialMaxDrawDistance << Desc.ForcedLodModel << Desc.MinLOD << Desc.WorldPositionOffsetDisableDistance
       << Desc.NanitePixelProgrammableDistance << Desc.DistanceFieldSelfShadowBias << Desc.DistanceFieldIndirectShadowMinVisibility
       << Desc.StaticLightMapResolution;
    if (Game >= EGame::GAME_UE5_8)
        Ar << Desc.MeshPaintTextureCoordinateIndex;
    Ar << Desc.bReverseCulling << Desc.bEvaluateWorldPositionOffset << Desc.bOverrideMinLOD << Desc.bCastDistanceFieldIndirectShadow
       << Desc.bOverrideDistanceFieldSelfShadowBias << Desc.bEvaluateWorldPositionOffsetInRayTracing << Desc.bSortTriangles << Desc.bDisallowNanite
       << Desc.bForceDisableNanite << Desc.bForceNaniteForMasked;
}

}

void FFastGeoStaticMeshComponentBase::Serialize(FArchive& Ar) {
    Super::Serialize(Ar);
    SerializeStaticMeshSceneProxyDesc(Ar, GetStaticMeshSceneProxyDesc());
    Ar << bUseDefaultCollision;
    if (Ar.GetGame() == EGame::GAME_WutheringWaves)
        Ar.SkipBytes(static_cast<int64>(Ar.ReadCount(12)) * 12);
}

}
