#include "Engine/Source/Runtime/Engine/Components/PrimitiveComponent.h"

#include "Engine/Source/Runtime/CoreUObject/UObject/UnknownProperties.h"
#include "Engine/Source/Runtime/Engine/Materials/MaterialInstanceDynamic.h"

namespace ue5parse::runtime {

UPrimitiveComponent::UPrimitiveComponent(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer) {
    BodyInstance.CollisionProfileName = FName("BlockAll");
}

void UPrimitiveComponent::Serialize(FArchive& Ar) {
    Super::Serialize(Ar);
    if (Ar.GetGame() < EGame::GAME_UE4_0) {
        SerializeLegacy(Ar);
        return;
    }
    if (Ar.GetGame() == EGame::GAME_WorldofJadeDynasty)
        Ar.SkipBytes(16);
}

//! A UE3 primitive component keeps its transform relative to its actor in Translation, Rotation, Scale and Scale3D.
void UPrimitiveComponent::SerializeLegacy(FArchive& Ar) {
    if (Ar.IsError())
        return;
    if (Ar.UEVer() >= EUnrealEngineObjectUE3Version::AddedComponentGuid && Ar.UEVer() < EUnrealEngineObjectUE3Version::REMOVED_COMPONENT_GUID)
        Ar.SkipBytes(sizeof(FGuid));
    RelativeLocation = GetLoadedStructPropertyValue(Ar, this, FName("Translation"), FVector::ZeroVector);
    RelativeRotation = GetLoadedStructPropertyValue(Ar, this, FName("Rotation"), FRotator::ZeroRotator);
    const double Scale = GetLoadedFloatPropertyValue(Ar, this, FName("Scale"), 1.0f);
    RelativeScale3D = GetLoadedStructPropertyValue(Ar, this, FName("Scale3D"), FVector(1, 1, 1)) * Scale;
}

UMaterialInstanceDynamic* UPrimitiveComponent::CreateDynamicMaterialInstance(int32 ElementIndex, UMaterialInterface* SourceMaterial, FName OptionalName) {
    if (SourceMaterial != nullptr)
        SetMaterial(ElementIndex, SourceMaterial);
    UMaterialInterface* MaterialInstance = GetMaterial(ElementIndex);
    UMaterialInstanceDynamic* MID = Cast<UMaterialInstanceDynamic>(MaterialInstance);
    if (MaterialInstance != nullptr && MID == nullptr) {
        MID = UMaterialInstanceDynamic::Create(MaterialInstance, this, OptionalName);
        SetMaterial(ElementIndex, MID);
    }
    return MID;
}

}
