#pragma once

#include "Engine/Source/Runtime/Engine/Components/PoseableMeshComponent.h"
#include "Engine/Source/Runtime/Engine/Engine/AssetUserData.h"

#include "GTAVehicleUserData.generated.h"

namespace ue5parse::runtime {

USTRUCT()
struct FWindowSectionInfo {
    GENERATED_BODY()
    UPROPERTY()
    int32 SectionIndex = 0;
    UPROPERTY()
    FVector4 SectionSphere;
};

USTRUCT()
struct FWindowSectionInfoContainer {
    GENERATED_BODY()
    UPROPERTY()
    TArray<FWindowSectionInfo> Sections;
};

USTRUCT()
struct FDamageInfoContainer {
    GENERATED_BODY()
    UPROPERTY()
    TArray<int32> NumTrianglesOk;
    UPROPERTY()
    TArray<int32> NumTriangles;
};

UCLASS()
class UGTAVehicleUserData : public UAssetUserData {
    GENERATED_BODY()
public:
    explicit UGTAVehicleUserData(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer) {}

    UPROPERTY()
    TObjectPtr<UObject> WheelMesh = nullptr;
    UPROPERTY()
    float ReflectionPower = 0;
    UPROPERTY()
    float MetallicPaint1 = 0;
    UPROPERTY()
    float MetallicPaint2 = 0;
    UPROPERTY()
    bool bHasVertexAO = false;
    UPROPERTY()
    float VertexAOStrength = 0;
    UPROPERTY()
    TArray<TObjectPtr<UObject>> remapMaterials;
    UPROPERTY()
    TObjectPtr<UObject> LightOnMIC = nullptr;
    UPROPERTY()
    TObjectPtr<UObject> LightOnTailLightsMIC = nullptr;
    UPROPERTY()
    TObjectPtr<UObject> LightOffMIC = nullptr;
    UPROPERTY()
    TObjectPtr<UObject> TaxiLightOnMIC = nullptr;
    UPROPERTY()
    FVector2D LicensePlateScaling;
    UPROPERTY()
    int32 LightIndex_LF = 0;
    UPROPERTY()
    int32 LightIndex_RF = 0;
    UPROPERTY()
    int32 LightIndex_LR = 0;
    UPROPERTY()
    int32 LightIndex_RR = 0;
    UPROPERTY()
    int32 TaxiLightIndex = 0;
    UPROPERTY()
    int32 LeftSirenIndex = 0;
    UPROPERTY()
    int32 RightSirenIndex = 0;
    UPROPERTY()
    int32 OtherSirenIndex = 0;
    UPROPERTY()
    TArray<FWindowSectionInfoContainer> WindowsByLOD;
    UPROPERTY()
    TArray<FDamageInfoContainer> SectionDamageData;
    UPROPERTY()
    TObjectPtr<UObject> WindowMIC = nullptr;
};

UCLASS()
class UGTAPoseableComponent : public UPoseableMeshComponent {
    GENERATED_BODY()
public:
    explicit UGTAPoseableComponent(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer) {}
};

}
