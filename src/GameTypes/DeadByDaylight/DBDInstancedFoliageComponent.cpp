#include "GameTypes/DeadByDaylight/DBDInstancedFoliageComponent.h"

#include "Engine/Source/Runtime/Engine/Components/InstancedStaticMeshComponent.h"
#include "Engine/Source/Runtime/Engine/GameFramework/Actor.h"
#include "Engine/Source/Runtime/Foliage/FoliageType_InstancedStaticMesh.h"

namespace ue5parse::runtime {

void UDBDInstancedFoliageComponent::OnRegister() {
    Super::OnRegister();
    if (FoliageComponents.Num() > 0 || GetOwner() == nullptr)
        return;
    for (const FDBDFoliageInfo& Info : Foliage)
        AddFoliageComponent(Info);
}

void UDBDInstancedFoliageComponent::AddFoliageComponent(const FDBDFoliageInfo& Info) {
    const UFoliageType_InstancedStaticMesh* Type = Cast<UFoliageType_InstancedStaticMesh>(Info.FoliageType.Get());
    if (Info.Instances.Num() == 0 || Type == nullptr || Type->Mesh == nullptr)
        return;
    AActor* Owner = GetOwner();
    UInstancedStaticMeshComponent* Component =
        Cast<UInstancedStaticMeshComponent>(Owner->AddComponentByClass(UInstancedStaticMeshComponent::StaticClass(), false, FTransform::Identity, true));
    if (Component == nullptr)
        return;
    Component->SetStaticMesh(Type->Mesh);
    Component->OverrideMaterials = Type->OverrideMaterials;
    Component->PerInstanceSMData.Reserve(Info.Instances.Num());
    for (const FDBDFoliageInstance& Instance : Info.Instances)
        Component->PerInstanceSMData.Add({FTransform(Instance.Rotation, Instance.Location, Instance.DrawScale3D).ToMatrixWithScale()});
    FoliageComponents.Add(Component);
    Owner->FinishAddComponent(Component, false, FTransform::Identity);
}

}
