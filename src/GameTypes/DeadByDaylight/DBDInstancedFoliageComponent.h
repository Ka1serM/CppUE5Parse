#pragma once

#include "Engine/Source/Runtime/Engine/Components/ActorComponent.h"

#include "DBDInstancedFoliageComponent.generated.h"

namespace ue5parse::runtime {

class UFoliageType;
class UInstancedStaticMeshComponent;

USTRUCT()
struct FDBDFoliageInstance {
    GENERATED_BODY()
    UPROPERTY()
    int32 BaseID = 0;
    UPROPERTY()
    FVector Location = FVector::ZeroVector;
    UPROPERTY()
    FRotator Rotation = FRotator::ZeroRotator;
    UPROPERTY()
    FVector DrawScale3D = FVector::OneVector;
};

USTRUCT()
struct FDBDFoliageInfo {
    GENERATED_BODY()
    UPROPERTY()
    TObjectPtr<UFoliageType> FoliageType = nullptr;
    UPROPERTY()
    TArray<FDBDFoliageInstance> Instances;
};

//! Dead by Daylight keeps the foliage of a map in this component; CUE4Parse draws each foliage type as instances of its mesh at the owner.
UCLASS()
class UDBDInstancedFoliageComponent : public UActorComponent {
    GENERATED_BODY()
public:
    explicit UDBDInstancedFoliageComponent(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer) {}

    void OnRegister() override;

    UPROPERTY()
    TArray<FDBDFoliageInfo> Foliage;
    UPROPERTY(Transient)
    TArray<TObjectPtr<UInstancedStaticMeshComponent>> FoliageComponents;

private:
    void AddFoliageComponent(const FDBDFoliageInfo& Info);
};

}
