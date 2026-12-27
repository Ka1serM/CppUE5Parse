#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

#include "CppUE5Parse/Package/Package.h"
#include "Engine/Source/Runtime/CoreUObject/UObject/LinkerLoad.h"
#include "Engine/Source/Runtime/Engine/EngineUtils.h"
#include "Engine/Source/Runtime/Engine/PackedNormal.h"
#include "Engine/Source/Runtime/Engine/RawIndexBuffer.h"
#include "Engine/Source/Runtime/Engine/Rendering/ColorVertexBuffer.h"
#include "Engine/Source/Runtime/Engine/Rendering/PositionVertexBuffer.h"
#include "Engine/Source/Runtime/Engine/Rendering/StaticMeshVertexBuffer.h"
#include "Engine/Source/Runtime/Engine/StaticMeshResources.h"

namespace ue5parse::runtime {

namespace {

bool ReadBulkHeader(FArchive& Ar, int32 ElementSize, int32& OutCount) {
    int32 SerializedElementSize = ElementSize;
    if (HasBulkSerializedElementSize(Ar))
        Ar << SerializedElementSize;
    OutCount = Ar.ReadCount(ElementSize);
    if (Ar.IsError())
        return false;
    if (OutCount > 0 && SerializedElementSize != ElementSize) {
        Ar.SetError(ErrorCode::InvalidData, "BulkSerialize.ElementSize");
        return false;
    }
    return true;
}

}

namespace {

template <typename DecodeType>
void ReadPositions(FArchive& Ar, int32 ElementSize, TArray<FVector3f>& OutPositions, DecodeType&& Decode) {
    int32 Count = 0;
    if (!ReadBulkHeader(Ar, ElementSize, Count))
        return;
    OutPositions.Empty(Count);
    for (int32 i = 0; i < Count && !Ar.IsError(); i++)
        OutPositions.Add(Decode(Ar));
}

void ReadFullPositions(FArchive& Ar, TArray<FVector3f>& OutPositions) {
    int32 Count = 0;
    if (!ReadBulkHeader(Ar, sizeof(FVector3f), Count))
        return;
    SerializeRaw(Ar, OutPositions, Count);
}

FVector3f ReadFloatPosition(FArchive& Ar) {
    FVector3f Position;
    Ar << Position.X << Position.Y << Position.Z;
    return Position;
}

//! Four halves; the fourth is padding.
FVector3f ReadHalfPosition(FArchive& Ar) {
    uint16 X = 0, Y = 0, Z = 0, W = 0;
    Ar << X << Y << Z << W;
    return FVector3f(HalfToFloat(X), HalfToFloat(Y), HalfToFloat(Z));
}

//! Four halves; the fourth scales the other three.
FVector3f ReadScaledHalfPosition(FArchive& Ar) {
    uint16 X = 0, Y = 0, Z = 0, W = 0;
    Ar << X << Y << Z << W;
    const float Scale = HalfToFloat(W);
    return FVector3f(HalfToFloat(X) * Scale, HalfToFloat(Y) * Scale, HalfToFloat(Z) * Scale);
}

FVector3f ReadUnsignedShortPosition(FArchive& Ar) {
    uint16 X = 0, Y = 0, Z = 0, W = 0;
    Ar << X << Y << Z << W;
    return FVector3f(X, Y, Z);
}

//! Four signed shorts; the fourth divides the other three.
FVector3f ReadSignedShortPosition(FArchive& Ar) {
    int16 X = 0, Y = 0, Z = 0, W = 0;
    Ar << X << Y << Z << W;
    const float Scale = W == 0 ? 1.0f : static_cast<float>(W);
    return FVector3f(X / Scale, Y / Scale, Z / Scale);
}

//! Three 10-bit values.
FVector3f ReadPacked32Position(FArchive& Ar) {
    uint32 Data = 0;
    Ar << Data;
    return FVector3f(static_cast<float>(Data & 0x3FF), static_cast<float>((Data >> 10) & 0x3FF), static_cast<float>((Data >> 20) & 0x3FF));
}

void SerializeHonorofKingsWorldPositions(FArchive& Ar, uint32& Stride, uint32& NumVertices, TArray<FVector3f>& OutPositions) {
    int32 Size = 0;
    Ar << Size;
    if (Size == 12) {
        Stride = 12;
        Ar << NumVertices;
        ReadFullPositions(Ar, OutPositions);
        return;
    }
    if (Size != 32) {
        Ar.SetError(ErrorCode::InvalidData, "FPositionVertexBuffer.HonorofKingsWorld");
        return;
    }
    Ar << NumVertices;
    const FVector3f Origin = ReadFloatPosition(Ar);
    const FVector3f Extent = ReadFloatPosition(Ar);
    Stride = 8;
    ReadPositions(Ar, 8, OutPositions, [&](FArchive& InAr) {
        const FVector3f Packed = ReadUnsignedShortPosition(InAr);
        return FVector3f(Packed.X * Extent.X / 65536 + Origin.X, Packed.Y * Extent.Y / 65536 + Origin.Y, Packed.Z * Extent.Z / 65536 + Origin.Z);
    });
}

void SerializeSuicideSquadPositions(FArchive& Ar, uint32& Stride, uint32& NumVertices, TArray<FVector3f>& OutPositions) {
    Ar << Stride << NumVertices;
    Ar.SkipBytes(1);
    const FVector3f Scale = ReadFloatPosition(Ar);
    const FVector3f Offset = ReadFloatPosition(Ar);
    if (Stride == 12) {
        ReadFullPositions(Ar, OutPositions);
        return;
    }
    ReadPositions(Ar, 6, OutPositions, [&](FArchive& InAr) {
        uint16 X = 0, Y = 0, Z = 0;
        InAr << X << Y << Z;
        return FVector3f(X / Scale.X - Offset.X, Y / Scale.Y - Offset.Y, Z / Scale.Z - Offset.Z);
    });
}

void SerializeLifeIsStrangePositions(FArchive& Ar, uint32& Stride, uint32& NumVertices, TArray<FVector3f>& OutPositions) {
    Ar << Stride << NumVertices;
    const FLinkerLoad* Linker = Ar.GetLinker();
    if (Linker == nullptr) {
        Ar.SetError(ErrorCode::InvalidData, "FPositionVertexBuffer.LifeIsStrange.Linker");
        return;
    }
    const int32 LicenseeVersion = Linker->GetPackage().getLicenseeVersion();
    if (LicenseeVersion >= 18)
        Ar.SkipBytes(4 + 4);
    if (LicenseeVersion >= 20)
        Ar.SkipBytes(12 + 12);
    ReadFullPositions(Ar, OutPositions);
}

bool SerializeGamePositions(FArchive& Ar, uint32& Stride, uint32& NumVertices, TArray<FVector3f>& OutPositions) {
    switch (Ar.GetGame()) {
    case EGame::GAME_Undawn:
    case EGame::GAME_RacingMaster: {
        bool bUseFullPrecisionPositions = false;
        if (Ar.GetGame() == EGame::GAME_Undawn)
            Ar << bUseFullPrecisionPositions;
        Ar << Stride << NumVertices;
        if (Ar.GetGame() == EGame::GAME_RacingMaster)
            bUseFullPrecisionPositions = Stride == 12;
        if (bUseFullPrecisionPositions)
            ReadFullPositions(Ar, OutPositions);
        else
            ReadPositions(Ar, 8, OutPositions, ReadHalfPosition);
        return true;
    }
    case EGame::GAME_HonorofKingsWorld:
        SerializeHonorofKingsWorldPositions(Ar, Stride, NumVertices, OutPositions);
        return true;
    case EGame::GAME_Farlight84: {
        bool bUseHalfPrecisionPositions = false;
        Ar << bUseHalfPrecisionPositions << Stride << NumVertices;
        if (!bUseHalfPrecisionPositions) {
            ReadFullPositions(Ar, OutPositions);
            return true;
        }
        Ar.SkipBytes(2 * 12);
        ReadPositions(Ar, 8, OutPositions, ReadHalfPosition);
        return true;
    }
    case EGame::GAME_SuicideSquad:
        SerializeSuicideSquadPositions(Ar, Stride, NumVertices, OutPositions);
        return true;
    case EGame::GAME_LifeIsStrange:
        SerializeLifeIsStrangePositions(Ar, Stride, NumVertices, OutPositions);
        return true;
    default:
        return false;
    }
}

void ReadScaledPositions(FArchive& Ar, uint32 Stride, const FVector3f& Origin, const FVector3f& Extent, TArray<FVector3f>& OutPositions) {
    if (Stride == 12) {
        ReadFullPositions(Ar, OutPositions);
        return;
    }
    if (Stride != 8) {
        Ar.SetError(ErrorCode::InvalidData, "FPositionVertexBuffer.Stride");
        return;
    }
    ReadPositions(Ar, 8, OutPositions, [&](FArchive& InAr) {
        const FVector3f Packed = ReadSignedShortPosition(InAr);
        return FVector3f(Packed.X * Extent.X + Origin.X, Packed.Y * Extent.Y + Origin.Y, Packed.Z * Extent.Z + Origin.Z);
    });
}

bool SerializeGameStridePositions(FArchive& Ar, uint32 Stride, uint32 NumVertices, TArray<FVector3f>& OutPositions) {
    switch (Ar.GetGame()) {
    case EGame::GAME_Valorant_PRE_11_2:
    case EGame::GAME_NeedForSpeedMobile: {
        bool bUseFullPrecisionPositions = false;
        Ar << bUseFullPrecisionPositions;
        FBoxSphereBounds Bounds;
        Ar << Bounds;
        if (bUseFullPrecisionPositions)
            return false;
        ReadScaledPositions(Ar, Stride, FVector3f(Bounds.Origin), FVector3f(Bounds.BoxExtent), OutPositions);
        return true;
    }
    case EGame::GAME_ArenaBreakoutInfinite:
    case EGame::GAME_ArenaBreakoutMobile: {
        if (Stride != 8)
            return false;
        FBoxSphereBounds Bounds;
        Ar << Bounds;
        ReadScaledPositions(Ar, Stride, FVector3f(Bounds.Origin), FVector3f(Bounds.BoxExtent), OutPositions);
        return true;
    }
    case EGame::GAME_MonsterHunterOutlanders: {
        Ar.SkipBytes(4);
        const FVector3f Origin = ReadFloatPosition(Ar);
        const FVector3f Extent = ReadFloatPosition(Ar);
        ReadScaledPositions(Ar, Stride, Origin, Extent, OutPositions);
        return true;
    }
    case EGame::GAME_TamasShadowveil:
        Ar.SkipBytes(4);
        return false;
    case EGame::GAME_Splitgate2:
    case EGame::GAME_Empulse:
        Ar.SkipBytes(1);
        [[fallthrough]];
    case EGame::GAME_Gothic1Remake:
    case EGame::GAME_DestroyAllHumans2Reprobed:
        if (Stride != 8)
            return false;
        ReadPositions(Ar, 8, OutPositions, ReadScaledHalfPosition);
        return true;
    case EGame::GAME_GearsofWarEDay:
        return NumVertices == 0;
    case EGame::GAME_DaysGone:
        if (Stride == 4)
            ReadPositions(Ar, 4, OutPositions, ReadPacked32Position);
        else if (Stride == 8)
            ReadPositions(Ar, 8, OutPositions, ReadUnsignedShortPosition);
        else if (Stride == 12)
            ReadFullPositions(Ar, OutPositions);
        else
            Ar.SetError(ErrorCode::InvalidData, "FPositionVertexBuffer.Stride");
        return true;
    case EGame::GAME_RocoKingdomWorld:
        if (Stride == 8)
            ReadPositions(Ar, 8, OutPositions, ReadSignedShortPosition);
        else if (Stride == 12)
            ReadFullPositions(Ar, OutPositions);
        else
            Ar.SetError(ErrorCode::InvalidData, "FPositionVertexBuffer.Stride");
        return true;
    case EGame::GAME_FateTrigger: {
        uint8 bHasBox = 0;
        Ar << bHasBox;
        ReadFullPositions(Ar, OutPositions);
        if (bHasBox == 0)
            return true;
        Ar.SkipBytes(24);
        SkipBulkSerializedArray(Ar);
        return true;
    }
    default:
        return false;
    }
}

}

void FPositionVertexBuffer::Serialize(FArchive& Ar) {
    if (Ar.GetGame() == EGame::GAME_GangstarMirageCity) {
        SerializeGangstar(Ar);
        return;
    }
    if (SerializeGamePositions(Ar, Stride, NumVertices, VertexData))
        return;
    Ar << Stride << NumVertices;
    if (SerializeGameStridePositions(Ar, Stride, NumVertices, VertexData))
        return;
    if (Ar.GetGame() == EGame::GAME_WorldofJadeDynasty) {
        Stride ^= 0xDBB1054F;
        NumVertices >>= 9;
    }
    if (Ar.GetGame() == EGame::GAME_Gollum)
        Ar.SkipBytes(25);
    ReadFullPositions(Ar, VertexData);
}

FMeshTangents ReadTangents(FArchive& Ar, bool bHighPrecision) {
    FMeshTangents Tangent;
    if (bHighPrecision) {
        FPackedRGBA16N X, Z;
        Ar << X.X << X.Y << X.Z << X.W << Z.X << Z.Y << Z.Z << Z.W;
        Tangent.TangentX = X.ToFVector4f();
        Tangent.TangentZ = Z.ToFVector4f();
        return Tangent;
    }
    FPackedNormal X, Z;
    Ar << X.Packed << Z.Packed;
    Tangent.TangentX = X.ToFVector4f();
    Tangent.TangentZ = Z.ToFVector4f();
    return Tangent;
}

namespace {

//! UE3 packs a normal as unsigned bytes, UE4 as signed bytes.
FVector4f ReadUE3PackedNormal(FArchive& Ar) {
    FPackedNormal Normal;
    Ar << Normal.Packed;
    Normal.Packed ^= 0x80808080u;
    return Normal.ToFVector4f();
}

FMeshTangents ReadUE3Tangents(FArchive& Ar, bool bHasTangentY) {
    FMeshTangents Tangent;
    Tangent.TangentX = ReadUE3PackedNormal(Ar);
    if (bHasTangentY)
        ReadUE3PackedNormal(Ar);
    Tangent.TangentZ = ReadUE3PackedNormal(Ar);
    return Tangent;
}

}

FVector2f ReadUV(FArchive& Ar, bool bFullPrecision) {
    FVector2f UV;
    if (bFullPrecision) {
        Ar << UV.X << UV.Y;
        return UV;
    }
    uint16 U = 0, V = 0;
    Ar << U << V;
    return FVector2f(HalfToFloat(U), HalfToFloat(V));
}

namespace {

//! A QTangent rotates the forward axis to the tangent and the up axis to the normal; the sign of W is the binormal sign.
FMeshTangents DecodeQTangent(FQuat4f QTangent, float Orientation) {
    QTangent.Normalize();
    FMeshTangents Tangent;
    Tangent.TangentX = FVector4f(QTangent.RotateVector(FVector3f(1, 0, 0)), 0);
    Tangent.TangentZ = FVector4f(QTangent.RotateVector(FVector3f(0, 0, 1)), Orientation);
    return Tangent;
}

template <typename ComponentType>
FQuat4f ReadQTangentComponents(FArchive& Ar) {
    ComponentType X = 0, Y = 0, Z = 0, W = 0;
    Ar << X << Y << Z << W;
    return FQuat4f(X, Y, Z, W);
}

//! Honor of Kings: World, Splitgate 2 and Empulse store a signed normalized QTangent and keep the binormal sign in its W.
template <typename ComponentType>
FMeshTangents ReadNormalizedQTangent(FArchive& Ar) {
    constexpr float Scale = static_cast<float>(std::numeric_limits<ComponentType>::max());
    const FQuat4f Packed = ReadQTangentComponents<ComponentType>(Ar);
    FQuat4f QTangent(std::max(Packed.X / Scale, -1.0f), std::max(Packed.Y / Scale, -1.0f), std::max(Packed.Z / Scale, -1.0f),
                     std::max(Packed.W / Scale, -1.0f));
    const float Orientation = QTangent.W < 0 ? -1.0f : 1.0f;
    QTangent.W = std::abs(QTangent.W);
    return DecodeQTangent(QTangent, Orientation);
}

template <typename ComponentType>
FMeshTangents ReadGangstarQTangent(FArchive& Ar) {
    const FQuat4f QTangent = ReadQTangentComponents<ComponentType>(Ar);
    return DecodeQTangent(QTangent, QTangent.W < 0 ? -1.0f : 1.0f);
}

//! Final Fantasy VII Rebirth packs an octahedral normal in bits 0-19, its sign in bit 30, a tangent angle in bits 20-29 and the binormal sign in bit 31.
FMeshTangents ReadFinalFantasy7RebirthTangent(FArchive& Ar) {
    constexpr uint32 ComponentMask = 0x3FF;
    uint32 Packed = 0;
    Ar << Packed;
    const float U = static_cast<float>(Packed & ComponentMask) / ComponentMask;
    const float V = static_cast<float>((Packed >> 10) & ComponentMask) / ComponentMask;
    const float NormalX = U - V;
    const float NormalY = U + V - 1.0f;
    const float NormalZ = 1.0f - std::abs(NormalX) - std::abs(NormalY);
    const FVector3f Normal = FVector3f(NormalX, NormalY, (Packed & (1u << 30)) != 0 ? NormalZ : -NormalZ).GetSafeNormal();
    const float Sign = Normal.Z >= 0 ? -1.0f : 1.0f;
    const float A = 1.0f / (Normal.Z - Sign);
    const FVector3f BasisX(1.0f + Sign * Normal.X * Normal.X * A, Sign * Normal.X * Normal.Y * A, Sign * Normal.X);
    const FVector3f BasisY(Normal.X * Normal.Y * A, Sign + Normal.Y * Normal.Y * A, Normal.Y);
    const uint32 Angle = (Packed >> 20) & ComponentMask;
    const float T = static_cast<float>(Angle & 0xFF) / 255.0f;
    const FVector3f Direction = FVector3f((Angle & 0x100) != 0 ? T : -T, (Angle & 0x200) != 0 ? 1.0f - T : -(1.0f - T), 0).GetSafeNormal();
    FMeshTangents Tangent;
    Tangent.TangentX = FVector4f((BasisX * Direction.X + BasisY * Direction.Y).GetSafeNormal(), 0);
    Tangent.TangentZ = FVector4f(Normal, (Packed & (1u << 31)) != 0 ? 1.0f : -1.0f);
    return Tangent;
}

template <typename DecodeType>
void ReadTangentArray(FArchive& Ar, int32 ElementSize, TArray<FMeshTangents>& OutTangents, DecodeType&& Decode) {
    int32 Count = 0;
    if (!ReadBulkHeader(Ar, ElementSize, Count))
        return;
    OutTangents.Empty(Count);
    for (int32 i = 0; i < Count && !Ar.IsError(); i++)
        OutTangents.Add(Decode(Ar));
}

//! Gangstar Mirage City names the precision of its tangents; precision 1 is not known.
void ReadGangstarTangents(FArchive& Ar, TArray<FMeshTangents>& OutTangents) {
    uint8 Unknown = 0, Precision = 0;
    Ar << Unknown << Precision;
    if (Precision != 0)
        Ar.SkipBytes(4);
    switch (Precision) {
    case 0:
        ReadTangentArray(Ar, 8, OutTangents, [](FArchive& InAr) { return ReadTangents(InAr, false); });
        return;
    case 2:
        ReadTangentArray(Ar, 4, OutTangents, ReadGangstarQTangent<int8>);
        return;
    case 3:
        ReadTangentArray(Ar, 8, OutTangents, ReadGangstarQTangent<int16>);
        return;
    default:
        Ar.SetError(ErrorCode::InvalidData, "FStaticMeshVertexBuffer.GangstarTangentPrecision");
        return;
    }
}

}

bool FStaticMeshVertexBuffer::SerializeGameTangents(FArchive& Ar) {
    switch (Ar.GetGame()) {
    case EGame::GAME_HonorofKingsWorld:
    case EGame::GAME_Splitgate2:
    case EGame::GAME_Empulse:
        if (bUseHighPrecisionTangentBasis)
            ReadTangentArray(Ar, 8, Tangents, ReadNormalizedQTangent<int16>);
        else
            ReadTangentArray(Ar, 4, Tangents, ReadNormalizedQTangent<int8>);
        break;
    case EGame::GAME_FinalFantasy7Rebirth:
        ReadTangentArray(Ar, 4, Tangents, ReadFinalFantasy7RebirthTangent);
        break;
    case EGame::GAME_GangstarMirageCity:
        ReadGangstarTangents(Ar, Tangents);
        break;
    default:
        return false;
    }
    if (!Ar.IsError() && static_cast<uint32>(Tangents.Num()) != NumVertices)
        Ar.SetError(ErrorCode::InvalidData, "FStaticMeshVertexBuffer.Tangents");
    return true;
}

void FStaticMeshVertexBuffer::SerializeInterleaved(FArchive& Ar) {
    const int32 TangentSize = bUseHighPrecisionTangentBasis ? 16 : 8;
    const int32 Stride = TangentSize + static_cast<int32>(NumTexCoords) * (bUseFullPrecisionUVs ? 8 : 4);
    int32 Count = 0;
    if (!ReadBulkHeader(Ar, Stride, Count))
        return;
    if (static_cast<uint32>(Count) != NumVertices) {
        Ar.SetError(ErrorCode::InvalidData, "FStaticMeshVertexBuffer.Vertices");
        return;
    }
    Tangents.Empty(Count);
    TexCoords.Empty(Count * static_cast<int32>(NumTexCoords));
    for (int32 Vertex = 0; Vertex < Count && !Ar.IsError(); Vertex++) {
        Tangents.Add(ReadTangents(Ar, bUseHighPrecisionTangentBasis));
        for (uint32 Channel = 0; Channel < NumTexCoords; Channel++)
            TexCoords.Add(ReadUV(Ar, bUseFullPrecisionUVs));
    }
}

void FStaticMeshVertexBuffer::SerializeUE3(FArchive& Ar, TArray<FVector3f>& OutPositions, TArray<FColor>& OutColors) {
    using V3 = EUnrealEngineObjectUE3Version;
    uint32 Stride = 0;
    Ar << NumTexCoords << Stride << NumVertices;
    bUseFullPrecisionUVs = true;
    if (Ar.UEVer() >= V3::AddedFullPrecisionUV)
        Ar << bUseFullPrecisionUVs;
    if (Ar.IsError())
        return;
    if (NumTexCoords > 8) {
        Ar.SetError(ErrorCode::InvalidData, "FStaticMeshVertexBuffer.NumTexCoords");
        return;
    }
    const bool bHasPosition = Ar.UEVer() < V3::MovedColorFromUVItem;
    const bool bHasTangentY = Ar.UEVer() < V3::AddedRemovedNormal;
    const bool bHasColor = Ar.UEVer() >= V3::STATICMESH_VERTEXCOLOR && Ar.UEVer() < V3::MESH_PAINT_SYSTEM && Ar.GetGame() != EGame::GAME_APBReloaded;
    const int32 ElementSize =
        (bHasPosition ? 12 + 4 : 0) + (bHasTangentY ? 3 : 2) * 4 + (bHasColor ? 4 : 0) + static_cast<int32>(NumTexCoords) * (bUseFullPrecisionUVs ? 8 : 4);
    int32 Count = 0;
    if (!ReadBulkHeader(Ar, ElementSize, Count))
        return;
    Tangents.Empty(Count);
    TexCoords.Empty(Count * static_cast<int32>(NumTexCoords));
    OutPositions.Empty(bHasPosition ? Count : 0);
    OutColors.Empty(bHasPosition || bHasColor ? Count : 0);
    for (int32 Vertex = 0; Vertex < Count && !Ar.IsError(); Vertex++) {
        FColor Color;
        if (bHasPosition) {
            FVector3f Position;
            Ar << Position.X << Position.Y << Position.Z << Color;
            OutPositions.Add(Position);
        }
        Tangents.Add(ReadUE3Tangents(Ar, bHasTangentY));
        if (bHasColor)
            Ar << Color;
        if (bHasPosition || bHasColor)
            OutColors.Add(Color);
        for (uint32 Channel = 0; Channel < NumTexCoords; Channel++)
            TexCoords.Add(ReadUV(Ar, bUseFullPrecisionUVs));
    }
    NumVertices = static_cast<uint32>(Count);
}

void FStaticMeshVertexBuffer::Serialize(FArchive& Ar) {
    FStripDataFlags StripFlags(Ar);
    const bool bInterleaved = Ar.GetGame() < EGame::GAME_UE4_19;
    Ar << NumTexCoords;
    if (bInterleaved) {
        uint32 Stride = 0;
        Ar << Stride;
    }
    Ar << NumVertices << bUseFullPrecisionUVs;
    const EGame Game = Ar.GetGame();
    if (Game >= EGame::GAME_UE4_12)
        Ar << bUseHighPrecisionTangentBasis;
    if (isDeltaForce(Game) || Game == EGame::GAME_SuicideSquad)
        Ar.SkipBytes(4);
    int32 FateTriggerData = 0;
    if (Game == EGame::GAME_FateTrigger)
        Ar << FateTriggerData;
    if (Ar.IsError() || StripFlags.IsAudioVisualDataStripped())
        return;
    if (Game == EGame::GAME_GearsofWarEDay && NumVertices == 0)
        return;
    if (NumTexCoords > 8) {
        Ar.SetError(ErrorCode::InvalidData, "FStaticMeshVertexBuffer.NumTexCoords");
        return;
    }
    if (bInterleaved) {
        SerializeInterleaved(Ar);
        return;
    }
    bool bDropNormals = false;
    if (Game == EGame::GAME_StarWarsJediFallenOrder || Game == EGame::GAME_StarWarsJediSurvivor)
        Ar << bDropNormals;
    if (bDropNormals) {
        Tangents.Empty(static_cast<int32>(NumVertices));
        Tangents.AddDefaulted(static_cast<int32>(NumVertices));
    } else if (SerializeGameTangents(Ar)) {
        if (Ar.IsError())
            return;
    } else {
        const int32 TangentSize = bUseHighPrecisionTangentBasis ? 16 : 8;
        int32 TangentCount = 0;
        if (!ReadBulkHeader(Ar, TangentSize, TangentCount))
            return;
        if (static_cast<uint32>(TangentCount) != NumVertices) {
            Ar.SetError(ErrorCode::InvalidData, "FStaticMeshVertexBuffer.Tangents");
            return;
        }
        Tangents.Empty(TangentCount);
        for (int32 Vertex = 0; Vertex < TangentCount; Vertex++)
            Tangents.Add(ReadTangents(Ar, bUseHighPrecisionTangentBasis));
        if (Game == EGame::GAME_FateTrigger && FateTriggerData > 0)
            SkipBulkSerializedArray(Ar);
    }
    const int32 UVSize = bUseFullPrecisionUVs ? 8 : 4;
    int32 UVCount = 0;
    if (!ReadBulkHeader(Ar, UVSize, UVCount))
        return;
    int64 TexCoordVertices = NumVertices;
    if (static_cast<int64>(UVCount) != static_cast<int64>(NumVertices) * NumTexCoords)
        TexCoordVertices = NumVertices + (NumVertices > 0 ? NumTexCoords % 2 : 0);
    if (static_cast<int64>(UVCount) != TexCoordVertices * NumTexCoords) {
        Ar.SetError(ErrorCode::InvalidData, "FStaticMeshVertexBuffer.TexCoords");
        return;
    }
    TexCoords.Empty(static_cast<int32>(NumVertices * NumTexCoords));
    for (int64 Vertex = 0; Vertex < TexCoordVertices; Vertex++) {
        for (uint32 Channel = 0; Channel < NumTexCoords; Channel++) {
            const FVector2f UV = ReadUV(Ar, bUseFullPrecisionUVs);
            if (Vertex < NumVertices)
                TexCoords.Add(UV);
        }
    }
    if (Game == EGame::GAME_TorchlightInfinite)
        SkipBulkSerializedArray(Ar);
}

void FPositionVertexBuffer::SerializeGangstar(FArchive& Ar) {
    Ar << Stride << NumVertices;
    const int64 Start = Ar.Tell();
    uint32 ElementSize = 0;
    Ar << ElementSize;
    Ar.Seek(Start);
    if (ElementSize != Stride) {
        uint8 Unknown = 0;
        uint8 bCompressed = 0;
        Ar << Unknown << bCompressed;
        if (bCompressed != 0) {
            Ar.SkipBytes(12);
            Ar << ComponentBits[0] << ComponentBits[1] << ComponentBits[2] << ComponentMin[0] << ComponentMin[1] << ComponentMin[2];
            int32 Count = 0;
            if (!ReadBulkHeader(Ar, 8, Count))
                return;
            SerializeRaw(Ar, PagedPositions, Count * 4);
            VertexData.SetNum(Count);
        } else {
            FBox Box;
            Ar << Box;
            ReadFullPositions(Ar, VertexData);
        }
    } else {
        ReadFullPositions(Ar, VertexData);
    }
    if (!Ar.IsError() && static_cast<uint32>(VertexData.Num()) != NumVertices)
        Ar.SetError(ErrorCode::InvalidData, "FPositionVertexBuffer.Gangstar");
}

namespace {

int32 GetGangstarPageCount(double Maximum, float Scale, int32 Minimum) {
    constexpr int64 LaneRange = 65536;
    const auto QuantizedMaximum = static_cast<int64>(std::ceil(static_cast<float>(Maximum) / Scale));
    const int64 RequiredPages = std::max<int64>(1, (QuantizedMaximum - Minimum + LaneRange) / LaneRange);
    int32 PageCount = 1;
    while (PageCount < RequiredPages)
        PageCount <<= 1;
    return PageCount;
}

}

void FPositionVertexBuffer::ApplyBounds(const FBoxSphereBounds& Bounds) {
    if (PagedPositions.Num() == 0)
        return;
    constexpr int32 LaneRange = 65536;
    const float ScaleX = std::exp2(static_cast<float>(-ComponentBits[0]));
    const float ScaleY = std::exp2(static_cast<float>(-ComponentBits[1]));
    const float ScaleZ = std::exp2(static_cast<float>(-ComponentBits[2]));
    const int32 RadixX = GetGangstarPageCount(Bounds.Origin.X + Bounds.BoxExtent.X, ScaleX, ComponentMin[0]);
    const int32 RadixY = GetGangstarPageCount(Bounds.Origin.Y + Bounds.BoxExtent.Y, ScaleY, ComponentMin[1]);
    for (int32 i = 0; i < VertexData.Num(); i++) {
        const uint16* Packed = &PagedPositions[i * 4];
        int32 PageIndex = Packed[3];
        const int32 PageX = PageIndex % RadixX;
        PageIndex /= RadixX;
        const int32 PageY = PageIndex % RadixY;
        const int32 PageZ = PageIndex / RadixY;
        VertexData[i] = FVector3f(static_cast<float>(Packed[0] + PageX * LaneRange + ComponentMin[0]) * ScaleX,
                                  static_cast<float>(Packed[1] + PageY * LaneRange + ComponentMin[1]) * ScaleY,
                                  static_cast<float>(Packed[2] + PageZ * LaneRange + ComponentMin[2]) * ScaleZ);
    }
    PagedPositions.Empty();
}

void FPositionVertexBuffer::Init(TArray<FVector3f>&& InVertexData) {
    Stride = sizeof(FVector3f);
    NumVertices = static_cast<uint32>(InVertexData.Num());
    VertexData = std::move(InVertexData);
}

void FStaticMeshVertexBuffer::Init(TArray<FMeshTangents>&& InTangents, TArray<FVector2f>&& InTexCoords, uint32 InNumTexCoords, bool bInUseFullPrecisionUVs) {
    NumTexCoords = InNumTexCoords;
    NumVertices = static_cast<uint32>(InTangents.Num());
    bUseFullPrecisionUVs = bInUseFullPrecisionUVs;
    bUseHighPrecisionTangentBasis = false;
    Tangents = std::move(InTangents);
    TexCoords = std::move(InTexCoords);
}

void FColorVertexBuffer::Init(TArray<FColor>&& InVertexData) {
    Stride = sizeof(FColor);
    NumVertices = static_cast<uint32>(InVertexData.Num());
    VertexData = std::move(InVertexData);
}

void FColorVertexBuffer::Serialize(FArchive& Ar) {
    FStripDataFlags StripFlags(Ar, EUnrealEngineObjectUE4Version::STATIC_SKELETAL_MESH_SERIALIZATION_FIX);
    Ar << Stride << NumVertices;
    if (Ar.IsError() || StripFlags.IsAudioVisualDataStripped() || NumVertices == 0)
        return;
    int32 Count = 0;
    if (!ReadBulkHeader(Ar, sizeof(FColor), Count))
        return;
    SerializeRaw(Ar, VertexData, Count);
}

void FRawStaticIndexBuffer::Serialize(FArchive& Ar) {
    const bool bByteBulk = Ar.UEVer() >= EUnrealEngineObjectUE4Version::SUPPORT_32BIT_STATIC_MESH_INDICES;
    if (bByteBulk)
        Ar << b32Bit;
    const int32 BulkElementSize = bByteBulk ? 1 : 2;
    int32 BulkCount = 0;
    if (!ReadBulkHeader(Ar, BulkElementSize, BulkCount))
        return;
    const int32 Size = BulkCount * BulkElementSize;
    std::span<const std::byte> Bytes = Ar.ReadView(Size);
    if (Ar.GetGame() >= EGame::GAME_UE4_25 && !isDeltaForce(Ar.GetGame()) && Ar.GetGame() != EGame::GAME_ArenaBreakoutMobile) {
        bool bShouldExpandTo32Bit = false;
        Ar << bShouldExpandTo32Bit;
    }
    if (Ar.IsError())
        return;
    const int32 ElementSize = b32Bit ? 4 : 2;
    const int32 Count = Size / ElementSize;
    Indices.Empty(Count);
    Indices.AddUninitialized(Count);
    for (int32 i = 0; i < Count; i++) {
        if (b32Bit) {
            uint32 Value;
            std::memcpy(&Value, Bytes.data() + static_cast<std::size_t>(i) * 4, 4);
            Indices[i] = Value;
        } else {
            uint16 Value;
            std::memcpy(&Value, Bytes.data() + static_cast<std::size_t>(i) * 2, 2);
            Indices[i] = Value;
        }
    }
    //! PUBG stores each index as a signed delta to the previous index.
    if (Ar.GetGame() != EGame::GAME_PlayerUnknownsBattlegrounds)
        return;
    int32 Current = 0;
    for (int32 i = 0; i < Count; i++) {
        Current += static_cast<int16>(Indices[i]);
        Indices[i] = static_cast<uint16>(Current);
    }
}

}
