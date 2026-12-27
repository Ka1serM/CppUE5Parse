#pragma once

#include "Engine/Source/Runtime/CoreUObject/UObject/Class.h"
#include "Engine/Source/Runtime/CoreUObject/UObject/SoftObjectPtr.h"

#include "RelativeBodyAnimAttributes.generated.h"

namespace ue5parse::runtime {

struct FRelativeBodyAnimAttributesCustomVersion {
    static constexpr FGuid GUID{0x79CBE608, 0x42A09613, 0xA1E600AD, 0xAF88672E};
    enum Type : int32 {
        BeforeCustomVersionWasAdded = 0,
        CompactBinarySerialization,
    };
};

UENUM()
enum class ERelativeBodyNodeConstraintType : uint8 {
    Full = 0,
    Normal = 1,
    InPlane = 2,
};

USTRUCT()
struct FRelativeBodyNodeData {
    GENERATED_BODY()

    UPROPERTY()
    FName BoneName;
    UPROPERTY()
    FTransform LocalOffsetTfm = FTransform::Identity;
    UPROPERTY()
    bool bForceFixed = false;
    UPROPERTY()
    bool bAttachBone = false;
    UPROPERTY()
    bool bAllowScale = false;
    UPROPERTY()
    bool bForceUndamped = false;
    UPROPERTY()
    bool bForceGlobal = false;

    friend FArchive& operator<<(FArchive& Ar, FRelativeBodyNodeData& Value);
};

USTRUCT()
struct FRelativeBodyEdgeNodeData {
    GENERATED_BODY()

    UPROPERTY()
    int8 NodeIndex = INDEX_NONE;
    UPROPERTY()
    bool bPelvisOffsetAnchor = false;

    friend FArchive& operator<<(FArchive& Ar, FRelativeBodyEdgeNodeData& Value);
};

USTRUCT()
struct FRelativeBodyPairData {
    GENERATED_BODY()

    UPROPERTY()
    ERelativeBodyNodeConstraintType ConstraintType = ERelativeBodyNodeConstraintType::Full;
    UPROPERTY()
    FVector3f PlaneNormal = FVector3f::ZeroVector;

    friend FArchive& operator<<(FArchive& Ar, FRelativeBodyPairData& Value);
};

USTRUCT()
struct FRelativeBodyGraphData {
    GENERATED_BODY()

    UPROPERTY()
    uint32 UID = 0;
    UPROPERTY()
    TArray<FRelativeBodyNodeData> Nodes;
    UPROPERTY()
    TArray<FRelativeBodyPairData> Edges;
    UPROPERTY()
    TArray<FRelativeBodyEdgeNodeData> EdgeNodes;

    bool Serialize(FArchive& Ar);
};

USTRUCT()
struct FRelativeBodyFrameData {
    GENERATED_BODY()

    UPROPERTY()
    TArray<FVector3f> LocalPairPts;

    bool Serialize(FArchive& Ar);
};

USTRUCT()
struct FRelativeBodyAnnotationRef {
    GENERATED_BODY()

    UPROPERTY()
    FSoftObjectPath Annotation;
    UPROPERTY()
    float Time = 0.0f;

    bool Serialize(FArchive& Ar);
};

template <>
struct TStructOpsTypeTraits<FRelativeBodyGraphData> : TStructOpsTypeTraitsBase2<FRelativeBodyGraphData> {
    enum { WithSerializer = true };
};

template <>
struct TStructOpsTypeTraits<FRelativeBodyFrameData> : TStructOpsTypeTraitsBase2<FRelativeBodyFrameData> {
    enum { WithSerializer = true };
};

template <>
struct TStructOpsTypeTraits<FRelativeBodyAnnotationRef> : TStructOpsTypeTraitsBase2<FRelativeBodyAnnotationRef> {
    enum { WithSerializer = true };
};

}
