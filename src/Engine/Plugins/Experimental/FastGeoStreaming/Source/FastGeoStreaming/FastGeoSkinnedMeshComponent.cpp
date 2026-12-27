#include "Engine/Plugins/Experimental/FastGeoStreaming/Source/FastGeoStreaming/FastGeoSkinnedMeshComponent.h"

namespace ue5parse::runtime {

void FFastGeoSkinnedMeshComponentBase::Serialize(FArchive& Ar) {
    Super::Serialize(Ar);
    Ar << SkinCacheUsage << bOverrideMinLod << bIncludeComponentLocationIntoBounds << bHideSkin << MinLodModel;
    FSkinnedMeshSceneProxyDesc& Desc = GetSkinnedMeshSceneProxyDesc();
    Ar << Desc.bForceWireframe << Desc.bCanHighlightSelectedSections << Desc.bRenderStatic << Desc.bPerBoneMotionBlur << Desc.bCastCapsuleDirectShadow
       << Desc.bCastCapsuleIndirectShadow << Desc.bCPUSkinning << Desc.StreamingDistanceMultiplier;
    if (Ar.GetGame() >= EGame::GAME_UE5_7)
        Ar << Desc.NanitePixelProgrammableDistance;
    Ar << Desc.CapsuleIndirectShadowMinVisibility << Desc.OverlayMaterialMaxDrawDistance << Desc.PredictedLODLevel;
    if (Ar.GetGame() >= EGame::GAME_UE5_8)
        Ar << Desc.ForceStreamedLOD;
    Ar << Desc.MaxDistanceFactor << Desc.ComponentScale << Desc.SkinnedAsset << Desc.OverlayMaterial << Desc.MaterialSlotsOverlayMaterial;
}

}
