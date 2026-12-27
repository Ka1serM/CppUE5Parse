#include "Engine/Source/Runtime/Engine/Engine/StaticMesh.h"

#include <string>
#include <vector>

#include "CppUE5Parse/GameTypes/FinalFantasy7Rebirth/FinalFantasy7RebirthMesh.h"
#include "CppUE5Parse/Provider/FileProvider.h"
#include "Engine/Source/Runtime/Core/Misc/ConfigCacheIni.h"
#include "Engine/Source/Runtime/Core/UObject/DevObjectVersion.h"
#include "Engine/Source/Runtime/CoreUObject/Serialization/BulkData.h"
#include "Engine/Source/Runtime/CoreUObject/UObject/LinkerLoad.h"
#include "Engine/Source/Runtime/CoreUObject/UObject/UnknownProperties.h"
#include "Engine/Source/Runtime/Engine/AI/Navigation/NavCollisionBase.h"
#include "Engine/Source/Runtime/Engine/EngineUtils.h"
#include "Engine/Source/Runtime/Engine/Materials/MaterialInterface.h"

namespace ue5parse::runtime {

namespace {

using V3 = EUnrealEngineObjectUE3Version;
using V4 = EUnrealEngineObjectUE4Version;

constexpr uint8 CDSF_AdjacencyData = 1;
constexpr uint8 CDSF_MinLodData = 2;
constexpr uint8 CDSF_ReversedIndexBuffer = 4;
constexpr uint8 CDSF_RayTracingResources = 8;
constexpr uint8 CDSF_StripIndexBuffers = 128 | 64 | 32;
constexpr int32 RayTracingRawDataHeaderSize = 6 * 4;
constexpr int32 MaxStreamingTexCoords = 8;
constexpr int32 DistanceFieldMips = 3;

bool HasTessellation(const FArchive& Ar) {
    return !Ar.CustomVerAtLeast(FUE5ReleaseStreamObjectVersion::GUID, FUE5ReleaseStreamObjectVersion::RemovingTessellation, EGame::GAME_UE5_0);
}

void SkipArray(FArchive& Ar, int32 ElementSize) {
    Ar.SkipBytes(static_cast<int64>(Ar.ReadCount(ElementSize)) * ElementSize);
}

void SkipBulkArrays(FArchive& Ar, int32 Count) {
    for (int32 Index = 0; Index < Count && !Ar.IsError(); Index++) {
        int32 ElementSize = 0;
        Ar << ElementSize;
        if (ElementSize <= 0) {
            Ar.SetError(ErrorCode::InvalidData, "SkipBulkArrays.ElementSize");
            return;
        }
        SkipArray(Ar, ElementSize);
    }
}

void SkipCardRepresentation(FArchive& Ar) {
    const EGame Game = Ar.GetGame();
    if (Game == EGame::GAME_Highguard) {
        FBox3f Bounds;
        Ar << Bounds;
    } else {
        FBox Bounds;
        Ar << Bounds;
    }
    if (Game < EGame::GAME_UE5_1 || Game == EGame::GAME_WorldofJadeDynasty)
        Ar.SkipBytes(4);
    if (Ar.GetGame() >= EGame::GAME_UE5_2) {
        bool bMostlyTwoSided = false;
        Ar << bMostlyTwoSided;
    }
    SkipArray(Ar, Ar.GetGame() < EGame::GAME_UE5_1 ? 62 : 61);
}

}

//! Before 5.4 the distance field volume stores its bounds and mip transforms as large world doubles.
void SkipDistanceField5(FArchive& Ar) {
    const EGame Game = Ar.GetGame();
    const bool bFloatBounds = Game >= EGame::GAME_UE5_4 || Game == EGame::GAME_Highguard;
    const bool bTwoMips = Game == EGame::GAME_TheFinals || Game == EGame::GAME_TheFinalsTencent || Game == EGame::GAME_ArcRaiders;
    if (bFloatBounds) {
        FBox3f Bounds;
        Ar << Bounds;
    } else {
        FBox Bounds;
        Ar << Bounds;
    }
    bool bMostlyTwoSided = false;
    Ar << bMostlyTwoSided;
    const int64 MipSize = 12 + 4 + (bFloatBounds ? 12 + 12 + 8 : 24 + 24 + 16) + 4 + 4;
    Ar.SkipBytes((bTwoMips ? 2 : DistanceFieldMips) * MipSize);
    SkipArray(Ar, 1);
    if (bTwoMips)
        Ar.SkipBytes(6);
    FByteBulkData Streamable;
    Streamable.Serialize(Ar);
}

namespace {

void SkipDistanceField4(FArchive& Ar) {
    const bool bCompressed = Ar.GetGame() >= EGame::GAME_UE4_16;
    SkipArray(Ar, bCompressed ? 1 : 2);
    FBox3f Bounds;
    Ar.SkipBytes(12);
    Ar << Bounds;
    if (bCompressed)
        Ar.SkipBytes(8);
    bool bFlag = false;
    Ar << bFlag;
    if (Ar.UEVer() >= V4::RENAME_CROUCHMOVESCHARACTERDOWN)
        Ar << bFlag;
    if (Ar.UEVer() >= V4::DEPRECATE_UMG_STYLE_ASSETS && !(bCompressed && Ar.GetGame() == EGame::GAME_FragPunk))
        Ar << bFlag;
    if (bCompressed && Ar.GetGame() == EGame::GAME_Psychonauts2)
        Ar.SkipBytes(22);
}

void SkipNaniteHierarchyNodes(FArchive& Ar) {
    constexpr int32 Fanout = 4;
    const EGame Game = Ar.GetGame();
    const int32 Misc2Size = Game >= EGame::GAME_UE5_8 ? 12 : Game >= EGame::GAME_UE5_7 ? 8 : 4;
    SkipArray(Ar, Fanout * (16 + 12 + 4 + 12 + 4 + Misc2Size));
}

//! UE 5.6 adds a raw data header to the ray tracing geometry; Silver Palace has it on UE 5.4.
bool HasRayTracingRawDataHeader(EGame Game) {
    return Game >= EGame::GAME_UE5_6 || Game == EGame::GAME_SilverPalace;
}

void SkipStaticMeshRayTracingProxy(FArchive& Ar) {
    FStripDataFlags StripFlags(Ar);
    bool bUsingRenderingLODs = false;
    Ar << bUsingRenderingLODs;
    if (StripFlags.IsAudioVisualDataStripped())
        return;
    const int32 LODCount = Ar.ReadCount(8);
    for (int32 i = 0; i < LODCount && !Ar.IsError(); i++) {
        bool bOwnsBuffers = false;
        Ar << bOwnsBuffers;
        if (bOwnsBuffers) {
            TArray<FStaticMeshSection> Sections;
            Ar << Sections;
        }
        bool bOwnsRayTracingGeometry = false;
        Ar << bOwnsRayTracingGeometry;
        bool bBuffersInlined = false;
        if (HasRayTracingRawDataHeader(Ar.GetGame()))
            Ar << bBuffersInlined;
        if (bBuffersInlined) {
            Ar.SetError(ErrorCode::UnsupportedVersion, "FStaticMeshRayTracingProxyLOD.Inlined");
            return;
        }
        FByteBulkData Streamable;
        Streamable.Serialize(Ar);
        if (!HasRayTracingRawDataHeader(Ar.GetGame()))
            continue;
        if (bOwnsBuffers)
            Ar.SkipBytes(4 + 8 + 16 + 8 + 8);
        if (bOwnsRayTracingGeometry)
            Ar.SkipBytes(8 + RayTracingRawDataHeaderSize);
    }
}

}

void SkipWeightedRandomSampler(FArchive& Ar) {
    SkipArray(Ar, 4);
    SkipArray(Ar, 4);
    Ar.SkipBytes(4);
}

//! UE3 writes the element size of a bulk serialized array since version 453, and A.V.A Global since version 436.
bool HasBulkSerializedElementSize(const FArchive& Ar) {
    using V3 = EUnrealEngineObjectUE3Version;
    return Ar.UEVer() >= V3::ADDED_BULKSERIALIZE_SANITY_CHECKING || (Ar.GetGame() == EGame::GAME_AvaGlobal && Ar.UEVer() >= V3::SHARED_SHADER_PARAMS);
}

void SkipBulkSerializedArray(FArchive& Ar) {
    int32 ElementSize = 0, Count = 0;
    Ar << ElementSize << Count;
    if (ElementSize < 0 || Count < 0) {
        Ar.SetError(ErrorCode::InvalidData, "SkipBulkSerializedArray");
        return;
    }
    Ar.SkipBytes(static_cast<int64>(ElementSize) * Count);
}

void SkipBulkSerializedArray(FArchive& Ar, int32 ElementSize) {
    if (HasBulkSerializedElementSize(Ar))
        SkipBulkSerializedArray(Ar);
    else
        SkipArray(Ar, ElementSize);
}

void FNaniteResources::Serialize(FArchive& Ar) {
    FStripDataFlags StripFlags(Ar);
    if (StripFlags.IsAudioVisualDataStripped())
        return;
    const EGame Game = Ar.GetGame();
    Ar.SkipBytes(4);
    FByteBulkData StreamablePages;
    StreamablePages.Serialize(Ar);
    RootDataSize = Ar.ReadCount(1);
    Ar.SkipBytes(RootDataSize);
    NumPageStreamingStates = Ar.ReadCount(20);
    Ar.SkipBytes(static_cast<int64>(NumPageStreamingStates) * (Game >= EGame::GAME_UE5_3 ? 20 : 24));
    SkipNaniteHierarchyNodes(Ar);
    SkipArray(Ar, 4);
    SkipArray(Ar, Game >= EGame::GAME_UE5_7 ? 2 : 4);
    if (Game >= EGame::GAME_UE5_6) {
        SkipArray(Ar, 48);
        if (Game >= EGame::GAME_UE5_7) {
            SkipArray(Ar, 4);
            if (Game >= EGame::GAME_UE5_8)
                SkipArray(Ar, 4);
            SkipArray(Ar, 4);
        }
        Ar.SkipBytes(12 + 12 + 4);
    }
    if (Game < EGame::GAME_UE5_8)
        SkipArray(Ar, 2);
    if (Game == EGame::GAME_Aion2)
        SkipArray(Ar, 1);
    Ar.SkipBytes(4 + 4);
    if (Game >= EGame::GAME_UE5_2)
        Ar.SkipBytes(4);
    Ar << NumInputTriangles << NumInputVertices;
    if (Game < EGame::GAME_UE5_6)
        Ar.SkipBytes(2 + 2);
    if (Game >= EGame::GAME_UE5_1)
        Ar.SkipBytes(4);
    if (Game >= EGame::GAME_UE5_7)
        Ar.SkipBytes(8);
    if (Game >= EGame::GAME_UE5_8)
        Ar.SkipBytes(4);
}

FArchive& operator<<(FArchive& Ar, FStaticMeshSection& Section) {
    const EGame Game = Ar.GetGame();
    Ar << Section.MaterialIndex << Section.FirstIndex << Section.NumTriangles << Section.MinVertexIndex << Section.MaxVertexIndex;
    Ar << Section.bEnableCollision << Section.bCastShadow;
    if (Game == EGame::GAME_PlayerUnknownsBattlegrounds)
        Ar.SkipBytes(5);
    if (Game == EGame::GAME_NeedForSpeedMobile) {
        int32 Data = 0;
        Ar << Data;
        Section.CustomData = Data;
    }
    if (Game == EGame::GAME_AssaultFireFuture)
        return Ar;
    if (Game == EGame::GAME_ArenaBreakoutMobile)
        Ar.SkipBytes(4);
    if (Ar.CustomVerAtLeast(FRenderingObjectVersion::GUID, FRenderingObjectVersion::StaticMeshSectionForceOpaqueField, EGame::GAME_UE4_25))
        Ar << Section.bForceOpaque;
    if (Game == EGame::GAME_MortalKombat1 || Game == EGame::GAME_TheFinals || Game == EGame::GAME_TheFinalsTencent || Game == EGame::GAME_ArcRaiders)
        Ar.SkipBytes(8);
    if (Game == EGame::GAME_BlueProtocol) {
        int16 Data = 0;
        Ar << Data;
        Section.CustomData = Data;
    }
    if (Game == EGame::GAME_WutheringWaves)
        SkipArray(Ar, 4);
    if (Game >= EGame::GAME_UE4_26 || Game == EGame::GAME_Back4Blood)
        Ar << Section.bVisibleInRayTracing;
    if (Game == EGame::GAME_Grounded || Game == EGame::GAME_Dauntless)
        Ar.SkipBytes(8);
    if (Game == EGame::GAME_ValorantSource)
        Ar.SkipBytes(12);
    if (Game >= EGame::GAME_UE5_1)
        Ar << Section.bAffectDistanceFieldLighting;
    switch (Game) {
    case EGame::GAME_RogueCompany:
    case EGame::GAME_Grounded:
    case EGame::GAME_Grounded2:
    case EGame::GAME_RacingMaster:
    case EGame::GAME_MetroAwakening:
    case EGame::GAME_Avowed:
    case EGame::GAME_OutlastTrials:
    case EGame::GAME_OuterWorlds2:
    case EGame::GAME_LiesofP:
        Ar.SkipBytes(4);
        break;
    case EGame::GAME_InfinityNikki: {
        int32 Data = 0;
        Ar << Data;
        Section.CustomData = Data;
        Ar.SkipBytes(8);
        break;
    }
    default:
        break;
    }
    return Ar;
}

namespace {

//! Index buffers that games add after the inlined buffers of a LOD.
void SkipInlinedGameData(FArchive& Ar, TArray<FStaticMeshSection>& Sections) {
    FRawStaticIndexBuffer Unused;
    switch (Ar.GetGame()) {
    case EGame::GAME_RogueCompany:
        Ar.SkipBytes(10);
        return;
    case EGame::GAME_TheDivisionResurgence:
        Ar.SkipBytes(12);
        return;
    case EGame::GAME_PUBGBlackBudget: {
        Ar.SkipBytes(4);
        int32 Count = 0;
        Ar << Count;
        if (Count > 0)
            SkipBulkSerializedArray(Ar);
        return;
    }
    case EGame::GAME_HonorofKingsWorld: {
        Unused.Serialize(Ar);
        Unused.Serialize(Ar);
        Ar.SkipBytes(4);
        FRawStaticIndexBuffer First;
        First.Serialize(Ar);
        for (int32 i = 0; i < 3; i++)
            Unused.Serialize(Ar);
        if (First.GetNumIndices() > 0 && Sections.Num() > 0)
            Sections[0].CustomData = 1;
        return;
    }
    case EGame::GAME_InfinityNikki:
        for (int32 i = 0; i < Sections.Num(); i++) {
            if (Sections[i].CustomData != 1)
                continue;
            for (int32 j = 0; j < 4; j++)
                Unused.Serialize(Ar);
            return;
        }
        return;
    default:
        return;
    }
}

void SkipLegacySamplers(FArchive& Ar, int32 SectionCount) {
    if (Ar.GetGame() < EGame::GAME_UE4_16)
        return;
    for (int32 i = 0; i <= SectionCount; i++)
        SkipWeightedRandomSampler(Ar);
}

bool HasHonorofKingsWorldSectionData(const TArray<FStaticMeshLODResources>& LODs) {
    for (int32 i = 0; i < LODs.Num(); i++)
        if (LODs[i].Sections.Num() > 0 && LODs[i].Sections[0].CustomData == 1)
            return true;
    return false;
}

//! Bytes that games add after the sizes of a LOD that is not inlined.
int64 GetStreamedGameDataSize(EGame Game) {
    switch (Game) {
    case EGame::GAME_TheFinals:
    case EGame::GAME_TheFinalsTencent:
    case EGame::GAME_ArcRaiders:
        return 12;
    case EGame::GAME_ArenaBreakoutMobile:
    case EGame::GAME_GangstarMirageCity:
    case EGame::GAME_ArenaBreakoutInfinite:
        return 44;
    case EGame::GAME_NeedForSpeedMobile:
        return 32;
    case EGame::GAME_SuicideSquad:
        return 29;
    case EGame::GAME_StarWarsJediSurvivor:
    case EGame::GAME_DeltaForce:
    case EGame::GAME_DeltaForceMobile:
        return 4;
    case EGame::GAME_FateTrigger:
        return 5;
    case EGame::GAME_Splitgate2:
    case EGame::GAME_Empulse:
        return 1;
    default:
        return 0;
    }
}

//! Need for Speed Mobile adds a list of two arrays after the buffer sizes.
void SkipNeedForSpeedMobileBufferData(FArchive& Ar) {
    const int32 Count = Ar.ReadCount(12);
    for (int32 i = 0; i < Count && !Ar.IsError(); i++) {
        Ar.SkipBytes(4);
        SkipArray(Ar, 4);
        SkipArray(Ar, 4);
    }
}

}

namespace {

void SkipPS3StaticMeshData(FArchive& Ar) {
    SkipArray(Ar, 4);
    SkipArray(Ar, 4);
    for (int32 i = 0; i < 6; i++)
        SkipArray(Ar, 2);
}

void SerializeUE3Section(FArchive& Ar, FStaticMeshSection& Section, UObject*& OutMaterial) {
    bool bOldEnableCollision = false;
    Ar << OutMaterial << Section.bEnableCollision << bOldEnableCollision;
    if (Ar.UEVer() >= V3::AddedCastShadow)
        Ar << Section.bCastShadow;
    Ar << Section.FirstIndex << Section.NumTriangles << Section.MinVertexIndex << Section.MaxVertexIndex;
    if (Ar.UEVer() >= V3::STATICMESH_VERSION_16)
        Ar << Section.MaterialIndex;
    if (Ar.UEVer() >= V3::STATICMESH_FRAGMENTINDEX)
        SkipArray(Ar, 8);
    if (Ar.UEVer() < V3::ADDED_PLATFORMMESHDATA)
        return;
    uint8 bLoadPlatformData = 0;
    Ar << bLoadPlatformData;
    if (bLoadPlatformData != 0)
        SkipPS3StaticMeshData(Ar);
}

//! Before version 364 UE3 keeps the vertices in streams that CUE4Parse does not decode.
void SkipUE3VertexStreams(FArchive& Ar) {
    SkipArray(Ar, 16);
    if (Ar.UEVer() >= V3::USE_UMA_RESOURCE_ARRAY_MESH_DATA)
        SkipArray(Ar, 4);
    const int32 Count = Ar.ReadCount(4);
    for (int32 i = 0; i < Count && !Ar.IsError(); i++)
        SkipArray(Ar, 8);
}

}

void FStaticMeshLODResources::SerializeUE3VertexBuffers(FArchive& Ar) {
    const bool bSeparatePositions = Ar.UEVer() >= V3::SEPARATED_STATIC_MESH_POSITIONS;
    if (bSeparatePositions)
        VertexBuffers.PositionVertexBuffer.Serialize(Ar);
    TArray<FVector3f> Positions;
    TArray<FColor> Colors;
    VertexBuffers.StaticMeshVertexBuffer.SerializeUE3(Ar, Positions, Colors);
    if (!bSeparatePositions)
        VertexBuffers.PositionVertexBuffer.Init(std::move(Positions));
    if (Colors.Num() > 0)
        VertexBuffers.ColorVertexBuffer.Init(std::move(Colors));
    if (Ar.UEVer() >= V3::MovedColorFromUVItem) {
        if (Ar.UEVer() >= V3::MESH_PAINT_SYSTEM)
            VertexBuffers.ColorVertexBuffer.Serialize(Ar);
        if (Ar.UEVer() < V3::REMOVED_SHADOW_VOLUMES) {
            int32 Stride = 0, NumVertices = 0;
            Ar << Stride << NumVertices;
            if (NumVertices > 0)
                SkipBulkSerializedArray(Ar, 4);
        }
    }
    int32 NumVertices = 0;
    Ar << NumVertices;
}

void FStaticMeshLODResources::SerializeUE3Buffers(FArchive& Ar) {
    const bool bHasVertexBuffers = Ar.UEVer() >= V3::STATICMESH_VERTEXBUFFER_MERGE;
    if (bHasVertexBuffers)
        SerializeUE3VertexBuffers(Ar);
    else
        SkipUE3VertexStreams(Ar);
    IndexBuffer.Serialize(Ar);
    FRawStaticIndexBuffer Unused;
    //! APB Reloaded replaces the wireframe index buffer with 8 bytes of bulk data.
    if (Ar.GetGame() == EGame::GAME_APBReloaded)
        Ar.SkipBytes(8);
    else
        Unused.Serialize(Ar);
    if (Ar.UEVer() < V3::REMOVED_SHADOW_VOLUMES) {
        SkipBulkSerializedArray(Ar, 16);
        SkipArray(Ar, 1);
    }
    if (Ar.UEVer() > V3::CRACK_FREE_DISPLACEMENT_SUPPORT)
        Unused.Serialize(Ar);
    bHasBuffers = bHasVertexBuffers && !Ar.IsError();
}

void FStaticMeshLODResources::SerializeUE3(FArchive& Ar, TArray<UObject*>& OutSectionMaterials) {
    //! APB Reloaded replaces the raw triangles with 8 bytes.
    if (Ar.GetGame() == EGame::GAME_APBReloaded) {
        Ar.SkipBytes(8);
    } else if (Ar.UEVer() >= V3::AddedRawTriangles) {
        FByteBulkData RawTriangles;
        RawTriangles.Serialize(Ar);
    }
    const int32 SectionCount = Ar.ReadCount(4 * 7);
    Sections.Empty(SectionCount);
    OutSectionMaterials.Empty(SectionCount);
    for (int32 i = 0; i < SectionCount && !Ar.IsError(); i++)
        SerializeUE3Section(Ar, Sections[Sections.AddDefaulted()], OutSectionMaterials[OutSectionMaterials.Add(nullptr)]);
    if (Ar.IsError())
        return;
    SerializeUE3Buffers(Ar);
}

//! Final Fantasy VII Rebirth stores its real index buffer in a versioned byte array.
void FStaticMeshLODResources::SerializeFinalFantasy7RebirthIndices(FArchive& Ar) {
    Ar.SkipBytes(4);
    std::vector<std::byte> Packed(static_cast<std::size_t>(Ar.ReadCount(1)));
    Ar.Serialize(Packed.data(), static_cast<int64>(Packed.size()));
    if (Ar.IsError())
        return;
    Result<std::optional<FinalFantasy7RebirthIndexBuffer>> Decoded = decodeFinalFantasy7RebirthIndexBuffer(Packed);
    if (!Decoded) {
        Ar.SetError(Decoded.error().code, Decoded.error().where);
        return;
    }
    if (!*Decoded)
        return;
    const std::size_t Count = std::min<std::size_t>((*Decoded)->sectionTriangleCounts.size(), static_cast<std::size_t>(Sections.Num()));
    for (std::size_t i = 0; i < Count; i++)
        Sections[static_cast<int32>(i)].NumTriangles = (*Decoded)->sectionTriangleCounts[i];
    IndexBuffer.SetIndices((*Decoded)->indices);
}

void FStaticMeshLODResources::SerializeBuffers(FArchive& Ar) {
    FStripDataFlags StripFlags(Ar);
    VertexBuffers.PositionVertexBuffer.Serialize(Ar);
    VertexBuffers.StaticMeshVertexBuffer.Serialize(Ar);
    VertexBuffers.ColorVertexBuffer.Serialize(Ar);
    const EGame Game = Ar.GetGame();
    if (Game == EGame::GAME_RogueCompany) {
        FColorVertexBuffer UnusedColors;
        UnusedColors.Serialize(Ar);
    }
    if (Game == EGame::GAME_ThePathless)
        Ar.SkipBytes(20);
    IndexBuffer.Serialize(Ar);
    FRawStaticIndexBuffer Unused;
    if (!StripFlags.IsClassDataStripped(CDSF_ReversedIndexBuffer))
        Unused.Serialize(Ar);
    if (Game == EGame::GAME_OutlastTrials)
        Ar.SkipBytes(4);
    Unused.Serialize(Ar);
    if (!StripFlags.IsClassDataStripped(CDSF_ReversedIndexBuffer))
        Unused.Serialize(Ar);
    if (!StripFlags.IsEditorDataStripped())
        Unused.Serialize(Ar);
    if (HasTessellation(Ar) && !StripFlags.IsClassDataStripped(CDSF_AdjacencyData) && Game != EGame::GAME_GTATheTrilogyDefinitiveEdition
        && Game != EGame::GAME_FinalFantasy7Rebirth)
        Unused.Serialize(Ar);
    if (Game == EGame::GAME_OutlastTrials)
        Ar.SkipBytes(4);
    if (Game == EGame::GAME_ArenaBreakoutInfinite) {
        Unused.Serialize(Ar);
        Unused.Serialize(Ar);
    }
    if (Game == EGame::GAME_ArenaBreakoutMobile)
        SkipBulkArrays(Ar, 4);
    if (Game == EGame::GAME_TheFinals || Game == EGame::GAME_TheFinalsTencent || Game == EGame::GAME_ArcRaiders) {
        Unused.Serialize(Ar);
        Ar.SkipBytes(4);
    }
    if (Game == EGame::GAME_FinalFantasy7Rebirth)
        SerializeFinalFantasy7RebirthIndices(Ar);
    if (Ar.GetGame() >= EGame::GAME_UE4_25 && !StripFlags.IsClassDataStripped(CDSF_RayTracingResources)) {
        if (HasRayTracingRawDataHeader(Ar.GetGame()))
            Ar.SkipBytes(RayTracingRawDataHeaderSize);
        SkipBulkSerializedArray(Ar);
    }
    for (int32 i = 0; i < Sections.Num(); i++)
        SkipWeightedRandomSampler(Ar);
    SkipWeightedRandomSampler(Ar);
    bHasBuffers = !Ar.IsError();
}

void FStaticMeshLODResources::SerializeLegacyBuffers(FArchive& Ar, const FStripDataFlags& StripFlags) {
    const EGame Game = Ar.GetGame();
    if (Game == EGame::GAME_Abzu)
        Ar.SkipBytes(4);
    VertexBuffers.PositionVertexBuffer.Serialize(Ar);
    VertexBuffers.StaticMeshVertexBuffer.Serialize(Ar);
    if (Game == EGame::GAME_Borderlands3) {
        const int32 NumColorStreams = Ar.ReadCount(1);
        if (NumColorStreams > 0)
            VertexBuffers.ColorVertexBuffer.Serialize(Ar);
        for (int32 i = 1; i < NumColorStreams && !Ar.IsError(); i++) {
            FColorVertexBuffer UnusedColors;
            UnusedColors.Serialize(Ar);
        }
    } else {
        VertexBuffers.ColorVertexBuffer.Serialize(Ar);
    }
    IndexBuffer.Serialize(Ar);
    FRawStaticIndexBuffer Unused;
    if (Game == EGame::GAME_NarutotoBorutoShinobiStriker) {
        if (!StripFlags.IsClassDataStripped(CDSF_AdjacencyData))
            Unused.Serialize(Ar);
        for (int32 i = 0; i <= Sections.Num(); i++)
            SkipWeightedRandomSampler(Ar);
        bHasBuffers = !Ar.IsError();
        return;
    }
    //! PUBG strips all extra index buffers with flag bits 5 to 7.
    if (Game == EGame::GAME_PlayerUnknownsBattlegrounds && StripFlags.IsClassDataStripped(CDSF_StripIndexBuffers)) {
        SkipLegacySamplers(Ar, Sections.Num());
        bHasBuffers = !Ar.IsError();
        return;
    }
    const bool bReversed = Ar.UEVer() >= V4::SOUND_CONCURRENCY_PACKAGE && !StripFlags.IsClassDataStripped(CDSF_ReversedIndexBuffer);
    if (bReversed)
        Unused.Serialize(Ar);
    Unused.Serialize(Ar);
    if (bReversed)
        Unused.Serialize(Ar);
    if (Game == EGame::GAME_Abzu) {
        Ar.SkipBytes(4);
        SkipArray(Ar, 8);
        SkipArray(Ar, 4);
        SkipArray(Ar, 24);
        SkipArray(Ar, 4);
    }
    if (Ar.UEVer() >= V4::FTEXT_HISTORY && Ar.UEVer() < V4::RENAME_CROUCHMOVESCHARACTERDOWN)
        SkipDistanceField4(Ar);
    if (!StripFlags.IsEditorDataStripped())
        Unused.Serialize(Ar);
    if (!StripFlags.IsClassDataStripped(CDSF_AdjacencyData))
        Unused.Serialize(Ar);
    SkipLegacySamplers(Ar, Sections.Num());
    if (Game == EGame::GAME_SeaOfThieves)
        Ar.SkipBytes(17);
    bHasBuffers = !Ar.IsError();
}

void FStaticMeshLODResources::SerializeStreamedBuffers(FArchive& Ar) {
    FByteBulkData BulkData;
    BulkData.Serialize(Ar);
    if (BulkData.GetElementCount() <= 0)
        return;
    Result<std::vector<std::byte>> Bytes = BulkData.Read();
    if (!Bytes)
        return;
    FMemoryReaderView BufferAr(*Bytes);
    BufferAr.CopyStateFrom(Ar);
    SerializeBuffers(BufferAr);
    if (BufferAr.IsError())
        bHasBuffers = false;
}

void FStaticMeshLODResources::Serialize(FArchive& Ar) {
    const EGame Game = Ar.GetGame();
    FStripDataFlags StripFlags(Ar);
    if (Game == EGame::GAME_TheDivisionResurgence)
        Ar.SkipBytes(4);
    Ar << Sections;
    if (Game >= EGame::GAME_UE5_6)
        Ar << SourceMeshBounds.emplace();
    Ar << MaxDeviation;
    if (Game == EGame::GAME_ThePathless || Game == EGame::GAME_ARKSurvivalAscended || Game == EGame::GAME_MonsterHunterOutlanders)
        Ar.SkipBytes(4);
    if (Game == EGame::GAME_NeedForSpeedMobile) {
        SkipArray(Ar, 36);
        SkipArray(Ar, 28);
        Ar.SkipBytes(8);
    }
    if (Ar.IsError())
        return;
    if (Game < EGame::GAME_UE4_23) {
        if (!StripFlags.IsAudioVisualDataStripped() && !StripFlags.IsClassDataStripped(CDSF_MinLodData))
            SerializeLegacyBuffers(Ar, StripFlags);
        return;
    }
    if (Game == EGame::GAME_ArenaBreakoutMobile)
        SkipArray(Ar, 28);
    if (Game != EGame::GAME_Splitgate)
        Ar << bIsLODCookedOut;
    Ar << bBuffersInlined;
    if (Game == EGame::GAME_RogueCompany)
        bBuffersInlined = true;
    if (Game == EGame::GAME_LordOfMysteries)
        Ar.SkipBytes(4);
    if (Ar.IsError() || StripFlags.IsAudioVisualDataStripped() || bIsLODCookedOut)
        return;
    if (Game >= EGame::GAME_UE5_5 || Game == EGame::GAME_MetalGearSolidDelta || Game == EGame::GAME_SilverPalace) {
        bool bHasRayTracingGeometry = false;
        Ar << bHasRayTracingGeometry;
    }
    if (bBuffersInlined) {
        SerializeBuffers(Ar);
        SkipInlinedGameData(Ar, Sections);
    } else {
        SerializeStreamedBuffers(Ar);
        if (Game == EGame::GAME_HonorofKingsWorld) {
            Ar.SkipBytes(8);
            int32 Size = 0;
            Ar << Size;
            Ar.SkipBytes(Size == 32 ? 64 : 40);
        }
        Ar.SkipBytes(8 + 4 * 4 + 2 * 4 + 2 * 4 + 5 * 2 * 4);
        if (HasTessellation(Ar))
            Ar.SkipBytes(2 * 4);
        Ar.SkipBytes((HasRayTracingRawDataHeader(Game) ? RayTracingRawDataHeaderSize : 0) + GetStreamedGameDataSize(Game));
    }
    Ar.SkipBytes(12);
    if (Game == EGame::GAME_StarWarsJediSurvivor || Game == EGame::GAME_TheFinals || Game == EGame::GAME_TheFinalsTencent || Game == EGame::GAME_ArcRaiders)
        Ar.SkipBytes(4);
    if (Game == EGame::GAME_NeedForSpeedMobile)
        SkipNeedForSpeedMobileBufferData(Ar);
}

bool FStaticMeshLODResources::SerializeDeadIsland2(FArchive& Ar) {
    FStripDataFlags StripFlags(Ar);
    Ar << Sections << MaxDeviation;
    Ar.SkipBytes(4);
    bool bHasPlatformLODs = false;
    Ar << bHasPlatformLODs;
    if (bHasPlatformLODs) {
        bool bPlatformLODs = false;
        Ar << bPlatformLODs;
        return true;
    }
    Ar << bBuffersInlined;
    if (Ar.IsError() || StripFlags.IsAudioVisualDataStripped())
        return false;
    if (bBuffersInlined) {
        SerializeBuffers(Ar);
        Ar.SkipBytes(4);
    } else {
        SerializeStreamedBuffers(Ar);
        Ar.SkipBytes(8 + 4 * 4 + 2 * 4 + 2 * 4 + 5 * 2 * 4);
        if (HasTessellation(Ar))
            Ar.SkipBytes(2 * 4);
    }
    Ar.SkipBytes(12);
    return false;
}

void FStaticMeshRenderData::SerializeDistanceFields(FArchive& Ar) {
    if (Ar.UEVer() < V4::RENAME_CROUCHMOVESCHARACTERDOWN)
        return;
    if (Ar.UEVer() >= V4::RENAME_WIDGET_VISIBILITY) {
        FStripDataFlags StripFlags(Ar);
        if (StripFlags.IsAudioVisualDataStripped())
            return;
        if (Ar.GetGame() >= EGame::GAME_UE4_21 && StripFlags.IsClassDataStripped(1))
            return;
    }
    const EGame Game = Ar.GetGame();
    const bool bDistanceField5 = Game >= EGame::GAME_UE5_0 || Game == EGame::GAME_TerminullBrigade || Game == EGame::GAME_WutheringWaves;
    const bool bEmbark = Game == EGame::GAME_TheFinals || Game == EGame::GAME_TheFinalsTencent || Game == EGame::GAME_ArcRaiders;
    for (int32 i = 0; i < LODResources.Num() && !Ar.IsError(); i++) {
        bool bValid = false;
        Ar << bValid;
        if (bValid && bDistanceField5)
            SkipDistanceField5(Ar);
        else if (bValid)
            SkipDistanceField4(Ar);
        if (!bEmbark)
            continue;
        const int32 Count = Ar.ReadCount(1);
        for (int32 Index = 0; Index < Count && !Ar.IsError(); Index++)
            SkipDistanceField5(Ar);
    }
}

namespace {

//! Bytes that games add before the LODs of the static mesh render data.
void SkipLeadingRenderData(FArchive& Ar) {
    switch (Ar.GetGame()) {
    case EGame::GAME_HYENAS:
        Ar.SkipBytes(1);
        return;
    case EGame::GAME_DuneAwakening:
    case EGame::GAME_Squad:
        Ar.SkipBytes(4);
        return;
    case EGame::GAME_DaysGone: {
        int32 Count = 0;
        Ar << Count;
        Ar.SkipBytes(static_cast<int64>(Count) * 4 + 4);
        return;
    }
    default:
        return;
    }
}

//! Arena Breakout Infinite adds a signed distance field block after the distance fields.
void SkipArenaBreakoutInfiniteData(FArchive& Ar, int32 LODCount) {
    FStripDataFlags StripFlags(Ar);
    bool bHasData = false;
    Ar << bHasData;
    if (!bHasData)
        return;
    FBox Bounds;
    Ar << Bounds;
    Ar.SkipBytes(4 + 3 * 56);
    SkipArray(Ar, 1);
    for (int32 Index = 0; Index < LODCount && !Ar.IsError(); Index++) {
        int32 Flags = 0;
        Ar << Flags;
        if (Flags == 0)
            continue;
        FByteBulkData BulkData;
        BulkData.Serialize(Ar);
    }
}

int32 GetScreenSizeCount(EGame Game) {
    if (Game == EGame::GAME_FragPunk || Game == EGame::GAME_RocoKingdomWorld)
        return 16;
    if (Game == EGame::GAME_Stalker2)
        return 14;
    if (Game == EGame::GAME_TheBloodofDawnwalker)
        return 2;
    return Game >= EGame::GAME_UE4_9 ? 8 : 4;
}

//! Borderlands 3 adds per-LOD flags after the screen sizes.
void SkipBorderlands3Data(FArchive& Ar) {
    const int32 Count = Ar.ReadCount(1);
    for (int32 Index = 0; Index < Count && !Ar.IsError(); Index++) {
        uint8 FlagCount = 0;
        Ar << FlagCount;
        Ar.SkipBytes(static_cast<int64>(FlagCount) * 12);
    }
}

}

//! Game for Peace and We Happy Few keep each LOD in its own bulk data.
void FStaticMeshRenderData::SerializeStreamableLODs(FArchive& Ar) {
    if (Ar.GetGame() == EGame::GAME_WeHappyFew)
        Ar.SkipBytes(4);
    const int32 LODCount = Ar.ReadCount(16);
    LODResources.Empty(LODCount);
    for (int32 i = 0; i < LODCount && !Ar.IsError(); i++) {
        FStaticMeshLODResources& LOD = LODResources[LODResources.AddDefaulted()];
        FByteBulkData BulkData;
        BulkData.Serialize(Ar);
        if (Ar.IsError() || BulkData.GetElementCount() <= 0)
            continue;
        Result<std::vector<std::byte>> Bytes = BulkData.Read();
        if (!Bytes) {
            ReportLoadProblem("staticmesh.lod_bulk_unreadable", FString(std::to_string(i)));
            continue;
        }
        FMemoryReaderView LODAr(*Bytes);
        LODAr.CopyStateFrom(Ar);
        LOD.Serialize(LODAr);
        if (LODAr.IsError())
            ReportLoadProblem("staticmesh.lod_bulk_invalid", FString(std::to_string(i)));
    }
}

namespace {

void TransformPositions(FPositionVertexBuffer& Buffer, const FVector& Scale, const FVector& Offset) {
    TArray<FVector3f> Positions = Buffer.GetVertexData();
    for (FVector3f& Position : Positions) {
        Position.X = static_cast<float>(Position.X * Scale.X + Offset.X);
        Position.Y = static_cast<float>(Position.Y * Scale.Y + Offset.Y);
        Position.Z = static_cast<float>(Position.Z * Scale.Z + Offset.Z);
    }
    Buffer.Init(std::move(Positions));
}

//! Roco Kingdom: World stores normalized positions of 8 bytes relative to the bounds.
void ScaleRocoKingdomWorldPositions(TArray<FStaticMeshLODResources>& LODResources, const FBoxSphereBounds& Bounds) {
    for (FStaticMeshLODResources& LOD : LODResources)
        if (LOD.VertexBuffers.PositionVertexBuffer.GetStride() == 8)
            TransformPositions(LOD.VertexBuffers.PositionVertexBuffer, Bounds.BoxExtent, Bounds.Origin);
}

//! Days Gone stores quantized positions relative to the minimum of the bounds.
void ScaleDaysGonePositions(FArchive& Ar, TArray<FStaticMeshLODResources>& LODResources, const FBoxSphereBounds& Bounds) {
    const FVector Offset = Bounds.Origin - Bounds.BoxExtent;
    for (FStaticMeshLODResources& LOD : LODResources) {
        FPositionVertexBuffer& Buffer = LOD.VertexBuffers.PositionVertexBuffer;
        double Factor = 0;
        switch (Buffer.GetStride()) {
        case 4:
            Factor = 2.0f / 1024;
            break;
        case 8:
            Factor = 2.0f / 65535;
            break;
        case 12:
            Factor = 1;
            break;
        default:
            Ar.SetError(ErrorCode::InvalidData, "FStaticMeshRenderData.DaysGone");
            return;
        }
        TransformPositions(Buffer, Bounds.BoxExtent * Factor, Offset);
    }
}

}

namespace {

void SerializeLODResources(FArchive& Ar, TArray<FStaticMeshLODResources>& LODResources) {
    const int32 LODCount = Ar.ReadCount(16);
    LODResources.Empty(LODCount);
    for (int32 i = 0; i < LODCount && !Ar.IsError(); i++)
        LODResources[LODResources.AddDefaulted()].Serialize(Ar);
}

void SkipNestedArrays(FArchive& Ar, int32 ElementSize) {
    const int32 Count = Ar.ReadCount(4);
    for (int32 i = 0; i < Count && !Ar.IsError(); i++)
        SkipArray(Ar, ElementSize);
}

//! Delta Force adds arrays of its own to the Nanite resources of its UE 4.27 static meshes.
void SkipDeltaForceNaniteResources(FArchive& Ar) {
    constexpr uint32 StreamingDataInDDC = 0x4;
    FStripDataFlags StripFlags(Ar);
    if (StripFlags.IsAudioVisualDataStripped())
        return;
    uint32 ResourceFlags = 0;
    Ar << ResourceFlags;
    if ((ResourceFlags & StreamingDataInDDC) == 0) {
        FByteBulkData StreamablePages;
        StreamablePages.Serialize(Ar);
    }
    for (const int32 ElementSize : {1, 20, 224, 4, 2, 48, 4, 16, 4})
        SkipArray(Ar, ElementSize);
    FBoxSphereBounds MeshBounds;
    Ar << MeshBounds;
    SkipArray(Ar, 2);
    Ar.SkipBytes(5 * 4 + 2 * 2 + 4 + 8);
    for (const int32 ElementSize : {12, 4, 8, 16, 4})
        SkipNestedArrays(Ar, ElementSize);
    SkipArray(Ar, 4);
    Ar.SkipBytes(8);
    SkipArray(Ar, 4);
}

void SkipDeltaForceCardRepresentations(FArchive& Ar, int32 LODCount) {
    FStripDataFlags StripFlags(Ar);
    if (StripFlags.IsAudioVisualDataStripped() || StripFlags.IsClassDataStripped(2))
        return;
    for (int32 i = 0; i < LODCount && !Ar.IsError(); i++) {
        bool bValid = false;
        Ar << bValid;
        if (!bValid)
            continue;
        FBox Bounds;
        bool bMostlyTwoSided = false;
        Ar << Bounds << bMostlyTwoSided;
        SkipArray(Ar, 5 * 12 + 1);
    }
}

void SkipDeltaForceDistanceFields(FArchive& Ar, int32 LODCount) {
    FStripDataFlags StripFlags(Ar);
    if (StripFlags.IsAudioVisualDataStripped() || StripFlags.IsClassDataStripped(1))
        return;
    for (int32 i = 0; i < LODCount && !Ar.IsError(); i++) {
        bool bValid = false;
        Ar << bValid;
        if (bValid)
            SkipDistanceField5(Ar);
    }
}

}

//! Delta Force writes ray tracing and fallback LODs after the LODs and a fixed set of fields after them.
void FStaticMeshRenderData::SerializeDeltaForce(FArchive& Ar) {
    SerializeLODResources(Ar, LODResources);
    TArray<FStaticMeshLODResources> RayTracingLODs;
    SerializeLODResources(Ar, RayTracingLODs);
    TArray<FStaticMeshLODResources> FallbackLODs;
    SerializeLODResources(Ar, FallbackLODs);
    Ar << NumInlinedLODs;
    SkipDeltaForceNaniteResources(Ar);
    SkipDeltaForceCardRepresentations(Ar, LODResources.Num());
    SkipDeltaForceDistanceFields(Ar, LODResources.Num());
    bool bCustom = false;
    Ar << Bounds << bLODsShareStaticLighting << bCustom;
    for (float& Size : ScreenSize) {
        bool bCooked = false;
        Ar << bCooked << Size;
    }
}

//! Dead Island 2 counts the platform LODs with the LODs and keeps the last platform LOD of each LOD.
void FStaticMeshRenderData::SerializeDeadIsland2(FArchive& Ar) {
    constexpr int32 PlatformLODCount = 3;
    const int32 RecordCount = Ar.ReadCount(16);
    LODResources.Empty(RecordCount);
    for (int32 Record = 0; Record < RecordCount && !Ar.IsError();) {
        FStaticMeshLODResources LOD;
        const bool bHasPlatformLODs = LOD.SerializeDeadIsland2(Ar);
        Record++;
        for (int32 i = 0; bHasPlatformLODs && i < PlatformLODCount && Record < RecordCount && !Ar.IsError(); i++, Record++) {
            LOD = FStaticMeshLODResources();
            LOD.SerializeDeadIsland2(Ar);
        }
        LODResources.Add(std::move(LOD));
    }
    Ar << NumInlinedLODs;
    FStripDataFlags StripFlags(Ar);
    if (!StripFlags.IsAudioVisualDataStripped() && !StripFlags.IsClassDataStripped(1)) {
        bool bValid = false;
        Ar << bValid;
        if (bValid)
            SkipDistanceField4(Ar);
    }
    Ar << Bounds;
    if (!Ar.CustomVerAtLeast(FRenderingObjectVersion::GUID, FRenderingObjectVersion::TextureStreamingMeshUVChannelData, EGame::GAME_UE4_14))
        Ar.SkipBytes(4 * MaxStreamingTexCoords + 4);
    for (float& Size : ScreenSize) {
        bool bCooked = false;
        Ar << bCooked << Size;
    }
}

//! Undawn and PUBG Lite keep each LOD in its own bulk data, or inline when the bulk data is empty.
void FStaticMeshRenderData::SerializeUndawnLODs(FArchive& Ar) {
    const int32 LODCount = Ar.ReadCount(16);
    LODResources.Empty(LODCount);
    for (int32 i = 0; i < LODCount && !Ar.IsError(); i++) {
        FStaticMeshLODResources& LOD = LODResources[LODResources.AddDefaulted()];
        const int64 SavedPos = Ar.Tell();
        FByteBulkData BulkData;
        BulkData.Serialize(Ar);
        if (Ar.IsError())
            return;
        if (BulkData.GetElementCount() > 0) {
            Result<std::vector<std::byte>> Bytes = BulkData.Read();
            if (Bytes && !Bytes->empty()) {
                FMemoryReaderView LODAr(*Bytes);
                LODAr.CopyStateFrom(Ar);
                LOD.Serialize(LODAr);
                if (LODAr.IsError())
                    ReportLoadProblem("staticmesh.lod_bulk_invalid", FString(std::to_string(i)));
                continue;
            }
        }
        Ar.Seek(SavedPos);
        LOD.Serialize(Ar);
    }
}

void FStaticMeshRenderData::Serialize(FArchive& Ar, bool bStreamableLODs) {
    const EGame Game = Ar.GetGame();
    //! Desktop games with this setting also save the lowest LOD of the mobile platforms.
    if (IsConsoleVariableEnabled("r.StaticMesh.KeepMobileMinLODSettingOnDesktop"))
        Ar.SkipBytes(sizeof(int32));
    if (Game == EGame::GAME_DeadIsland2) {
        SerializeDeadIsland2(Ar);
        return;
    }
    if (Game == EGame::GAME_DeltaForce) {
        SerializeDeltaForce(Ar);
        return;
    }
    if (bStreamableLODs) {
        SerializeStreamableLODs(Ar);
        if (Game == EGame::GAME_WeHappyFew) {
            Ar << Bounds;
            Ar << bLODsShareStaticLighting;
            Ar.SkipBytes(40);
            for (float& Size : ScreenSize)
                Ar << Size;
            Ar.SkipBytes(4);
            return;
        }
        SerializeDistanceFields(Ar);
        Ar << Bounds << bLODsShareStaticLighting;
        for (float& Size : ScreenSize)
            Ar << Size;
        return;
    }
    if (Game == EGame::GAME_TonyHawkProSkater34) {
        bool bHasRenderData = false;
        Ar << bHasRenderData;
        if (!bHasRenderData)
            return;
    }
    SkipLeadingRenderData(Ar);
    if (Game == EGame::GAME_Undawn || Game == EGame::GAME_PUBGLite)
        SerializeUndawnLODs(Ar);
    else
        SerializeLODResources(Ar, LODResources);
    if (Game >= EGame::GAME_UE4_23)
        Ar << NumInlinedLODs;
    if (Game >= EGame::GAME_UE5_0) {
        NaniteResources.Serialize(Ar);
        if (Game >= EGame::GAME_UE5_5 || Game == EGame::GAME_SilverPalace) {
            bool bHasRayTracingProxy = false;
            Ar << bHasRayTracingProxy;
            if (bHasRayTracingProxy)
                SkipStaticMeshRayTracingProxy(Ar);
        }
        FStripDataFlags CardFlags(Ar);
        if (!CardFlags.IsAudioVisualDataStripped() && !CardFlags.IsClassDataStripped(2))
            for (int32 i = 0; i < LODResources.Num() && !Ar.IsError(); i++) {
                bool bValid = false;
                Ar << bValid;
                if (bValid)
                    SkipCardRepresentation(Ar);
            }
    }
    if (Game == EGame::GAME_HonorofKingsWorld && HasHonorofKingsWorldSectionData(LODResources)) {
        const int32 Count = Ar.ReadCount(4);
        for (int32 i = 0; i < Count && !Ar.IsError(); i++)
            SkipArray(Ar, 41);
    }
    SerializeDistanceFields(Ar);
    if (Game == EGame::GAME_ArenaBreakoutInfinite)
        SkipArenaBreakoutInfiniteData(Ar, LODResources.Num());
    Ar << Bounds;
    for (FStaticMeshLODResources& LOD : LODResources)
        LOD.VertexBuffers.PositionVertexBuffer.ApplyBounds(Bounds);
    if (Game == EGame::GAME_RocoKingdomWorld)
        ScaleRocoKingdomWorldPositions(LODResources, Bounds);
    //! UE 4.15 does not write bLODsShareStaticLighting.
    if (Game < EGame::GAME_UE4_15 || Game >= EGame::GAME_UE4_16) {
        if (Game >= EGame::GAME_UE5_6 || Game == EGame::GAME_GrayZoneWarfare || Game == EGame::GAME_HighOnLife2 || Game == EGame::GAME_Gothic1Remake
            || Game == EGame::GAME_TheBloodofDawnwalker) {
            uint8 RenderDataFlags = 0;
            Ar << RenderDataFlags;
            bLODsShareStaticLighting = (RenderDataFlags & 1) != 0;
        } else {
            Ar << bLODsShareStaticLighting;
        }
    }
    if (Game < EGame::GAME_UE4_14 || Game == EGame::GAME_DeltaForceMobile) {
        bool bReducedBySimplygon = false;
        Ar << bReducedBySimplygon;
    }
    //! Abzu streams four UV sets instead of eight.
    if (!Ar.CustomVerAtLeast(FRenderingObjectVersion::GUID, FRenderingObjectVersion::TextureStreamingMeshUVChannelData, EGame::GAME_UE4_14))
        Ar.SkipBytes(4 * (Game == EGame::GAME_Abzu ? 4 : MaxStreamingTexCoords) + 4);
    if (Game == EGame::GAME_DeadzoneRogue)
        Ar.SkipBytes(4);
    if (Game == EGame::GAME_InfinityNikki || Game == EGame::GAME_RogueCompany)
        Ar.SkipBytes(8);
    const int32 ScreenSizeCount = GetScreenSizeCount(Game);
    for (int32 i = 0; i < ScreenSizeCount; i++) {
        FPerPlatformFloat Size;
        if (Game >= EGame::GAME_UE4_20)
            Ar << Size;
        else
            Ar << Size.Default;
        if (i < static_cast<int32>(std::size(ScreenSize)))
            ScreenSize[i] = Size.Default;
        if (Game == EGame::GAME_HogwartsLegacy)
            Ar.SkipBytes(8);
        if (Game == EGame::GAME_VisionsofMana || Game == EGame::GAME_ValorantSource)
            Ar.SkipBytes(4);
    }
    if (Game == EGame::GAME_Borderlands3)
        SkipBorderlands3Data(Ar);
    if (Game == EGame::GAME_DaysGone)
        ScaleDaysGonePositions(Ar, LODResources, Bounds);
    if (Game >= EGame::GAME_UE5_4)
        FStripDataFlags RayTracingFlags(Ar);
}

FArchive& operator<<(FArchive& Ar, FStaticMaterial& Material) {
    UObject* Interface = nullptr;
    Ar << Interface << Material.MaterialSlotName;
    if (Ar.CustomVerAtLeast(FRenderingObjectVersion::GUID, FRenderingObjectVersion::TextureStreamingMeshUVChannelData, EGame::GAME_UE4_14))
        Ar << Material.UVChannelData;
    Material.MaterialInterface = Cast<UMaterialInterface>(Interface);
    if (Ar.CustomVerAtLeast(FFortniteMainBranchObjectVersion::GUID, FFortniteMainBranchObjectVersion::MeshMaterialSlotOverlayMaterialAdded,
                            EGame::GAME_UE5_6)) {
        UObject* Overlay = nullptr;
        Ar << Overlay;
        Material.OverlayMaterialInterface = Cast<UMaterialInterface>(Overlay);
    }
    if (Ar.GetGame() == EGame::GAME_FragPunk || Ar.GetGame() == EGame::GAME_WorldofJadeDynasty || Ar.GetGame() == EGame::GAME_SleeplessWilds)
        Ar.SkipBytes(4);
    return Ar;
}

FArchive& operator<<(FArchive& Ar, FMeshUVChannelInfo& Info) {
    Ar << Info.bInitialized << Info.bOverrideDensities;
    for (float& Density : Info.LocalUVDensities)
        Ar << Density;
    return Ar;
}

void UStaticMesh::SkipOccluderData(FArchive& Ar) {
    bool bHasOccluderData = false;
    Ar << bHasOccluderData;
    if (!bHasOccluderData)
        return;
    switch (Ar.GetGame()) {
    case EGame::GAME_FragPunk: {
        bool bHasData = false;
        Ar << bHasData;
        if (bHasData)
            SkipBulkArrays(Ar, 3);
        return;
    }
    case EGame::GAME_CrystalOfAtlan:
    case EGame::GAME_GangstarMirageCity:
    case EGame::GAME_RocoKingdomWorld:
        SkipBulkArrays(Ar, 3);
        return;
    case EGame::GAME_NeedForSpeedMobile:
        SkipBulkArrays(Ar, 3);
        SkipNeedForSpeedMobileBufferData(Ar);
        return;
    case EGame::GAME_ArenaBreakoutMobile:
    case EGame::GAME_DeltaForceMobile:
    case EGame::GAME_ValorantSource:
        SkipBulkArrays(Ar, 2);
        return;
    case EGame::GAME_PUBGNewState:
        SkipBulkArrays(Ar, 2);
        Ar.SkipBytes(4);
        return;
    case EGame::GAME_Farlight84: {
        SkipBulkArrays(Ar, 2);
        const int32 Count = Ar.ReadCount(8);
        for (int32 Index = 0; Index < Count && !Ar.IsError(); Index++)
            SkipBulkArrays(Ar, 2);
        return;
    }
    case EGame::GAME_HonorofKingsWorld:
        SkipBulkArrays(Ar, 1);
        return;
    default:
        SkipArray(Ar, 12);
        SkipArray(Ar, 2);
        return;
    }
}

namespace {

//! Bytes that games add after the materials of a static mesh.
void SkipTrailingGameData(FArchive& Ar) {
    switch (Ar.GetGame()) {
    case EGame::GAME_OutlastTrials:
        Ar.SkipBytes(1);
        return;
    case EGame::GAME_Farlight84:
    case EGame::GAME_DuneAwakening:
    case EGame::GAME_TheVanishingofEthanCarter:
        Ar.SkipBytes(4);
        return;
    case EGame::GAME_DaysGone: {
        int32 Count = 0;
        Ar << Count;
        Ar.SkipBytes(static_cast<int64>(Count) * 4 + 4);
        return;
    }
    case EGame::GAME_GangstarMirageCity:
        Ar.SkipBytes(4);
        for (const int32 ElementSize : {4, 28, 4, 4, 2})
            SkipArray(Ar, ElementSize);
        Ar.SkipBytes(20);
        return;
    default:
        return;
    }
}

//! Bytes that games add after the occluder data of a static mesh.
void SkipOccluderGameData(FArchive& Ar) {
    bool bHasData = false;
    switch (Ar.GetGame()) {
    case EGame::GAME_FateTrigger:
    case EGame::GAME_GhostsofTabor:
    case EGame::GAME_Aion2:
    case EGame::GAME_Bringer:
        Ar.SkipBytes(4);
        return;
    case EGame::GAME_TheFinals:
    case EGame::GAME_TheFinalsTencent:
    case EGame::GAME_ArcRaiders:
        Ar << bHasData;
        if (bHasData)
            SkipBulkArrays(Ar, 5);
        return;
    case EGame::GAME_ValorantSource: {
        Ar << bHasData;
        if (!bHasData)
            return;
        const int32 Count = Ar.ReadCount(68);
        for (int32 i = 0; i < Count && !Ar.IsError(); i++) {
            Ar.SkipBytes(64);
            SkipArray(Ar, 16);
        }
        SkipArray(Ar, 12);
        return;
    }
    case EGame::GAME_PUBGLite:
        Ar << bHasData;
        if (bHasData)
            SkipBulkArrays(Ar, 2);
        return;
    default:
        return;
    }
}

}

void UStaticMesh::Serialize(FArchive& Ar) {
    const EGame Game = Ar.GetGame();
    if (Game == EGame::GAME_WorldofJadeDynasty)
        Ar.SkipBytes(12);
    Super::Serialize(Ar);
    if (Ar.IsError())
        return;
    if (Game < EGame::GAME_UE4_0) {
        SerializeUE3(Ar);
        return;
    }
    FStripDataFlags StripFlags(Ar);
    bool bCooked = false;
    Ar << bCooked;
    UObject* BodySetupObject = nullptr;
    if (Game == EGame::GAME_WutheringWaves && GetLoadedBoolPropertyValue(Ar, this, FName("bUseStandaloneBodySetup")))
        BodySetupObject = GetLoadedObjectPropertyValue(Ar, this, FName("StandaloneBodySetup"));
    else if (Game != EGame::GAME_GhostwireTokyo || FindLoadedPropertyValue(Ar, GetClass(), this, FName("bTngUseBodySetup")).Property == nullptr)
        Ar << BodySetupObject;
    BodySetup = reinterpret_cast<UBodySetup*>(BodySetupObject);
    if (Ar.UEVer() >= V4::STATIC_MESH_STORE_NAV_COLLISION && Game != EGame::GAME_GearsOfWar4 && Game != EGame::GAME_TEKKEN7 && Game != EGame::GAME_Farlight84
        && Game != EGame::GAME_GhostwireTokyo) {
        UObject* NavCollisionObject = nullptr;
        Ar << NavCollisionObject;
        NavCollision = Cast<UNavCollisionBase>(NavCollisionObject);
    }
    if (!StripFlags.IsEditorDataStripped()) {
        Ar.SetError(ErrorCode::UnsupportedVersion, "UStaticMesh.EditorData");
        return;
    }
    Ar << LightingGuid;
    TArray<UObject*> SocketObjects;
    Ar << SocketObjects;
    Sockets.Empty(SocketObjects.Num());
    for (UObject* Socket : SocketObjects)
        Sockets.Add(Cast<UStaticMeshSocket>(Socket));
    if (bCooked) {
        const bool bStreamableLODs =
            Game == EGame::GAME_WeHappyFew || (Game == EGame::GAME_GameForPeace && GetLoadedBoolPropertyValue(Ar, this, FName("bIsStreamable")));
        RenderData = std::make_unique<FStaticMeshRenderData>();
        RenderData->Serialize(Ar, bStreamableLODs);
        if (Ar.IsError())
            return;
    }
    if (Game == EGame::GAME_WutheringWaves && GetLoadedBoolPropertyValue(Ar, this, FName("bUseKuroLODDistance"))) {
        bool bHasKuroLODDistance = false;
        Ar << bHasKuroLODDistance;
        //! Eight per-platform floats.
        if (bHasKuroLODDistance)
            Ar.SkipBytes(64);
    }
    if (Game == EGame::GAME_RocoKingdomWorld || Game == EGame::GAME_SilverPalace)
        Ar.SkipBytes(4);
    //! Dream Star removed the occluder data.
    if (bCooked && Game >= EGame::GAME_UE4_20 && Game < EGame::GAME_UE5_0 && Game != EGame::GAME_DreamStar)
        SkipOccluderData(Ar);
    SkipOccluderGameData(Ar);
    if (Ar.UEVer() >= V4::SPEEDTREE_STATICMESH)
        Ar << bHasSpeedTreeWind;
    if (bHasSpeedTreeWind) {
        Ar.Seek(Ar.TotalSize());
        return;
    }
    if (Game < EGame::GAME_UE4_14) {
        ConvertLegacyMaterials();
        return;
    }
    if (Ar.CustomVerAtLeast(FEditorObjectVersion::GUID, FEditorObjectVersion::RefactorMeshEditorMaterials, EGame::GAME_UE4_14)) {
        if (Game == EGame::GAME_MonsterHunterOutlanders)
            Ar.SkipBytes(4);
        Ar << StaticMaterials;
    }
    //! Tamas: Shadowveil writes the static materials twice and uses the second list.
    if (Game == EGame::GAME_TamasShadowveil)
        Ar << StaticMaterials;
    SkipTrailingGameData(Ar);
}

namespace {

void SkipUE3CollisionData(FArchive& Ar) {
    const bool bShortCollisionData = Ar.UEVer() < V3::DeprecatedShortProperties || Ar.UEVer() > V3::CLEANUP_SOUNDNODEWAVE;
    //! Dishonored keeps the kDOP nodes of the format before version 770.
    if (Ar.UEVer() < V3::COMPACTKDOPSTATICMESH || Ar.GetGame() == EGame::GAME_Dishonored) {
        SkipBulkSerializedArray(Ar, 24 + 4 + (bShortCollisionData ? 4 : 8));
    } else {
        Ar.SkipBytes(24);
        SkipBulkSerializedArray(Ar, 6);
    }
    SkipBulkSerializedArray(Ar, bShortCollisionData ? 8 : 16);
}

}

void UStaticMesh::SkipUE3SourceData(FArchive& Ar) {
    bool bHaveSourceData = false;
    Ar << bHaveSourceData;
    if (bHaveSourceData) {
        FStaticMeshLODResources SourceData;
        TArray<UObject*> SourceMaterials;
        SourceData.SerializeUE3(Ar, SourceMaterials);
    }
    if (Ar.UEVer() < V3::STORE_MESH_OPTIMIZATION_SETTINGS)
        SkipArray(Ar, 4);
    else
        SkipArray(Ar, Ar.UEVer() < V3::ADDED_EXTRA_MESH_OPTIMIZATION_SETTINGS ? 7 : 24);
    bool bHasBeenSimplified = false;
    Ar << bHasBeenSimplified;
}

int32 UStaticMesh::AddUE3Material(UMaterialInterface* Material) {
    FStaticMaterial& StaticMaterial = StaticMaterials.Emplace_GetRef();
    StaticMaterial.MaterialInterface = Material;
    StaticMaterial.MaterialSlotName = Material != nullptr ? Material->GetFName() : NAME_None;
    return StaticMaterials.Num() - 1;
}

//! UE3 keeps the material in each section; a component overrides them by the section index of the first LOD.
void UStaticMesh::AssignUE3Materials(TArray<FStaticMeshSection>& Sections, const TArray<UObject*>& SectionMaterials, bool bFirstLOD) {
    for (int32 i = 0; i < Sections.Num(); i++) {
        UMaterialInterface* Material = Cast<UMaterialInterface>(SectionMaterials[i]);
        Sections[i].MaterialIndex = INDEX_NONE;
        for (int32 Index = 0; !bFirstLOD && Index < StaticMaterials.Num() && Sections[i].MaterialIndex == INDEX_NONE; Index++)
            if (StaticMaterials[Index].MaterialInterface == Material)
                Sections[i].MaterialIndex = Index;
        if (Sections[i].MaterialIndex == INDEX_NONE)
            Sections[i].MaterialIndex = AddUE3Material(Material);
    }
}

void UStaticMesh::SerializeUE3LODs(FArchive& Ar) {
    const int32 LODCount = Ar.ReadCount(16);
    RenderData->LODResources.Empty(LODCount);
    TArray<UObject*> SectionMaterials;
    for (int32 i = 0; i < LODCount && !Ar.IsError(); i++) {
        FStaticMeshLODResources& LOD = RenderData->LODResources[RenderData->LODResources.AddDefaulted()];
        LOD.SerializeUE3(Ar, SectionMaterials);
        AssignUE3Materials(LOD.Sections, SectionMaterials, i == 0);
    }
}

void UStaticMesh::SerializeUE3(FArchive& Ar) {
    const EGame Game = Ar.GetGame();
    RenderData = std::make_unique<FStaticMeshRenderData>();
    Ar << RenderData->Bounds;
    UObject* BodySetupObject = nullptr;
    Ar << BodySetupObject;
    BodySetup = reinterpret_cast<UBodySetup*>(BodySetupObject);
    if (Ar.UEVer() < V3::REMOVE_STATICMESH_COLLISIONMODEL) {
        UObject* CollisionModel = nullptr;
        Ar << CollisionModel;
    }
    SkipUE3CollisionData(Ar);
    int32 InternalVersion = 0;
    Ar << InternalVersion;
    //! Version 17 of the static mesh adds the content tags.
    if (InternalVersion >= 17 && Ar.UEVer() < V3::REMOVED_LEGACY_CONTENT_TAGS) {
        TArray<FName> ContentTags;
        Ar << ContentTags;
    }
    if (Ar.UEVer() >= V3::STATIC_MESH_SOURCE_DATA_COPY)
        SkipUE3SourceData(Ar);
    if (Ar.UEVer() >= V3::TAG_MESH_PROXIES) {
        bool bIsMeshProxy = false;
        Ar << bIsMeshProxy;
    }
    SerializeUE3LODs(Ar);
    if (Ar.IsError())
        return;
    int32 LODInfo = 0;
    Ar << LODInfo;
    //! UE3 stores the thumbnail angle as a rotator of three int32 values.
    Ar.SkipBytes(3 * 4);
    if (Ar.UEVer() >= V3::STATICMESH_THUMBNAIL_DISTANCE) {
        float ThumbnailDistance = 0;
        Ar << ThumbnailDistance;
    }
    if (Ar.UEVer() >= V3::STATICMESH_VERSION_18 && Game != EGame::GAME_APBReloaded) {
        FString HighResSourceMeshName;
        uint32 HighResSourceMeshCRC = 0;
        Ar << HighResSourceMeshName << HighResSourceMeshCRC;
    }
    if (Ar.UEVer() >= V3::INTEGRATED_LIGHTMASS)
        Ar << LightingGuid;
    //! Dishonored changes the data after the lighting GUID in a format that is not known.
    if (Game == EGame::GAME_Dishonored) {
        Ar.Seek(Ar.TotalSize());
        return;
    }
    if (Ar.UEVer() >= V3::PRESERVE_SMC_VERT_COLORS) {
        int32 VertexPositionVersionNumber = 0;
        Ar << VertexPositionVersionNumber;
    }
    if (Ar.UEVer() >= V3::DYNAMICTEXTUREINSTANCES)
        SkipArray(Ar, 4);
    if (Ar.UEVer() >= V3::KEEP_STATIC_MESH_DEGENERATES) {
        bool bRemoveDegenerates = false;
        Ar << bRemoveDegenerates;
    }
    if (Ar.UEVer() >= V3::INSTANCED_STATIC_MESH_PER_LOD_STATIC_LIGHTING) {
        bool bPerLODStaticLightingForInstancing = false;
        int32 ConsolePreallocateInstanceCount = 0;
        Ar << bPerLODStaticLightingForInstancing << ConsolePreallocateInstanceCount;
    }
}

void UStaticMesh::ConvertLegacyMaterials() {
    for (UMaterialInterface* Material : Materials) {
        FStaticMaterial& StaticMaterial = StaticMaterials.Emplace_GetRef();
        StaticMaterial.MaterialInterface = Material;
        StaticMaterial.MaterialSlotName = Material != nullptr ? Material->GetFName() : NAME_None;
    }
    Materials.Empty();
}

void UStaticMesh::PostLoad() {
    Super::PostLoad();
    //! Before UE 4.9 a static mesh has no ExtendedBounds property and returns the bounds of its render data.
    if (GetRuntimeProvider().getGame() < EGame::GAME_UE4_9 && RenderData != nullptr)
        ExtendedBounds = RenderData->Bounds;
}

int32 UStaticMesh::GetNumNaniteVertices() const {
    if (RenderData == nullptr || !RenderData->HasValidNaniteData() || RenderData->NaniteResources.RootDataSize == 0)
        return 0;
    return static_cast<int32>(RenderData->NaniteResources.NumInputVertices);
}

int32 UStaticMesh::GetNumNaniteTriangles() const {
    if (RenderData == nullptr || !RenderData->HasValidNaniteData() || RenderData->NaniteResources.RootDataSize == 0)
        return 0;
    return static_cast<int32>(RenderData->NaniteResources.NumInputTriangles);
}

UMaterialInterface* UStaticMesh::GetMaterial(int32 MaterialIndex) const {
    return StaticMaterials.IsValidIndex(MaterialIndex) ? StaticMaterials[MaterialIndex].MaterialInterface : nullptr;
}

UStaticMeshSocket* UStaticMesh::FindSocket(FName InSocketName) const {
    if (InSocketName.isNone())
        return nullptr;
    for (UStaticMeshSocket* Socket : Sockets)
        if (Socket != nullptr && Socket->SocketName == InSocketName)
            return Socket;
    return nullptr;
}

int32 UStaticMesh::GetMaterialIndex(FName MaterialSlotName) const {
    for (int32 Index = 0; Index < StaticMaterials.Num(); Index++)
        if (StaticMaterials[Index].MaterialSlotName == MaterialSlotName)
            return Index;
    return INDEX_NONE;
}

}
