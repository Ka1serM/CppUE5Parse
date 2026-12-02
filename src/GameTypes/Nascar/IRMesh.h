#pragma once

#include "Engine/Source/Runtime/Core/Math/Box.h"
#include "Engine/Source/Runtime/Engine/Components/MeshComponent.h"

#include "IRMesh.generated.h"

namespace ue5parse::runtime {

struct FIRMeshSection {
    uint8 LOD = 0;
    uint8 PartIndex = 0;
    uint16 MaterialIndex = 0;
    int32 FirstIndex = 0;
    int32 NumTriangles = 0;
    int32 MinVertexIndex = 0;
    int32 MaxVertexIndex = 0;
};
static_assert(sizeof(FIRMeshSection) == 20);

struct FIRMeshSkeleton {
    int32 Index = 0;
    float Value[4] = {};
};
static_assert(sizeof(FIRMeshSkeleton) == 20);

//! Each part of a NASCAR mesh keeps its positions, tangents, UVs and indices as byte arrays with strides from its info.
struct FIRMeshBuffer {
    int32 NumCoords = 0;
    bool bScaledUV = false;
    bool bIsSkeletalMesh = false;
    bool bMorphsEncoding = false;
    float MorphsScale = 0;
    int32 IndexStride = 0;
    TArray<uint8> PositionData;
    TArray<uint8> TangentData;
    TArray<uint8> UVData;
    TArray<uint8> IndexData;

    int32 GetPositionStride() const { return bMorphsEncoding ? 44 : bIsSkeletalMesh ? 20 : 12; }

    void Serialize(FArchive& Ar) {
        Ar << NumCoords << bScaledUV << bIsSkeletalMesh << bMorphsEncoding << MorphsScale;
        BulkSerialize(Ar, PositionData);
        BulkSerialize(Ar, TangentData);
        //! The packed tangents are stored with the sign bit of each byte flipped.
        for (uint8& Byte : TangentData)
            Byte ^= 0x80;
        BulkSerialize(Ar, UVData);
        Ar << IndexStride;
        BulkSerialize(Ar, IndexData);
    }
};

//! NASCAR meshes save, after their properties, a flag, two bounds, the counts, the buffers of each part, the sections and the skeleton.
UCLASS()
class UIRMesh : public UObject {
    GENERATED_BODY()
public:
    explicit UIRMesh(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer) {}

    void Serialize(FArchive& Ar) override {
        Super::Serialize(Ar);
        if (Ar.IsError())
            return;
        bool bHasData = false;
        Ar << bHasData;
        if (!bHasData)
            return;
        Ar << Bounds << SecondaryBounds << BonesCount << MorphRegionCount << MaterialCount << LODsCount << PartCount;
        if (PartCount < 0 || PartCount > Ar.GetRemaining()) {
            Ar.SetError(ErrorCode::InvalidData, "UIRMesh.PartCount");
            return;
        }
        PartsBuffers.SetNum(PartCount);
        for (FIRMeshBuffer& Buffer : PartsBuffers)
            if (!Ar.IsError())
                Buffer.Serialize(Ar);
        BulkSerialize(Ar, Sections);
        BulkSerialize(Ar, Skeleton);
    }

    FBoxSphereBounds Bounds;
    FBoxSphereBounds SecondaryBounds;
    int32 BonesCount = 0;
    int32 MorphRegionCount = 0;
    int32 MaterialCount = 0;
    int32 LODsCount = 0;
    int32 PartCount = 0;
    TArray<FIRMeshBuffer> PartsBuffers;
    TArray<FIRMeshSection> Sections;
    TArray<FIRMeshSkeleton> Skeleton;
};

UCLASS()
class UIRMeshComponent : public UMeshComponent {
    GENERATED_BODY()
public:
    UPROPERTY()
    TObjectPtr<UIRMesh> Mesh = nullptr;

    explicit UIRMeshComponent(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer) {}
};

}
