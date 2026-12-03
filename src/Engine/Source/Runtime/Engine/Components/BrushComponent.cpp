#include "Engine/Source/Runtime/Engine/Components/BrushComponent.h"

#include "CppUE5Parse/Provider/FileProvider.h"
#include "Engine/Source/Runtime/Engine/StaticMeshResources.h"

namespace ue5parse::runtime {

UBrushComponent::UBrushComponent(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer) {
    bHiddenInGame = true;
    AlwaysLoadOnClient = false;
    AlwaysLoadOnServer = false;
    bUseAsOccluder = true;
    bUseEditorCompositing = true;
    bCanEverAffectNavigation = true;
}

//! A UE3 brush component ends with its cached physics data, one bulk byte array per convex element.
void UBrushComponent::Serialize(FArchive& Ar) {
    Super::Serialize(Ar);
    if (Ar.IsError() || Ar.GetGame() >= EGame::GAME_UE4_0)
        return;
    const int32 Count = Ar.ReadCount(8);
    for (int32 Index = 0; Index < Count && !Ar.IsError(); Index++)
        SkipBulkSerializedArray(Ar);
}

//! UE 4.9 and newer run this only in the editor (WITH_EDITOR), which loads the reference worlds.
void UBrushComponent::PostLoad() {
    Super::PostLoad();
    if (GetRuntimeProvider().getGame() < EGame::GAME_UE4_9 || GetOwner() == nullptr)
        return;
    AddRelativeLocation(GetComponentTransform().TransformVector(-PrePivot_DEPRECATED));
    PrePivot_DEPRECATED = FVector::ZeroVector;
}

}
